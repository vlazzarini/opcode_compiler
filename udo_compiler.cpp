#include <csdl.h>
#include <arrays.h>
#include <cctype>
#include <cstring>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

constexpr int MAX_UDO_DIMS = 8;

struct UdoType {
  char rate = 0;
  int dims = 0;
};

struct UdoVar {
  UdoType type;
  std::string scalar;
  std::string sample;
  std::string arr;
};

struct UdoSig {
  UdoType type;
  std::string name;
};

struct TokenIds {
  int ident = -1;
  int typedIdent = -1;
  int opcall = -1;
  int label = -1;
  bool valid = false;
};

const TokenIds &getTokenIds(CSOUND *csound) {
  static TokenIds ids;
  if (ids.valid)
    return ids;
  TREE *root = csound->parseOrc(
      csound, "opcode __udo_token_probe(x:k):k\n  xout(1)\nendop\n");
  if (root && root->next && root->next->left && root->next->left->right) {
    ids.ident = root->next->left->type;
    ids.typedIdent = root->next->left->right->type;
    ids.opcall = root->next->right ? root->next->right->type : -1;
    if (ids.ident >= 0 && ids.typedIdent >= 0 && ids.opcall >= 0)
      ids.valid = true;
  }
  if (root)
    csound->deleteTree(csound, root);
  TREE *r2 = csound->parseOrc(
      csound,
      "opcode __udo_label_probe(x:k):k\n if x > 0 then\n  x = 1\n endif\n xout(x)\nendop\n");
  if (r2 && r2->next) {
    for (TREE *s = r2->next->right; s; s = s->next) {
      if (s->value && s->value->lexeme &&
          std::strncmp(s->value->lexeme, "__synthetic_", 12) == 0 &&
          !s->left && !s->right) {
        ids.label = s->type;
        break;
      }
    }
  }
  if (r2)
    csound->deleteTree(csound, r2);
  return ids;
}

char normRate(char c) {
  if (c == 'i' || c == 'c' || c == 'I') return 'i';
  if (c == 'k' || c == 'b' || c == 'B') return 'k';
  if (c == 'a') return 'a';
  return 0;
}

std::string typeString(const UdoType &t) {
  std::string s(1, t.rate);
  for (int d = 0; d < t.dims; ++d) s += "[]";
  return s;
}

bool parseTypeString(const char *s, UdoType &out) {
  if (!s || !*s) return false;
  out.rate = normRate(s[0]);
  if (!out.rate) return false;
  size_t len = std::strlen(s);
  if ((len - 1) % 2 != 0) return false;
  out.dims = (int)((len - 1) / 2);
  if (out.dims > MAX_UDO_DIMS) return false;
  for (int d = 0; d < out.dims; ++d)
    if (s[1 + 2 * d] != '[' || s[2 + 2 * d] != ']') return false;
  return true;
}

bool parseOutDecl(TREE *t, UdoType &out) {
  if (!t || !t->value || !t->value->lexeme) return false;
  std::string lex = t->value->lexeme;
  if (lex == "0" || lex == "void") return false;
  out.rate = normRate(lex[0]);
  if (!out.rate) return false;
  int dims = 0;
  size_t brackets = 0;
  for (size_t i = 1; i < lex.size(); ++i) {
    if (lex[i] == '[') brackets++;
    else if (lex[i] != ']') return false;
  }
  if (brackets % 2 != 0) return false;
  dims += (int)(brackets / 2);
  for (TREE *b = t->right; b; b = b->next) {
    if (!b->value || !b->value->lexeme ||
        std::strcmp(b->value->lexeme, "[") != 0)
      return false;
    dims++;
  }
  for (TREE *b = t->next; b; b = b->next) {
    if (!b->value || !b->value->lexeme ||
        std::strcmp(b->value->lexeme, "[") != 0)
      return false;
    dims++;
  }
  if (dims > MAX_UDO_DIMS) return false;
  out.dims = dims;
  return true;
}

bool isNumber(const TREE *t) {
  if (!t || !t->value || !t->value->lexeme || !t->value->lexeme[0])
    return false;
  char c = t->value->lexeme[0];
  return std::isdigit((unsigned char)c) || c == '-' || c == '+';
}

const char *opCpp(const char *op) {
  if (!std::strcmp(op, "##add")) return "+";
  if (!std::strcmp(op, "##sub")) return "-";
  if (!std::strcmp(op, "##mul")) return "*";
  if (!std::strcmp(op, "##div")) return "/";
  return nullptr;
}

const char *opFunc(const char *op) {
  if (!std::strcmp(op, "##mod")) return "std::fmod";
  if (!std::strcmp(op, "##pow")) return "std::pow";
  return nullptr;
}

bool isArithOp(const char *op) {
  return opCpp(op) != nullptr || opFunc(op) != nullptr;
}

const char *cmpCpp(const char *op) {
  if (!std::strcmp(op, "<")) return "<";
  if (!std::strcmp(op, "<=")) return "<=";
  if (!std::strcmp(op, ">")) return ">";
  if (!std::strcmp(op, ">=")) return ">=";
  if (!std::strcmp(op, "==")) return "==";
  if (!std::strcmp(op, "!=")) return "!=";
  return nullptr;
}

bool isCompareOp(const char *op) {
  return cmpCpp(op) != nullptr;
}

bool isLogicOp(const char *op) {
  return !std::strcmp(op, "&&") || !std::strcmp(op, "||") ||
         !std::strcmp(op, "!");
}

bool isBoolProducer(const char *op) {
  return isCompareOp(op) || isLogicOp(op);
}

bool isCondGoto(const char *op) {
  return !std::strcmp(op, "cngoto") || !std::strcmp(op, "ckgoto") ||
         !std::strcmp(op, "cnkgoto");
}

bool isGotoOp(const char *op) {
  return !std::strcmp(op, "kgoto") || !std::strcmp(op, "igoto") ||
         !std::strcmp(op, "goto");
}

bool isSyntheticLabel(const char *s) {
  return s && std::strncmp(s, "__synthetic_", 12) == 0;
}

bool isLabelNode(const TREE *s, const TokenIds &ids) {
  if (!s || !s->value || !s->value->lexeme) return false;
  if (s->left || s->right) return false;
  if (ids.label >= 0) return s->type == ids.label;
  return isSyntheticLabel(s->value->lexeme);
}

std::string cLabelName(const std::string &s) {
  std::string out = "udo_lbl_";
  for (char c : s) out += std::isalnum((unsigned char)c) ? c : '_';
  return out;
}

char normStorageRate(char c) {
  if (c == 'B' || c == 'b') return c == 'B' ? 'k' : 'i';
  return normRate(c);
}

bool isGetOp(const char *op) {
  return !std::strcmp(op, "##array_get") ||
         !std::strcmp(op, "##array_get_init");
}

bool isSetOp(const char *op) {
  return !std::strcmp(op, "##array_set") ||
         !std::strcmp(op, "##array_init");
}

int rateMax(char a, char b) {
  int ra = (a == 'a') ? 2 : (a == 'k') ? 1 : (a == 'i') ? 0 : -1;
  int rb = (b == 'a') ? 2 : (b == 'k') ? 1 : (b == 'i') ? 0 : -1;
  if (ra < 0 || rb < 0) return -1;
  return ra > rb ? ra : rb;
}

char rateFromInt(int r) {
  return r == 2 ? 'a' : r == 1 ? 'k' : 'i';
}

std::string tokenText(const TREE *t) {
  if (!t || !t->value) return "<unknown>";
  if (t->value->lexeme && *t->value->lexeme) return t->value->lexeme;
  if (t->value->optype && *t->value->optype) return t->value->optype;
  return "<unknown>";
}

std::string fieldName(const std::string &key) {
  std::string s;
  for (char c : key) {
    if (std::isalnum((unsigned char)c)) s += c;
  }
  return s;
}

const char *helpersCpp = R"CPP(
static inline size_t udo_count(const ARRAYDAT *a) {
  size_t n = 1;
  for (int d = 0; d < a->dimensions; ++d)
    n *= (size_t)(a->sizes[d] > 0 ? a->sizes[d] : 0);
  return n;
}
static inline size_t udo_stride(const ARRAYDAT *a) {
  return (size_t)a->arrayMemberSize / sizeof(cs_float);
}
static int udo_shape_match(CSOUND *csound, const ARRAYDAT *a,
                           const ARRAYDAT *b, int dims) {
  if (UNLIKELY(a->dimensions != dims || b->dimensions != dims))
    return csound->InitError(csound, Str("udo_compile: array rank mismatch\n"));
  for (int d = 0; d < dims; ++d) {
    if (UNLIKELY(a->sizes[d] != b->sizes[d]))
      return csound->InitError(csound, Str("udo_compile: array size mismatch\n"));
  }
  return OK;
}
static void udo_alloc_temp(CSOUND *csound, ARRAYDAT *dst, AUXCH *aux,
                           int32_t *sizes, int dims, const ARRAYDAT *shape,
                           const CS_TYPE *etype, size_t memberBytes) {
  size_t count = 1;
  for (int d = 0; d < dims; ++d) {
    sizes[d] = shape->sizes[d];
    count *= (size_t)sizes[d];
  }
  size_t bytes = count * memberBytes;
  if (bytes < memberBytes) bytes = memberBytes;
  csound->AuxAlloc(csound, bytes, aux);
  std::memset(dst, 0, sizeof(*dst));
  dst->dimensions = dims;
  dst->sizes = sizes;
  dst->arrayMemberSize = (int32_t)memberBytes;
  dst->arrayType = etype;
  dst->data = (cs_float *)aux->auxp;
  dst->allocated = 0;
  dst->storage = NULL;
}
static void udo_copy_asig(cs_float *dst, const cs_float *src,
                          uint32_t offset, uint32_t nsmps, uint32_t early) {
  if (UNLIKELY(offset)) std::memset(dst, 0, offset * sizeof(cs_float));
  std::memcpy(dst + offset, src + offset, (nsmps - offset) * sizeof(cs_float));
  if (UNLIKELY(early))
    std::memset(dst + nsmps, 0, early * sizeof(cs_float));
}
)CPP";

bool extractOpcodesName(const char *orc, std::string &name,
                        size_t &nameOffset, size_t &nameLength) {
  const char *p = orc;
  while (*p) {
    while (*p && std::isspace((unsigned char)*p))
      p++;
    if (std::strncmp(p, "opcode", 6) == 0 &&
        !std::isalnum((unsigned char)p[6]) && p[6] != '_') {
      p += 6;
      while (*p && std::isspace((unsigned char)*p))
        p++;
      const char *start = p;
      if (std::isalpha((unsigned char)*p) || *p == '_') {
        while (std::isalnum((unsigned char)*p) || *p == '_')
          p++;
        name.assign(start, p - start);
        nameOffset = (size_t)(start - orc);
        nameLength = (size_t)(p - start);
        return true;
      }
      return false;
    }
    while (*p && *p != '\n')
      p++;
  }
  return false;
}

} // namespace

int generateUdoCpp(CSOUND *csound, const char *orc,
                   std::string &cpp, std::string &name,
                   std::string &outypes, std::string &intypes,
                   std::string &err) {
  cpp.clear();
  name.clear();
  outypes.clear();
  intypes.clear();
  err.clear();
  if (!orc || !*orc) {
    err = "empty UDO code";
    return NOTOK;
  }
  {
    char quote = 0;
    for (size_t i = 0; i < std::strlen(orc); ++i) {
      char c = orc[i];
      if (quote) {
        if (c == quote && (i == 0 || orc[i - 1] != '\\')) quote = 0;
      } else if (c == '"' || c == '\'') {
        quote = c;
      } else if (c == '?') {
        err = "ternary ?: operator is not supported yet";
        return NOTOK;
      }
    }
  }
  std::string expected;
  size_t nameOff = 0, nameLen = 0;
  if (!extractOpcodesName(orc, expected, nameOff, nameLen)) {
    err = "expected an 'opcode' definition";
    return NOTOK;
  }
  std::string probeName = "__udo_src_" + expected;
  std::string patched = orc;
  patched.replace(nameOff, nameLen, probeName);

  TREE *root = csound->parseOrc(csound, patched.c_str());
  if (!root) {
    err = "failed to parse UDO source";
    return NOTOK;
  }
  TREE *udo = root->next;
  if (!udo || udo->next || !udo->left || !udo->left->value ||
      !udo->left->value->lexeme || !udo->right) {
    csound->deleteTree(csound, root);
    err = "expected exactly one well-formed opcode definition";
    return NOTOK;
  }
  if (probeName != udo->left->value->lexeme) {
    csound->deleteTree(csound, root);
    err = "parsed UDO name does not match source";
    return NOTOK;
  }
  name = expected;

  const TokenIds &ids = getTokenIds(csound);
  if (!ids.valid) {
    csound->deleteTree(csound, root);
    err = "could not determine Csound parser token ids";
    return NOTOK;
  }

  UdoType outType;
  if (!parseOutDecl(udo->left->left, outType)) {
    csound->deleteTree(csound, root);
    err = "missing or unsupported UDO output type";
    return NOTOK;
  }

  std::vector<UdoSig> ins;
  for (TREE *t = udo->left->right; t; t = t->next) {
    if (!t->value) {
      csound->deleteTree(csound, root);
      err = "malformed UDO input argument";
      return NOTOK;
    }
    if (t->type == ids.ident && t->value->lexeme &&
        std::strcmp(t->value->lexeme, "0") == 0)
      continue;
    UdoType ty;
    if (!parseTypeString(t->value->optype, ty)) {
      csound->deleteTree(csound, root);
      err = std::string("unsupported input type for '") + tokenText(t) + "'";
      return NOTOK;
    }
    ins.push_back({ty, t->value->lexeme ? t->value->lexeme : ""});
  }

  /* zero-input UDOs are allowed */

  std::map<std::string, UdoVar> vars;
  std::vector<std::string> fields;
  std::map<std::string, std::string> privBufs;
  std::ostringstream initAlloc, initCode, perfPrologue, perfEpilogue;
  struct PerfStmt { std::string code; char rate = 'k'; };
  std::vector<PerfStmt> perfStmts;
  std::map<std::string, int> inputIndexByName;
  std::set<int> dirtyInputs;
  auto addField = [&](const std::string &decl) {
    fields.push_back("  " + decl + "\n");
  };
  for (size_t i = 0; i < ins.size(); ++i) {
    UdoType ty = ins[i].type;
    UdoVar v;
    v.type = ty;
    if (ty.dims > 0) {
      v.arr = "p->in" + std::to_string(i);
    } else if (ty.rate == 'a') {
      std::string var = "in_" + std::to_string(i);
      addField("cs_float *" + var + ";");
      addField("AUXCH aux_" + var + ";");
      initAlloc << "  csound->AuxAlloc(csound, CS_KSMPS * sizeof(cs_float), "
                << "&p->aux_" << var << ");\n"
                << "  p->" << var << " = (cs_float *) p->aux_" << var << ".auxp;\n";
      perfPrologue << "  udo_copy_asig(p->" << var << ", p->in" << i
                   << ", offset, nsmps, early);\n";
      v.scalar = "p->" + var;
      v.sample = "p->" + var + "[n]";
    } else {
      std::string var = "in_" + std::to_string(i);
      addField("cs_float " + var + ";");
      initAlloc << "  p->" << var << " = *p->in" << i << ";\n";
      if (ty.rate == 'k')
        perfPrologue << "  p->" << var << " = *p->in" << i << ";\n";
      v.scalar = "p->" + var;
      v.sample = v.scalar;
    }
    vars[ins[i].name] = v;
    inputIndexByName[ins[i].name] = (int)i;
  }

  std::vector<TREE*> stmts;
  TREE *xout = nullptr;
  for (TREE *s = udo->right; s; s = s->next) {
    if (!s->value || !s->value->lexeme) {
      csound->deleteTree(csound, root);
      err = "malformed UDO statement";
      return NOTOK;
    }
    const char *opname = s->value->lexeme;
    if (!std::strcmp(opname, "xin")) continue;
    if (!std::strcmp(opname, "setksmps")) continue;
    if (!std::strcmp(opname, "xout")) {
      if (xout) {
        csound->deleteTree(csound, root);
        err = "multiple xout statements are not supported";
        return NOTOK;
      }
      xout = s;
      continue;
    }
    if (isLabelNode(s, ids)) {
      if (!isSyntheticLabel(s->value->lexeme)) {
        csound->deleteTree(csound, root);
        err = "only lowered synthetic control-flow labels are supported";
        return NOTOK;
      }
      stmts.push_back(s);
      continue;
    }
    if (std::strncmp(opname, "loop", 4) == 0) {
      err = "for-in/loop opcodes are not supported yet";
      csound->deleteTree(csound, root);
      return NOTOK;
    }
    bool isBuiltin = !std::strcmp(opname, "int") || !std::strcmp(opname, "frac") ||
                     !std::strcmp(opname, "floor") || !std::strcmp(opname, "ceil") ||
                     !std::strcmp(opname, "round") || !std::strcmp(opname, "abs") ||
                     !std::strcmp(opname, "sqrt") || !std::strcmp(opname, "sin") ||
                     !std::strcmp(opname, "cos") || !std::strcmp(opname, "exp") ||
                     !std::strcmp(opname, "log");
    bool allowed = s->type == ids.opcall &&
                   (isArithOp(opname) || isGetOp(opname) || isSetOp(opname) ||
                    isBoolProducer(opname) || isCondGoto(opname) || isGotoOp(opname) ||
                    isBuiltin ||
                    !std::strcmp(opname, "=") || !std::strcmp(opname, "init") ||
                    !std::strcmp(opname, "lenarray"));
    if (!allowed && s->type == 286 && !std::strcmp(opname, "="))
      allowed = true;
    if (!allowed) {
      err = std::string("unsupported opcode '") + tokenText(s) + "' in UDO body";
      csound->deleteTree(csound, root);
      return NOTOK;
    }
    stmts.push_back(s);
  }
  if (!xout || !xout->right || xout->right->next) {
    csound->deleteTree(csound, root);
    err = "stage 3 requires a single-expression xout";
    return NOTOK;
  }
  for (TREE *s : stmts) {
    const char *opname = s->value ? s->value->lexeme : nullptr;
    if (!opname) continue;
    if (isCondGoto(opname) || isGotoOp(opname)) {
      TREE *tgt = (isCondGoto(opname) && s->right && s->right->next) ? s->right->next : s->right;
      if (!tgt || !tgt->value || !tgt->value->lexeme || !isSyntheticLabel(tgt->value->lexeme)) {
        csound->deleteTree(csound, root);
        err = "only lowered synthetic control-flow labels are supported";
        return NOTOK;
      }
    }
  }


  auto ensureScalarVar = [&](const std::string &key, char rate,
                             UdoVar &v) -> bool {
    if (key.empty() || (rate != 'i' && rate != 'k' && rate != 'a'))
      return false;
    std::string fld = fieldName(key);
    std::string var = (key[0] == '#') ? "tmp_" + fld : "var_" + fld;
    if (vars.find(key) != vars.end()) {
      v = vars[key];
      return v.type.dims == 0 && v.type.rate == rate;
    }
    if (rate == 'a') {
      addField("cs_float *" + var + ";");
      addField("AUXCH aux_" + var + ";");
      initAlloc << "  csound->AuxAlloc(csound, CS_KSMPS * sizeof(cs_float), "
                << "&p->aux_" << var << ");\n"
                << "  p->" << var << " = (cs_float *) p->aux_" << var << ".auxp;\n";
      v.type = {rate, 0};
      v.scalar = "p->" + var;
      v.sample = "p->" + var + "[n]";
    } else {
      addField("cs_float " + var + ";");
      initAlloc << "  p->" << var << " = (cs_float)0;\n";
      v.type = {rate, 0};
      v.scalar = "p->" + var;
      v.sample = v.scalar;
    }
    v.arr.clear();
    vars[key] = v;
    return true;
  };

  auto ensureArrayVar = [&](const std::string &key, UdoType ty,
                            const std::string &shapeExpr, UdoVar &v) -> bool {
    if (key.empty() || ty.dims < 1 || ty.dims > MAX_UDO_DIMS) return false;
    std::string fld = fieldName(key);
    std::string var = (key[0] == '#') ? "tmp_" + fld : "var_" + fld;
    if (vars.find(key) != vars.end()) {
      v = vars[key];
      return v.type.dims == ty.dims && v.type.rate == ty.rate;
    }
    addField("ARRAYDAT " + var + ";");
    addField("AUXCH aux_" + var + ";");
    addField("int32_t sizes_" + var + "[" + std::to_string(MAX_UDO_DIMS) + "];");
    std::string memberBytes = ty.rate == 'a'
      ? "((size_t)CS_KSMPS * sizeof(cs_float))" : "sizeof(cs_float)";
    if (shapeExpr != "NULL") {
      initAlloc << "  udo_alloc_temp(csound, &p->" << var << ", &p->aux_" << var
                << ", p->sizes_" << var << ", " << ty.dims << ", " << shapeExpr
                << ", csound->GetType(csound, \"" << ty.rate << "\"), "
                << memberBytes << ");\n";
    } else {
      initAlloc << "  std::memset(&p->" << var << ", 0, sizeof(ARRAYDAT));\n"
                << "  p->" << var << ".dimensions = 0;\n"
                << "  p->" << var << ".sizes = p->sizes_" << var << ";\n"
                << "  p->" << var << ".arrayMemberSize = (int32_t)(" << memberBytes << ");\n"
                << "  p->" << var << ".arrayType = csound->GetType(csound, \"" << ty.rate << "\");\n";
    }
    v.type = ty;
    v.scalar.clear();
    v.sample.clear();
    v.arr = "&p->" + var;
    vars[key] = v;
    return true;
  };

  auto addPerf = [&](const std::string &code, char rate) {
    if (!code.empty()) perfStmts.push_back({code, rate});
  };

  auto evalOperand = [&](TREE *t, bool inLoop, UdoVar &out) -> bool {
    if (isNumber(t)) {
      std::string txt = t->value->lexeme;
      char r = txt.find('.') != std::string::npos ? 'k' : 'i';
      out = {{r, 0}, txt, txt, ""};
      return true;
    }
    if (t->value && t->value->lexeme &&
        (t->type == ids.ident || t->type == ids.typedIdent)) {
      const char *nm = t->value->lexeme;
      if (!std::strcmp(nm, "ksmps")) { out = {{'i',0},"CS_KSMPS","CS_KSMPS",""}; return true; }
      if (!std::strcmp(nm, "sr")) { out = {{'i',0},"GetLocalSr(&p->h)","GetLocalSr(&p->h)",""}; return true; }
      if (!std::strcmp(nm, "kr")) { out = {{'i',0},"GetLocalKr(&p->h)","GetLocalKr(&p->h)",""}; return true; }
      auto it = vars.find(nm);
      if (it != vars.end()) {
        out = it->second;
        if (out.type.rate == 'a' && out.type.dims == 0 && !inLoop) {
          err = std::string("a-rate operand '") + nm +
                "' used in scalar context";
          return false;
        }
        return true;
      }
      // allow undeclared scalar vars that appear in lowered code; create lazily as k
      if (t->value->optype && *t->value->optype) {
        UdoType ty;
        if (parseTypeString(t->value->optype, ty) && ty.dims == 0) {
          if (!ensureScalarVar(nm, ty.rate, out)) return false;
          return true;
        }
      }
      std::string name = nm;
      char infer = 'k';
      if (name.size() > 1 && name[0] == '#') infer = normStorageRate(name[1]);
      if (!ensureScalarVar(name, infer, out)) return false;
      return true;
    }
    return false;
  };

  auto operandExpr = [&](const UdoVar &v, const std::string &j,
                         const std::string &n, bool inLoop) -> std::string {
    if (v.type.dims > 0) {
      std::string idx = j.empty() ? "0" : j;
      std::string ptr = "(" + v.arr + ")";
      std::string off = "[" + idx + " * udo_stride(" + v.arr + ")";
      if (!n.empty()) off += " + " + n;
      off += "]";
      return ptr + "->data" + off;
    }
    if (v.type.rate == 'a') return inLoop ? v.sample : v.scalar;
    return v.scalar;
  };

  auto combineExpr = [&](const char *op, const std::string &l,
                         const std::string &r) -> std::string {
    if (const char *fn = opFunc(op))
      return std::string(fn) + "(" + l + ", " + r + ")";
    return "(" + l + " " + opCpp(op) + " " + r + ")";
  };

  auto emitShapeChecks = [&](std::ostream &os, const std::vector<UdoVar> &arrs,
                             int dims) {
    for (size_t i = 1; i < arrs.size(); ++i)
      os << "  if (UNLIKELY(udo_shape_match(csound, " << arrs[0].arr << ", "
         << arrs[i].arr << ", " << dims << ") != OK)) return NOTOK;\n";
  };

  auto emitArrayCopy = [&](std::ostream &os, const std::string &dst,
                           const std::string &src, char rate, int dims) {
    os << "  {\n"
       << "    const ARRAYDAT *_src = " << src << ";\n"
       << "    ARRAYDAT *_dst = " << dst << ";\n"
       << "    if (UNLIKELY(_src->dimensions != " << dims
       << " || _dst->dimensions != " << dims << "))\n"
       << "      return csound->PerfError(csound, &p->h, "
       << "Str(\"udo_compile: array rank mismatch\\n\"));\n"
       << "    size_t _count = udo_count(_src);\n";
    for (int d = 0; d < dims; ++d)
      os << "    if (UNLIKELY(_dst->sizes[" << d << "] != _src->sizes[" << d
         << "]))\n"
         << "      return csound->PerfError(csound, &p->h, "
         << "Str(\"udo_compile: array size mismatch\\n\"));\n";
    if (rate == 'a') {
      os << "    size_t _ds = udo_stride(_dst);\n"
         << "    size_t _ss = udo_stride(_src);\n"
         << "    for (size_t _j = 0; _j < _count; ++_j) {\n"
         << "      udo_copy_asig(_dst->data + _j * _ds, "
         << "_src->data + _j * _ss, offset, nsmps, early);\n"
         << "    }\n";
    } else {
      os << "    std::memcpy(_dst->data, _src->data, "
         << "_count * udo_stride(_dst) * sizeof(cs_float));\n";
    }
    os << "  }\n";
  };

  auto emitGuardedAccess = [&](std::ostream &os, const std::string &base,
                               const std::string &idx, bool isWrite,
                               const std::string &val, const std::string &target,
                               bool atInit,
                               const std::string &limitExpr = "CS_KSMPS") {
    std::string errFn = atInit ? "InitError" : "PerfError";
    std::string errArg = atInit ? "csound, " : "csound, &p->h, ";
    std::string kind = isWrite ? "write" : "read";
    os << "  {\n"
       << "    cs_double _d = (cs_double)(" << idx << ");\n"
       << "    if (UNLIKELY(!(_d >= 0.0 && _d < (cs_double)(" << limitExpr << "))))\n"
       << "      return csound->" << errFn << "(" << errArg
       << "Str(\"Out of range in a-vector " << kind << " (%g)\\n\"), _d);\n"
       << "    uint32_t _ndx = (uint32_t)_d;\n";
    if (!atInit && limitExpr == "CS_KSMPS") {
      os << "    uint32_t _ofs = p->h.insdshead->ksmps_offset;\n"
         << "    uint32_t _end = CS_KSMPS - p->h.insdshead->ksmps_no_end;\n"
         << "    if (UNLIKELY(_ndx < _ofs || _ndx >= _end))\n"
         << "      csound->Warning(csound, "
         << "Str(\"index %u outside sample-accurate bounds [%u, %u)\\n\"), "
         << "_ndx, _ofs, _end);\n";
    }
    if (isWrite)
      os << "    (" << base << ")[_ndx] = " << val << ";\n";
    else
      os << "    " << target << " = (" << base << ")[_ndx];\n";
    os << "  }\n";
  };

  auto emitArrayScalarAccess = [&](std::ostream &os, const UdoVar &base,
                                    const std::string &idxExpr,
                                    bool isWrite, const std::string &val,
                                    const std::string &target,
                                    bool atInit) {
    std::string errFn = atInit ? "InitError" : "PerfError";
    std::string errArg = atInit ? "csound, " : "csound, &p->h, ";
    std::string kind = isWrite ? "write" : "read";
    os << "  {\n"
       << "    ARRAYDAT *_arr = " << base.arr << ";\n"
       << "    cs_double _d = (cs_double)(" << idxExpr << ");\n"
       << "    size_t _n = (_arr->sizes && _arr->dimensions > 0) ? (size_t)_arr->sizes[0] : 0;\n"
       << "    if (UNLIKELY(!(_d >= 0.0 && _d < (cs_double)_n)))\n"
       << "      return csound->" << errFn << "(" << errArg
       << "Str(\"Out of range in array " << kind << " (%g)\\n\"), _d);\n"
       << "    size_t _ndx = (size_t)_d;\n";
    if (isWrite)
      os << "    _arr->data[_ndx] = " << val << ";\n";
    else
      os << "    " << target << " = _arr->data[_ndx];\n";
    os << "  }\n";
  };

  auto emitArray1DInit = [&](std::ostream &os, const UdoVar &arr,
                              const std::string &lenExpr,
                              bool atInit) {
    std::string errFn = atInit ? "InitError" : "PerfError";
    std::string errArg = atInit ? "csound, " : "csound, &p->h, ";
    std::string auxExpr = arr.arr;
    if (auxExpr.rfind("&p->", 0) == 0) auxExpr = "&p->aux_" + auxExpr.substr(4);
    os << "  {\n"
       << "    size_t _n = (size_t)(" << lenExpr << ");\n"
       << "    ARRAYDAT *_ad = " << arr.arr << ";\n"
       << "    if (UNLIKELY(_n == 0)) return csound->" << errFn << "(" << errArg
       << "Str(\"udo_compile: zero-length array init\"));\n"
       << "    if (_ad->dimensions != 1 || _ad->sizes[0] != (int32_t)_n) {\n"
       << "      csound->AuxAlloc(csound, _n * sizeof(cs_float), " << auxExpr << ");\n"
       << "      _ad->dimensions = 1;\n"
       << "      _ad->sizes[0] = (int32_t)_n;\n"
       << "      _ad->data = (cs_float *)(" << auxExpr << ")->auxp;\n"
       << "      _ad->arrayMemberSize = (int32_t)sizeof(cs_float);\n"
       << "      _ad->arrayType = csound->GetType(csound, \"k\");\n"
       << "      _ad->allocated = 0;\n"
       << "      _ad->storage = NULL;\n"
       << "      std::memset(_ad->data, 0, _n * sizeof(cs_float));\n"
       << "    }\n"
       << "  }\n";
  };
  auto markWritten = [&](const std::string &key) {
    auto it = inputIndexByName.find(key);
    if (it != inputIndexByName.end()) dirtyInputs.insert(it->second);
  };

  auto emitScalarAssign = [&](const UdoVar &target, const std::string &scalarExpr,
                              const std::string &sampleExpr) {
    if (target.type.rate == 'i') {
      initCode << "  " << target.scalar << " = " << scalarExpr << ";\n";
    } else if (target.type.rate == 'k') {
      addPerf("  " + target.scalar + " = " + scalarExpr + ";\n", 'k');
    } else {
      std::string c;
      c += "  for (uint32_t n = offset; n < nsmps; n++) {\n";
      c += "    " + target.sample + " = " + sampleExpr + ";\n";
      c += "  }\n";
      addPerf(c, 'a');
    }
  };


  bool ok = true;
  bool perfContext = (outType.rate != 'i');
  for (TREE *s : stmts) {
    if (!s->value || !s->value->lexeme) continue;
    const char *op = s->value->lexeme;
    if (!std::strcmp(op, "kgoto") || !std::strcmp(op, "cnkgoto") || !std::strcmp(op, "ckgoto"))
      perfContext = true;
    if (s->left && s->left->value && s->left->value->lexeme) {
      char c = s->left->value->lexeme[0] == '#' ? s->left->value->lexeme[1] : 0;
      if (c == 'k' || c == 'a' || c == 'B') perfContext = true;
    }
  }
  std::set<std::string> labelNames;
  for (TREE *s : stmts) {
    if (isLabelNode(s, ids)) labelNames.insert(s->value->lexeme);
  }
  auto addCtrl = [&](const std::string &code) {
    if (perfContext) addPerf(code, 'k');
    else initCode << code;
  };
  auto promoteRate = [&](char r, const std::string &key) -> char {
    if (perfContext && r == 'i' && (key.empty() || key[0] != '#')) return 'k';
    return r;
  };
  for (TREE *s : stmts) {
    const char *opname = s->value->lexeme;
    if (isLabelNode(s, ids)) {
      addCtrl(std::string(cLabelName(opname)) + ":;\n");
      continue;
    }
    if (isGotoOp(opname)) {
      if (!s->right || !s->right->value || !s->right->value->lexeme ||
          !isSyntheticLabel(s->right->value->lexeme)) {
        err = "unsupported goto target"; ok = false; break;
      }
      if (labelNames.find(s->right->value->lexeme) == labelNames.end()) {
        err = "undefined control-flow label"; ok = false; break;
      }
      addCtrl("  goto " + cLabelName(s->right->value->lexeme) + ";\n");
      continue;
    }
    if (isCondGoto(opname)) {
      if (!s->right || !s->right->next || !s->right->value || !s->right->value->lexeme ||
          !s->right->next->value || !s->right->next->value->lexeme) {
        err = "malformed conditional goto"; ok = false; break;
      }
      UdoVar cond;
      if (!evalOperand(s->right, false, cond) || cond.type.dims != 0 || cond.type.rate == 'a') {
        err = "unsupported control-flow condition (sample-by-sample a-rate control flow is not supported)";
        ok = false; break;
      }
      std::string target = s->right->next->value->lexeme;
      if (!isSyntheticLabel(target.c_str())) { err = "unsupported goto target"; ok = false; break; }
      if (labelNames.find(target) == labelNames.end()) {
        err = "undefined control-flow label"; ok = false; break;
      }
      const char *cmp = !std::strcmp(opname, "ckgoto") ? "!= 0" : "== 0";
      addCtrl("  if (" + cond.scalar + " " + cmp + ") goto " + cLabelName(target) + ";\n");
      continue;
    }
    if (isBoolProducer(opname)) {
      TREE *lt = s->left;
      if (!lt || !lt->value || !lt->value->lexeme) { err = "malformed boolean expression"; ok = false; break; }
      std::string key = lt->value->lexeme;
      char tr = key.size() > 1 ? normStorageRate(key[1]) : 0;
      tr = promoteRate(tr, key);
      UdoVar target;
      if (!ensureScalarVar(key, tr, target) || target.type.rate == 'a') {
        err = "unsupported boolean target"; ok = false; break;
      }
      markWritten(key);
      if (!std::strcmp(opname, "!")) {
        if (!s->right || s->right->next) { err = "malformed logical not"; ok = false; break; }
        UdoVar v;
        if (!evalOperand(s->right, false, v) || v.type.dims != 0 || v.type.rate == 'a') {
          err = "unsupported logical operand"; ok = false; break;
        }
        emitScalarAssign(target, "((" + v.scalar + ") == 0 ? (cs_float)1 : (cs_float)0)", "");
        continue;
      }
      if (!s->right || !s->right->next) { err = "malformed boolean expression"; ok = false; break; }
      UdoVar lhs, rhs;
      if (!evalOperand(s->right, false, lhs) || !evalOperand(s->right->next, false, rhs) ||
          lhs.type.dims != 0 || rhs.type.dims != 0 || lhs.type.rate == 'a' || rhs.type.rate == 'a') {
        err = "unsupported boolean operands (a-rate conditions are not supported)"; ok = false; break;
      }
      std::string expr;
      if (isCompareOp(opname)) {
        const char *cmp = cmpCpp(opname);
        expr = "((" + lhs.scalar + " " + cmp + " " + rhs.scalar + ") ? (cs_float)1 : (cs_float)0)";
      } else {
        const char *lop = !std::strcmp(opname, "&&") ? "&&" : "||";
        expr = "(((" + lhs.scalar + ") != 0 " + lop + " (" + rhs.scalar + ") != 0) ? (cs_float)1 : (cs_float)0)";
      }
      emitScalarAssign(target, expr, "");
      continue;
    }
    if (isArithOp(opname)) {
      TREE *lt = s->left;
      if (!lt || !lt->value || !lt->value->lexeme || !s->right ||
          !s->right->next) {
        err = "malformed expression statement in UDO body";
        ok = false;
        break;
      }
      std::string key = lt->value->lexeme;
      char targetRate = key.size() > 1 ? normRate(key[1]) : 0;
      UdoVar lhs, rhs;
      if (!evalOperand(s->right, true, lhs) ||
          !evalOperand(s->right->next, true, rhs)) {
        if (err.empty()) err = "unsupported operand in expression";
        ok = false;
        break;
      }
      bool arrayTarget = key.size() > 1 && key[key.size() - 1] == ']' &&
                         key[key.size() - 2] == '[';
      if (arrayTarget) {
        if (!targetRate) {
          err = "unrecognized array temporary rate";
          ok = false;
          break;
        }
        int dims = lhs.type.dims > 0 ? lhs.type.dims : rhs.type.dims;
        if (dims < 1 || (lhs.type.dims > 0 && lhs.type.dims != dims) ||
            (rhs.type.dims > 0 && rhs.type.dims != dims)) {
          err = "array expression rank mismatch";
          ok = false;
          break;
        }
        UdoVar target;
        if (!ensureArrayVar(key, {targetRate, dims},
                            lhs.type.dims > 0 ? lhs.arr : rhs.arr, target)) {
          err = "could not allocate array temporary";
          ok = false;
          break;
        }
        std::vector<UdoVar> arrs;
        if (lhs.type.dims > 0) arrs.push_back(lhs);
        if (rhs.type.dims > 0) arrs.push_back(rhs);
        std::ostringstream dst;
        emitShapeChecks(dst, arrs, dims);
        dst << "  {\n"
            << "    const ARRAYDAT *_sh = "
            << (lhs.type.dims > 0 ? lhs.arr : rhs.arr) << ";\n"
            << "    ARRAYDAT *_dst = " << target.arr << ";\n"
            << "    size_t _count = udo_count(_sh);\n";
        if (targetRate == 'a') {
          dst << "    size_t _ds = udo_stride(_dst);\n"
              << "    for (size_t _j = 0; _j < _count; ++_j) {\n"
              << "      cs_float *_d = _dst->data + _j * _ds;\n"
              << "      if (UNLIKELY(offset)) "
              << "std::memset(_d, 0, offset * sizeof(cs_float));\n"
              << "      if (UNLIKELY(early)) "
              << "std::memset(_d + nsmps, 0, early * sizeof(cs_float));\n"
              << "      for (uint32_t _n = offset; _n < nsmps; ++_n) {\n"
              << "        _d[_n] = " << combineExpr(opname,
                   operandExpr(lhs, "_j", "_n", true),
                   operandExpr(rhs, "_j", "_n", true)) << ";\n"
              << "      }\n    }\n";
        } else {
          dst << "    size_t _ds = udo_stride(_dst);\n"
              << "    for (size_t _j = 0; _j < _count; ++_j) {\n"
              << "      _dst->data[_j * _ds] = " << combineExpr(opname,
                   operandExpr(lhs, "_j", "", false),
                   operandExpr(rhs, "_j", "", false)) << ";\n"
              << "    }\n";
        }
        dst << "  }\n";
        if (targetRate == 'i') initCode << dst.str();
        else addPerf(dst.str(), targetRate);
        continue;
      }
      UdoVar target;
      if (key[0] == '#') {
        if (!targetRate) {
          err = "unrecognized temporary variable rate";
          ok = false;
          break;
        }
        if (!ensureScalarVar(key, targetRate, target)) {
          err = "could not allocate temporary variable";
          ok = false;
          break;
        }
      } else {
        UdoType ty;
        if (parseTypeString(lt->value->optype, ty) && ty.dims == 0) {
          // typed
        } else {
          int rr = rateMax(lhs.type.rate, rhs.type.rate);
          char infer = (rr >= 0) ? rateFromInt(rr) : (targetRate ? targetRate : 'k');
          if (infer != 'i' && infer != 'k' && infer != 'a') infer = 'k';
          ty = {promoteRate(infer, key), 0};
        }
        if (!ensureScalarVar(key, ty.rate, target)) {
          err = "could not allocate local variable";
          ok = false;
          break;
        }
      }
      int r = rateMax(lhs.type.rate, rhs.type.rate);
      if (r >= 0 && target.type.rate != 'a' && rateFromInt(r) == 'a') {
        err = "a-rate expression assigned to scalar target";
        ok = false;
        break;
      }
      markWritten(key);
      emitScalarAssign(target, combineExpr(opname, lhs.scalar, rhs.scalar),
                       combineExpr(opname, lhs.sample, rhs.sample));
      continue;
    }

    if (!std::strcmp(opname, "=")) {
      TREE *lt = s->left;
      if (!lt || !lt->value || !lt->value->lexeme || !s->right) {
        err = "malformed assignment statement in UDO body";
        ok = false;
        break;
      }
      std::string key = lt->value->lexeme;
      UdoVar rhs;
      if (!evalOperand(s->right, true, rhs)) {
        if (err.empty()) err = "unsupported operand in assignment";
        ok = false;
        break;
      }
      if (rhs.type.dims > 0) {
        UdoType ty;
        if (lt->value->optype && *lt->value->optype) {
          if (!parseTypeString(lt->value->optype, ty)) {
            err = "unsupported array variable type";
            ok = false;
            break;
          }
        } else {
          ty = rhs.type;
        }
        if (ty.dims != rhs.type.dims || ty.rate != rhs.type.rate) {
          err = "array assignment type mismatch";
          ok = false;
          break;
        }
        UdoVar target;
        if (!ensureArrayVar(key, ty, rhs.arr, target)) {
          err = "could not allocate array variable";
          ok = false;
          break;
        }
        std::ostringstream dst;
        emitArrayCopy(dst, target.arr, rhs.arr, ty.rate, ty.dims);
        if (ty.rate == 'i') initCode << dst.str();
        else addPerf(dst.str(), ty.rate);
        continue;
      }
      char rate = rhs.type.rate;
      if (key[0] == '#' && key.size() > 1) rate = normStorageRate(key[1]);
      else if (lt->value->optype && *lt->value->optype) {
        UdoType ty;
        if (parseTypeString(lt->value->optype, ty) && ty.dims == 0) {
          rate = ty.rate;
        } else {
          // keep rhs rate for untyped vars
        }
      } else {
        auto it = vars.find(key);
        if (it != vars.end() && it->second.type.dims == 0) rate = it->second.type.rate;
      }
      rate = promoteRate(rate, key);
      UdoVar target;
      if (!ensureScalarVar(key, rate, target)) {
        err = "could not allocate assignment target";
        ok = false;
        break;
      }
      markWritten(key);
      emitScalarAssign(target, rhs.scalar, rhs.sample);
      continue;
    }

    if (!std::strcmp(opname, "lenarray")) {
      if (!s->left || !s->left->value || !s->left->value->lexeme || !s->right || !s->right->value) {
        err = "malformed lenarray"; ok = false; break;
      }
      std::string key = s->left->value->lexeme;
      UdoVar base;
      if (!evalOperand(s->right, false, base) || base.type.dims != 1) {
        err = "lenarray supports 1D arrays only"; ok = false; break;
      }
      char tr = normStorageRate(key.size()>1 && key[0]=='#' ? key[1] : key[0]);
      if (!tr) tr = 'i';
      UdoVar target;
      if (!ensureScalarVar(key, tr, target)) { err="could not allocate lenarray target"; ok=false; break; }
      markWritten(key);
      std::string expr = "(cs_float)(((const ARRAYDAT *)(" + base.arr + "))->sizes[0])";
      emitScalarAssign(target, expr, expr);
      continue;
    }

    if (!std::strcmp(opname, "init")) {
      if (!s->left || !s->left->value || !s->left->value->lexeme || !s->right) {
        err = "malformed init"; ok = false; break;
      }
      std::string key = s->left->value->lexeme;
      // array init: kArr[] init n
      bool isArr = false;
      if (s->left->type == 326 || (key.size()>2 && key[key.size()-1]==']')) isArr = true;
      // detect array from left node children (bracket) or typed op
      TREE *lt = s->left;
      if (lt->right && lt->right->value && lt->right->value->lexeme && std::strcmp(lt->right->value->lexeme,"[")==0) isArr = true;
      if (isArr) {
        std::string arrName = key;
        // strip [] if present
        if (arrName.size()>2 && arrName[arrName.size()-1]==']' && arrName[arrName.size()-2]=='[')
          arrName = arrName.substr(0, arrName.size()-2);
        // allow left lexeme to be the var name; ensure array var
        UdoVar arr;
        auto itv = vars.find(arrName);
        if (itv == vars.end() || itv->second.type.dims == 0) {
          if (!ensureArrayVar(arrName, {'k',1}, "NULL", arr)) { err="could not allocate array for init"; ok=false; break; }
        } else arr = itv->second;
        UdoVar lenv; 
        if (!evalOperand(s->right,false,lenv) || lenv.type.dims!=0) { err="init array length must be scalar"; ok=false; break; }
        std::ostringstream dst;
        emitArray1DInit(dst, arr, lenv.scalar, true);
        initCode << dst.str();
        continue;
      }
      // scalar init (i-time): rate comes from the variable name prefix
      UdoVar rhs;
      if (!evalOperand(s->right,false,rhs) || rhs.type.dims!=0) { err="unsupported init operand"; ok=false; break; }
      char rate = key.size()>1 && key[0]=='#' ? normStorageRate(key[1]) : normStorageRate(key[0]);
      if (!rate) rate = rhs.type.rate;
      UdoVar target;
      if (!ensureScalarVar(key, rate, target)) { err="could not allocate init target"; ok=false; break; }
      markWritten(key);
      if (rate == 'a') {
        initCode << "  for (uint32_t n = 0; n < CS_KSMPS; n++) "
                 << target.sample << " = " << rhs.scalar << ";\n";
      } else {
        initCode << "  " << target.scalar << " = " << rhs.scalar << ";\n";
      }
      continue;
    }

    if (!std::strcmp(opname, "int") || !std::strcmp(opname, "frac") || !std::strcmp(opname, "floor") ||
        !std::strcmp(opname, "ceil") || !std::strcmp(opname, "round") || !std::strcmp(opname, "abs") ||
        !std::strcmp(opname, "sqrt") || !std::strcmp(opname, "sin") || !std::strcmp(opname, "cos") ||
        !std::strcmp(opname, "exp") || !std::strcmp(opname, "log")) {
      if (!s->left || !s->left->value || !s->left->value->lexeme || !s->right || s->right->next) {
        err = "malformed unary math op"; ok=false; break;
      }
      UdoVar in; if (!evalOperand(s->right,false,in) || in.type.dims!=0) { err="unsupported unary math operand"; ok=false; break; }
      std::string key=s->left->value->lexeme; char tr=promoteRate(normStorageRate(key.size()>1?key[1]:'k'), key);
      UdoVar target; if(!ensureScalarVar(key,tr,target)){err="could not allocate unary target";ok=false;break;}
      markWritten(key);
      std::string fn = !std::strcmp(opname,"int")?"std::trunc":(!std::strcmp(opname,"frac")?"(1)/*frac*/":std::string("std::")+opname);
      std::string expr;
      if (!std::strcmp(opname,"frac")) expr = "((" + in.scalar + ") - std::trunc(" + in.scalar + "))";
      else if (!std::strcmp(opname,"abs")) expr = "std::fabs((double)(" + in.scalar + "))";
      else expr = fn + "((double)(" + in.scalar + "))";
      emitScalarAssign(target, "(cs_float)"+expr, "(cs_float)"+expr);
      continue;
    }

    if (isGetOp(opname)) {
      if (!s->left || !s->left->value || !s->left->value->lexeme ||
          !s->right || !s->right->next) {
        err = "malformed array/vector read";
        ok = false;
        break;
      }
      UdoVar base, idx;
      if (!evalOperand(s->right, true, base) ||
          !evalOperand(s->right->next, false, idx) ||
          idx.type.dims != 0 || idx.type.rate == 'a') {
        err = "unsupported array/vector read"; ok=false; break;
      }
      std::string targetKey = s->left->value->lexeme;
      char targetRate = normStorageRate(targetKey.size()>1?targetKey[1]:'k');
      UdoVar target;
      if (targetKey[0] != '#' || !ensureScalarVar(targetKey, targetRate, target)) {
        err = "unsupported array read target"; ok = false; break;
      }
      bool atInit = !std::strcmp(opname, "##array_get_init") || targetRate == 'i';
      std::ostringstream dst;
      if (base.type.dims == 0 && base.type.rate == 'a') {
        emitGuardedAccess(dst, base.scalar, idx.scalar, false, "", target.scalar, atInit);
      } else if (base.type.dims == 1 && base.arr.rfind("&p->", 0) == 0) {
        emitArrayScalarAccess(dst, base, idx.scalar, false, "", target.scalar, atInit);
      } else {
        err = "only a-vector or local 1D array reads supported"; ok=false; break;
      }
      if (atInit) initCode << dst.str();
      else addPerf(dst.str(), targetRate);
      continue;
    }

    if (isSetOp(opname)) {
      if (!s->right || !s->right->next || !s->right->next->next) {
        err = "malformed array/vector write";
        ok = false;
        break;
      }
      UdoVar base, val, idx;
      if (!evalOperand(s->right, true, base) ||
          !evalOperand(s->right->next, false, val) ||
          !evalOperand(s->right->next->next, false, idx) ||
          val.type.dims != 0 || val.type.rate == 'a' ||
          idx.type.dims != 0 || idx.type.rate == 'a') {
        err = "unsupported array/vector write"; ok=false; break;
      }
      std::string baseKey = s->right->value ? s->right->value->lexeme : "";
      bool atInit = !std::strcmp(opname, "##array_init");
      std::ostringstream dst;
      if (base.type.dims == 0 && base.type.rate == 'a') {
        std::string baseExpr = base.scalar;
        if (!baseKey.empty() && baseKey[0] != '#') {
          auto pit = privBufs.find(baseKey);
          if (pit != privBufs.end()) {
            baseExpr = pit->second;
          } else {
            std::string priv = "priv_" + fieldName(baseKey);
            addField("cs_float *" + priv + ";");
            addField("AUXCH aux_" + priv + ";");
            initAlloc << "  csound->AuxAlloc(csound, CS_KSMPS * sizeof(cs_float), "
                      << "&p->aux_" << priv << ");\n"
                      << "  p->" << priv << " = (cs_float *) p->aux_" << priv
                      << ".auxp;\n";
            perfPrologue << "  udo_copy_asig(p->" << priv << ", " << base.scalar
                         << ", offset, nsmps, early);\n";
            baseExpr = "p->" + priv;
            privBufs[baseKey] = baseExpr;
            vars[baseKey].scalar = baseExpr;
            vars[baseKey].sample = baseExpr + "[n]";
          }
          markWritten(baseKey);
        }
        emitGuardedAccess(dst, baseExpr, idx.scalar, true, val.scalar, "", atInit);
      } else if (base.type.dims == 1 && base.arr.rfind("&p->", 0) == 0) {
        emitArrayScalarAccess(dst, base, idx.scalar, true, val.scalar, "", atInit);
      } else {
        err = "only a-vector or local 1D array writes supported"; ok=false; break;
      }
      if (atInit) initCode << dst.str();
      else addPerf(dst.str(), 'k');
      continue;
    }
  }

  for (int idx : dirtyInputs) {
    if (ins[idx].type.dims > 0) continue;
    std::string var = "in_" + std::to_string(idx);
    if (ins[idx].type.rate == 'a') {
      perfEpilogue << "  udo_copy_asig(p->in" << idx << ", p->" << var
                   << ", offset, nsmps, early);\n";
    }
  }
  for (const auto &pb : privBufs) {
    auto it = inputIndexByName.find(pb.first);
    if (it == inputIndexByName.end()) continue;
    int idx = it->second;
    if (ins[idx].type.rate != 'a') continue;
    perfEpilogue << "  udo_copy_asig(p->in" << idx << ", " << pb.second
                 << ", offset, nsmps, early);\n";
  }

  UdoVar res;
  if (ok && !evalOperand(xout->right, outType.rate == 'a', res)) {
    if (err.empty()) err = "unsupported xout expression";
    ok = false;
  }
  if (ok) {
    int r = rateMax(res.type.rate, outType.rate);
    if (r < 0 || res.type.dims != outType.dims) {
      err = "xout type does not match UDO output";
      ok = false;
    } else if (rateFromInt(r) != outType.rate) {
      // allow scalar rate promotion in xout by casting/widening; a-rate output requires a expr
      if (!(outType.rate == 'a' && res.type.rate != 'a') && !(outType.rate != 'a' && res.type.rate == 'a')) {
        // i->k ok
      } else {
        err = "xout type does not match UDO output";
        ok = false;
      }
    }
  }
  if (!ok) {
    csound->deleteTree(csound, root);
    return NOTOK;
  }

  bool isArrayOut = outType.dims > 0;
  char outChar = outType.rate;
  outypes = typeString(outType);
  for (auto &in : ins) intypes += typeString(in.type);

  if (isArrayOut) {
    initAlloc << "  if (UNLIKELY(tabinit_like_context(csound, p->out0, "
              << res.arr
              << ", p->h.insdshead) != OK))\n"
              << "    return csound->InitError(csound, "
              << "Str(\"udo_compile: cannot initialize output array\\n\"));\n";
    std::ostringstream dst;
    emitArrayCopy(dst, "p->out0", res.arr, outChar, outType.dims);
    if (outChar == 'i') initCode << dst.str();
    else addPerf(dst.str(), outChar);
  } else {
    if (outChar == 'i')
      initCode << "  *p->out0 = " << res.scalar << ";\n";
    else if (outChar == 'k')
      addPerf("  *p->out0 = " + res.scalar + ";\n", 'k');
    else {
      std::string c;
      c += "  for (uint32_t n = offset; n < nsmps; n++) {\n";
      c += "    p->out0[n] = " + res.sample + ";\n  }\n";
      c += "  if (UNLIKELY(offset)) memset(p->out0, 0, offset*sizeof(cs_float));\n";
      c += "  if (UNLIKELY(early)) memset(p->out0 + nsmps, 0, early*sizeof(cs_float));\n";
      addPerf(c, 'a');
    }
  }

  std::string structName = "UdoData_" + name;
  std::string initName = "udo_init_" + name;
  std::string perfName = "udo_perf_" + name;
  std::string deinitName = "udo_deinit_" + name;
  std::string regName = "udo_reg_" + name;

  std::ostringstream out;
  out << "#include <csdl.h>\n#include <arrays.h>\n#include <cmath>\n"
      << "#include <cstring>\n" << helpersCpp << "\n";
  out << "struct " << structName << " {\n  OPDS h;\n  "
      << (isArrayOut ? "ARRAYDAT" : "cs_float") << " *out0;\n";
  for (size_t i = 0; i < ins.size(); ++i)
    out << "  " << (ins[i].type.dims > 0 ? "ARRAYDAT" : "cs_float")
        << " *in" << i << ";\n";
  for (const auto &f : fields) out << f;
  out << "};\n\n";

  out << "static int " << initName << "(CSOUND *csound, "
      << structName << " *p) {\n" << initAlloc.str() << initCode.str()
      << "  return OK;\n}\n\n";

  out << "static int " << deinitName << "(CSOUND *csound, "
      << structName << " *p) {\n  (void)csound; (void)p;\n"
      << "  return OK;\n}\n\n";

  bool needPerf = outChar != 'i' || !perfStmts.empty();
  out << "static int " << perfName << "(CSOUND *csound, "
      << structName << " *p) {\n";
  if (needPerf) {
    out << "  uint32_t offset = p->h.insdshead->ksmps_offset;\n"
        << "  uint32_t early = p->h.insdshead->ksmps_no_end;\n"
        << "  uint32_t nsmps = CS_KSMPS - early;\n"
        << "  (void)offset; (void)early; (void)nsmps;\n";
    out << "  {\n"; // scope for labels/locals
    out << perfPrologue.str();
    for (const auto &ps : perfStmts) out << ps.code;
    out << perfEpilogue.str();
    out << "  }\n";
  } else {
    out << "  (void)csound; (void)p;\n";
  }
  out << "  return OK;\n}\n\n";

  out << "extern \"C\" int " << regName << "(CSOUND *csound) {\n"
      << "  csound->AppendOpcode(csound, \"" << name << "\", sizeof("
      << structName << "), 0, \"" << outypes << "\", \"" << intypes
      << "\", (SUBR) " << initName << ", ";
  out << (needPerf ? "(SUBR) " + perfName : "NULL");
  out << ", (SUBR) " << deinitName << ");\n  return 0;\n}\n";

  cpp = out.str();
  csound->deleteTree(csound, root);
  return OK;
}
