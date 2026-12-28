/*
  opcode_compile.cpp:

  Copyright (C) 2021, Victor Lazzarini

  This plugin library is free software; you can redistribute it
  and/or modify it under the terms of the GNU Lesser General Public
  License as published by the Free Software Foundation; either
  version 2.1 of the License, or (at your option) any later veCOUrsion.

  This software is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU Lesser General Public License for more details.

  You should have received a copy of the GNU Lesser General Public
  License along with Csound; if not, write to the Free Software
  Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA
  02110-1301 USA
*/

#include "clang/Basic/DiagnosticOptions.h"
#include "clang/CodeGen/CodeGenAction.h"
#include "clang/Driver/Compilation.h"
#include "clang/Driver/Driver.h"
#include "clang/Driver/Tool.h"
#include "clang/Frontend/CompilerInstance.h"
#include "clang/Frontend/CompilerInvocation.h"
#include "clang/Frontend/FrontendDiagnostic.h"
#include "clang/Frontend/TextDiagnosticPrinter.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ExecutionEngine/ExecutionEngine.h"
#include "llvm/ExecutionEngine/Orc/CompileUtils.h"
#include "llvm/ExecutionEngine/Orc/ExecutionUtils.h"
#include "llvm/ExecutionEngine/Orc/IRCompileLayer.h"
#include "llvm/ExecutionEngine/Orc/Mangling.h"
#include "llvm/ExecutionEngine/Orc/RTDyldObjectLinkingLayer.h"
#include "llvm/ExecutionEngine/Orc/ThreadSafeModule.h"
#include "llvm/ExecutionEngine/SectionMemoryManager.h"
#include "llvm/Config/llvm-config.h"
#if LLVM_VERSION_MAJOR >= 17
#include "llvm/ExecutionEngine/Orc/SelfExecutorProcessControl.h"
#else
#include "llvm/ExecutionEngine/Orc/ExecutorProcessControl.h"
#endif
#include "llvm/IR/DataLayout.h"
#include "llvm/IR/Mangler.h"
#include "llvm/IR/Module.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Host.h"
#include "llvm/Support/ManagedStatic.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/Target/TargetMachine.h"
#include <cstdio>
#include <cstring>
#include <unistd.h>
#include <csdl.h>
#include <string>
#include <vector>
#include <cstdlib>
#include "jit_config.h"

int generateUdoCpp(CSOUND *csound, const char *orc,
                   std::string &cpp, std::string &name,
                   std::string &outypes, std::string &intypes,
                   std::string &err);

using namespace clang;
using namespace clang::driver;

namespace llvm {
  namespace orc {
    class JIT {
    private:
      ExecutionSession ES;
      std::unique_ptr<TargetMachine> TM;
      const DataLayout DL;
      MangleAndInterner Mangle{ES, DL};
      JITDylib &MainJD{ES.createBareJITDylib("<main>")};
      RTDyldObjectLinkingLayer ObjectLayer{ES, createMemMgr};
      IRCompileLayer CompileLayer{ES, ObjectLayer,
          std::make_unique<SimpleCompiler>(*TM)};

      static std::unique_ptr<SectionMemoryManager> createMemMgr() {
        return std::make_unique<SectionMemoryManager>();
      }

      static std::unique_ptr<SelfExecutorProcessControl>
      createSelfExecutorProcessControl() {
        return cantFail(SelfExecutorProcessControl::Create());
      }

      JIT(std::unique_ptr<TargetMachine> TM, DataLayout DL,
          std::unique_ptr<DynamicLibrarySearchGenerator> PSGen)
        : ES(createSelfExecutorProcessControl()),
          TM(std::move(TM)), DL(std::move(DL)) {
        llvm::sys::DynamicLibrary::LoadLibraryPermanently(nullptr);
        MainJD.addGenerator(std::move(PSGen));
      }

    public:
      ~JIT() {
        if (auto Err = ES.endSession())
          ES.reportError(std::move(Err));
      }

      static Expected<std::unique_ptr<JIT>> Create() {
        auto JTMB = JITTargetMachineBuilder::detectHost();
        if (!JTMB)
          return JTMB.takeError();
        auto TM = JTMB->createTargetMachine();
        if (!TM)
          return TM.takeError();
        auto DL = (*TM)->createDataLayout();
        auto PSGen = DynamicLibrarySearchGenerator::
          GetForCurrentProcess(DL.getGlobalPrefix());
        if (!PSGen)
          return PSGen.takeError();
        return
          std::unique_ptr<JIT>(new JIT(std::move(*TM),
                                       std::move(DL),
                                       std::move(*PSGen)));
      }

      const TargetMachine &getTargetMachine() const { return *TM; }

      Error addModule(ThreadSafeModule M) {
        return CompileLayer.add(MainJD, std::move(M));
      }

      Expected<JITEvaluatedSymbol> findSymbol(const StringRef &Name) {
        return ES.lookup({&MainJD}, Mangle(Name));
      }

      Expected<JITTargetAddress> getSymbolAddress(const StringRef &Name) {
        auto Sym = findSymbol(Name);
        if (!Sym)
          return Sym.takeError();
        return Sym->getAddress();
      }
    };
  }
}


std::vector<const char*> &parse_str(char *str,
                              std::vector<const char*> &argv) {
  int32_t i = 0, n = 0, end = strlen(str);
  int32_t argc = 0, offset = argv.size();
  while (str[i] == ' ')
    i++;
  if (str[i] != '\0')
    argc = 1;
  while (str[i] != '\0') {
    if (str[i] == ' ') {
      while (str[++i] == ' ')
        ;
      if (str[i] == '\0')
        break;
      argc++;
    }
    i++;
  }
  argv.resize(offset + argc);
  i = 0;
  while (str[i] == ' ')
    i++;
  for (n = offset; n < argv.size() && i < end; n++) {
    argv[n] = &(str[i]);
    while (str[++i] != ' ' && i < end)
      ;
    if (i >= end)
      break;
    str[i] = '\0';
    while (str[++i] == ' ' && i < end)
      ;
  }
  return argv;
}

struct modulespace {
  std::unique_ptr<llvm::orc::JIT> jit;
  llvm::ExitOnError ExitOnErr;
};

struct dataspace {
  OPDS h;
  MYFLT *res;
  MYFLT *handle;
  STRINGDAT *code;
  STRINGDAT *entry;
  STRINGDAT *cflags;
  STRINGDAT *dylibs;
  modulespace *m;
};

union fltptr {
  MYFLT fl;
  modulespace *m;
};

int module_deinit(CSOUND *csound, dataspace *p) {
  delete p->m;
  return OK;
}

static std::vector<std::string> buildCompileArgs(const char *srcpath,
                                                 bool isCxx) {
  std::vector<std::string> args;
  args.emplace_back("clang");
  args.emplace_back(srcpath);
  args.emplace_back(isCxx ? CSOUND_JIT_STD_FLAG : "-std=gnu11");
  args.emplace_back("-fsyntax-only");
  args.emplace_back("-w");
  args.emplace_back("-O3");
  args.emplace_back("-I.");
  for (const char *dir : csound_jit_include_dirs) {
    if (dir && *dir)
      args.emplace_back(std::string("-I") + dir);
  }
  if (CSOUND_JIT_RESOURCE_DIR[0])
    args.emplace_back(std::string("-resource-dir=") + CSOUND_JIT_RESOURCE_DIR);
#ifdef __APPLE__
  if (CSOUND_JIT_OSX_SYSROOT[0])
    args.emplace_back(std::string("-isysroot") + CSOUND_JIT_OSX_SYSROOT);
#ifdef CSOUND_JIT_APPLE_CLANG15_WORKAROUND
  args.emplace_back("-D__is_target_environment(x)=0");
#endif
#endif
#ifdef CSOUND_JIT_VERBOSE
  llvm::errs() << "JIT compile args:";
  for (const auto &a : args)
    llvm::errs() << " " << a;
  llvm::errs() << "\n";
#endif
  return args;
}

static modulespace *compileToJIT(CSOUND *csound, const char *code,
                                 bool isCxx, const char *cflags,
                                 const char *dylibs) {
  const char *temp_directory = std::getenv("TMPDIR");
  if (temp_directory == nullptr) temp_directory = "/tmp";
  char srcpath[0x500];
  std::snprintf(srcpath, 0x500, "%s/opcode_XXXXXX.%s",
                temp_directory, isCxx ? "cpp" : "c");
  int fd = mkstemps(srcpath, isCxx ? 4 : 2);
  if (fd < 0) {
    csound->ErrorMsg(csound, "could not create temporary source file\n");
    return nullptr;
  }
  FILE *fp = fdopen(fd, "w");
  if (!fp) {
    close(fd);
    unlink(srcpath);
    csound->ErrorMsg(csound, "could not open temporary source file\n");
    return nullptr;
  }
  std::fprintf(fp, "%s", code);
  std::fclose(fp);

  std::vector<std::string> arg_storage = buildCompileArgs(srcpath, isCxx);
  std::vector<const char*> args;
  args.reserve(arg_storage.size() + 16);
  for (const auto &a : arg_storage)
    args.push_back(a.c_str());
  std::vector<char> cflagbuf;
  if (cflags && *cflags) {
    cflagbuf.assign(cflags, cflags + std::strlen(cflags) + 1);
    parse_str(cflagbuf.data(), args);
  }

  auto m = new modulespace;
  llvm::ExitOnError &ExitOnErr = m->ExitOnErr;
  auto fail = [&](const char *msg) -> modulespace* {
    csound->ErrorMsg(csound, "%s\n", msg);
    delete m;
    unlink(srcpath);
    return nullptr;
  };
  ExitOnErr.setBanner("Csound opcode compiler: ");
  IntrusiveRefCntPtr<DiagnosticOptions> DiagOpts = new DiagnosticOptions();
  TextDiagnosticPrinter *DiagClient =
    new TextDiagnosticPrinter(llvm::errs(), &*DiagOpts);
  IntrusiveRefCntPtr<DiagnosticIDs> DiagID(new DiagnosticIDs());
  DiagnosticsEngine Diags(DiagID, &*DiagOpts, DiagClient);
  const std::string TripleStr = llvm::sys::getProcessTriple();
  llvm::Triple T(TripleStr);

#ifndef CLANG_INTERPRETER_COFF_FORMAT
  if (T.isOSBinFormatCOFF())
    T.setObjectFormat(llvm::Triple::ELF);
#endif

  Driver TheDriver(llvm::sys::fs::getMainExecutable("",
                                                    (void*)(intptr_t)
                                                    csoundModuleInfo),
                   T.str(), Diags);
  TheDriver.setTitle("Csound opcode compiler: ");
  TheDriver.setCheckInputsExist(false);

  std::unique_ptr<Compilation> C(TheDriver.BuildCompilation(args));
  if (!C)
    return fail("could not start compiler driver");

  const driver::JobList &Jobs = C->getJobs();
  if (Jobs.empty())
    return fail("compiler driver produced no jobs");
  const driver::Command &Cmd = cast<driver::Command>(*Jobs.begin());
  if (llvm::StringRef(Cmd.getCreator().getName()) != "clang") {
    Diags.Report(diag::err_fe_expected_clang_command);
    return fail("could not get driver command");
  }

  const llvm::opt::ArgStringList &CCArgs = Cmd.getArguments();
  std::unique_ptr<CompilerInvocation> CI(new CompilerInvocation);
  CompilerInvocation::CreateFromArgs(*CI, CCArgs, Diags);

  CompilerInstance Clang;
  Clang.setInvocation(std::move(CI));
  Clang.createDiagnostics();
  if (!Clang.hasDiagnostics())
    return fail("could not create diagnostics");

  if (Clang.getHeaderSearchOpts().UseBuiltinIncludes &&
      Clang.getHeaderSearchOpts().ResourceDir.empty()) {
    if (CSOUND_JIT_RESOURCE_DIR[0])
      Clang.getHeaderSearchOpts().ResourceDir = CSOUND_JIT_RESOURCE_DIR;
    else
      Clang.getHeaderSearchOpts().ResourceDir =
        CompilerInvocation::GetResourcesPath("csound",
                                             (void*) (intptr_t)
                                             csoundModuleInfo);
  }

  std::unique_ptr<CodeGenAction> Act(new EmitLLVMOnlyAction());
  if (!Clang.ExecuteAction(*Act))
    return fail("llvm bitcode not available");

  llvm::InitializeNativeTarget();
  llvm::InitializeNativeTargetAsmPrinter();

  std::unique_ptr<llvm::LLVMContext> Ctx(Act->takeLLVMContext());
  std::unique_ptr<llvm::Module> Module = Act->takeModule();
  if (!Module)
    return fail("JIT module not ready");

  if (dylibs && *dylibs) {
    std::vector<char> libbuf(dylibs, dylibs + std::strlen(dylibs) + 1);
    std::vector<const char*> libs;
    parse_str(libbuf.data(), libs);
    for (auto lib : libs)
      llvm::sys::DynamicLibrary::LoadLibraryPermanently(lib);
  }

  m->jit = ExitOnErr(llvm::orc::JIT::Create());
  ExitOnErr(m->jit->addModule(llvm::orc::
                              ThreadSafeModule(std::move(Module),
                                               std::move(Ctx))));
  unlink(srcpath);
  return m;
}

int module_compile(CSOUND *csound, dataspace *p) {
  *p->res = NOTOK;
  *p->handle = FL(0.0);
  bool isCxx = std::strcmp(p->h.optext->t.opcod, "c_module_compile") != 0;
  modulespace *m = compileToJIT(csound, p->code->data, isCxx,
                                p->INOCOUNT > 2 ? p->cflags->data : nullptr,
                                p->INOCOUNT > 3 ? p->dylibs->data : nullptr);
  if (!m)
    return NOTOK;
  p->m = m;
  fltptr conv;
  conv.m = m;
  *p->handle = conv.fl;
  if (p->INOCOUNT > 1 && std::strcmp(p->entry->data, "")) {
    auto Sym = m->jit->getSymbolAddress(p->entry->data);
    if (!Sym) {
      csound->ErrorMsg(csound, "entry symbol '%s' not found\n", p->entry->data);
      llvm::consumeError(Sym.takeError());
      return NOTOK;
    }
    auto Main = (int (*)(CSOUND *)) *Sym;
    *p->res = (int) Main(csound);
    return OK;
  }
  *p->res = 0;
  return OK;
}

struct udodataspace {
  OPDS h;
  MYFLT *res;
  MYFLT *handle;
  STRINGDAT *code;
  STRINGDAT *cflags;
  modulespace *m = nullptr;
};

int udo_deinit(CSOUND *csound, udodataspace *p) {
  delete p->m;
  p->m = nullptr;
  return OK;
}

int udo_compile(CSOUND *csound, udodataspace *p) {
  *p->res = NOTOK;
  *p->handle = FL(0.0);
  std::string cpp, name, outypes, intypes, err;
  if (generateUdoCpp(csound, p->code->data, cpp, name,
                     outypes, intypes, err) != OK)
    return csound->InitError(csound, "udo_compile: %s", err.c_str());
  if (std::getenv("CSOUND_JIT_DUMP_UDO")) {
    FILE *df = std::fopen("/tmp/last_udo.cpp", "w");
    if (df) { std::fputs(cpp.c_str(), df); std::fclose(df); }
  }

  modulespace *m = compileToJIT(csound, cpp.c_str(), true,
                                p->INOCOUNT > 1 && p->cflags->data
                                  ? p->cflags->data : nullptr,
                                nullptr);
  if (!m)
    return NOTOK;
  p->m = m;
  fltptr conv;
  conv.m = m;
  *p->handle = conv.fl;

  std::string entry = "udo_reg_" + name;
  auto Sym = m->jit->getSymbolAddress(entry);
  if (!Sym) {
    csound->ErrorMsg(csound, "udo_compile: entry symbol '%s' not found\n",
                     entry.c_str());
    llvm::consumeError(Sym.takeError());
    delete m;
    p->m = nullptr;
    *p->handle = FL(0.0);
    return NOTOK;
  }
  auto Main = (int (*)(CSOUND *)) *Sym;
  *p->res = (int) Main(csound);
  csound->Message(csound, "udo_compile: compiled UDO '%s' (%s|%s)\n",
                  name.c_str(), outypes.c_str(), intypes.c_str());
  return *p->res == OK ? OK : NOTOK;
}

#define MAXA 32
struct fcall {
  OPDS h;
  MYFLT *out[MAXA];
  MYFLT *handle;
  STRINGDAT *entry;
  MYFLT *in[VARGMAX];
};

int fcall_opcode(CSOUND *csound, fcall *p) {
  if(*p->handle == 0){
    csound->Message(csound, "invalid handle\n");
    return NOTOK;
}
  fltptr conv;
  conv.fl = *p->handle;
  auto m = conv.m;
  auto funcxx = (int (*)(CSOUND *, const OPDS &, MYFLT*[], MYFLT*[]))
    m->ExitOnErr(m->jit->getSymbolAddress(p->entry->data));
  auto func = (int (*)(CSOUND *, OPDS, MYFLT*[], MYFLT*[]))
    m->ExitOnErr(m->jit->getSymbolAddress(p->entry->data));    
  if(((strcmp(p->h.optext->t.opcod, "c_module_fcall") == 0 || 
       strcmp(p->h.optext->t.opcod, "c_module_fcallk") == 0) ?
      func(csound,p->h,p->out,p->in) :
      funcxx(csound,p->h,p->out,p->in)) == OK)
    return OK;
  else return NOTOK;
}

#include <jitplugin.h>
#include <cstdlib>

struct oobj {
  OPDS h;
  MYFLT *out[MAXA];
  MYFLT *handle;
  STRINGDAT *entry;
  MYFLT *in[VARGMAX];
  BasePlugin *obj;
};

int deinit_plugin_opcode(CSOUND *csound, oobj *p) {
   delete p->obj;
   return OK;
}

int instantiate_opcode(CSOUND *csound, oobj *p) {
  if(*p->handle != 0) {
  fltptr conv;
  conv.fl = *p->handle;
  auto m = conv.m;
  auto funcxx = (BasePlugin *(*)(OPDS))
    m->ExitOnErr(m->jit->getSymbolAddress(p->entry->data));
  p->obj = funcxx(p->h);
  if (p->obj != nullptr) {
    p->obj->csound = (csnd::Csound *) csound;
    p->obj->outargs.set(p->out);
    p->obj->outargs.size(p->OUTOCOUNT);
    p->obj->inargs.set(p->in);
    p->obj->inargs.size(p->INOCOUNT-1);
    p->obj->nsmps = CS_KSMPS;
    p->obj->offset = p->h.insdshead->ksmps_offset;
    return OK;
   }
    return NOTOK;
  } else return csound->InitError(csound, "invalid handle\n");
}

int init_plugin_opcode(CSOUND *csound, oobj *p) {
  if(instantiate_opcode(csound,p) == OK) { 
    return p->obj->init();
  } return NOTOK;
}

int perfk_plugin_opcode(CSOUND *csound, oobj *p) {
  if(p->obj != nullptr) {
    return p->obj->perf();
  } return NOTOK;
}

int perfa_plugin_opcode(CSOUND *csound, oobj *p) {
  if(p->obj != nullptr) {
    csnd::Csound *cs = (csnd::Csound *) csound;
    auto &outargs = p->obj->outargs;
    uint32_t early = p->h.insdshead->ksmps_no_end;
    uint32_t nsmps = p->obj->nsmps = p->h.insdshead->ksmps - early;
    uint32_t offset = p->obj->offset = p->h.insdshead->ksmps_offset;
    if (UNLIKELY(offset || early))
      for (auto &arg : outargs) {
        if (cs->is_asig(arg)) {
          std::fill(arg, arg + offset, 0);
          std::fill(arg + nsmps, arg + nsmps + early, 0);
        }
      }
    return p->obj->perf();
  } return NOTOK;
}


int csoundModuleCreate(CSOUND *csound) {
  csound->Message(csound, "creating clang/llvm plugin lib\n");
  return OK;
}

int csoundModuleDestroy(CSOUND *csound) {
  //llvm::llvm_shutdown();
  csound->Message(csound, "closing clang/llvm plugin lib\n");
  return OK;
}

int csoundModuleInit(CSOUND *csound){
  csound->AppendOpcode(csound, (char *) "cxx_module_compile",
                       sizeof(dataspace), 0, (char *)"ii",
                       (char *) "SW", (SUBR) module_compile, NULL, (SUBR) module_deinit);
  csound->AppendOpcode(csound, (char *) "c_module_compile",
                       sizeof(dataspace), 0,  (char *)"ii",
                       (char *) "SW", (SUBR) module_compile, NULL,(SUBR) module_deinit);
  csound->AppendOpcode(csound, (char *) "udo_compile",
                       sizeof(udodataspace), 0, (char *)"ii",
                       (char *) "SW", (SUBR) udo_compile, NULL,
                       (SUBR) udo_deinit);
  csound->AppendOpcode(csound, (char *) "cxx_module_fcall",
                       sizeof(fcall), 0,  (char *)"********************************",
                       (char *) "iSm", (SUBR) fcall_opcode, NULL, NULL);
  csound->AppendOpcode(csound, (char *) "cxx_module_fcallk",
                       sizeof(fcall), 0, (char *)"********************************",
                       (char *) "iSM", NULL, (SUBR) fcall_opcode, NULL);
  csound->AppendOpcode(csound, (char *) "c_module_fcall",
                       sizeof(fcall), 0, (char *)"********************************",
                       (char *) "iSm", (SUBR) fcall_opcode, NULL, NULL);
  csound->AppendOpcode(csound, (char *) "c_module_fcallk",
                       sizeof(fcall), 0, (char *)"********************************",
                       (char *) "iSM", NULL, (SUBR) fcall_opcode, NULL);
  csound->AppendOpcode(csound, (char *) "cxx_opcode_ik",
                       sizeof(oobj), 0,  (char *)"********************************",
                       (char *) "iSM", (SUBR) init_plugin_opcode,
                       (SUBR) perfk_plugin_opcode, (SUBR) deinit_plugin_opcode);
  csound->AppendOpcode(csound, (char *) "cxx_opcode_ia",
                       sizeof(oobj), 0, (char *)"********************************",
                       (char *) "iSM", (SUBR) init_plugin_opcode,
                       (SUBR) perfa_plugin_opcode,  (SUBR) deinit_plugin_opcode);
  csound->AppendOpcode(csound, (char *) "cxx_opcode_i",
                       sizeof(oobj), 0,  (char *)"********************************",
                       (char *) "iSm", (SUBR) init_plugin_opcode,
                       NULL, (SUBR) deinit_plugin_opcode);
  csound->AppendOpcode(csound, (char *) "cxx_opcode_k",
                       sizeof(oobj), 0, (char *)"********************************",
                       (char *) "iSM", (SUBR) instantiate_opcode,
                       (SUBR) perfk_plugin_opcode, (SUBR) deinit_plugin_opcode);
  csound->AppendOpcode(csound, (char *) "cxx_opcode_a",
                       sizeof(oobj), 0,  (char *)"********************************",
                       (char *) "iSM", (SUBR) instantiate_opcode,
                       (SUBR) perfa_plugin_opcode, (SUBR) deinit_plugin_opcode);
  return OK;
}

int csoundModuleInfo(void){
  return ((CS_VERSION << 16) + (CS_SUBVER << 8) + (int) sizeof(MYFLT));
}
  
