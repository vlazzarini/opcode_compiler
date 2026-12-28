Csound JIT Module Compilers
============

This experimental opcode library provides JIT compilers for C/C++ code and Csound-code UDOs.

Operation principles
------------------

The principle of operation of these opcodes is as follows:

(UDO ->) C/C++ -> LLVM bitcode -> execution

Starting either with a Csound UDO or directly with
C or C++ source code, the compiler produces an LLVM
bitcode that is stored in an execution object, the just-in-time (JIT)
compiler, which can be run immediately or at a later
time. Implementing this, separate opcodes are provided for compilaton
and function calls.

C/C++ compilation
---------------

The module compilers for C and C++ are

```
ires,ihandle c_module_compile Scode[, Sentry, Scflags, Sdylibs]
ires,ihandle cxx_module_compile Scode[, Sentry, Scflags, Sdylibs]
```

where `Scode` is a C or C++-language module containing the opcodes to be added to the system,
provided as a string, and `Sentry` is the name of the entry point
function declared in C as

```
int entry(CSOUND *csound);
```

If C++ is used then we have

```
extern "C" int entry(CSOUND *csound);
```

This function is executed at i-time immediately following any successful compilation.
The remaining optional parameters can be used to pass any C++ flags to
the compiler, and load any required dynamic libs.

The opcodes return the result of the function execution (if this is
executed) or zero on success, or a non-zero error as the first output.
The second output is a handle to the JIT compiler that can be passed
to other opcodes to execute code.

It is possible to have more than one JIT compiler at the same time.
Each instance of these opcodes creates a separate JIT object, that can
be used as a separate module during performance.

Example
------

The following is a simple C example (from `examples/opcode_compile_example.csd`) creating a simple gain opcode and
adding it to Csound. Note that since the opcode compiler adds the opcode to the system from the Csound
code itself, it is only available to instruments in subsequent compilations.

The orchestra code is composed of two opcode calls:

- to `c_module_compile` adding the new opcode
- to `compilestr` compiling the Csound code that uses this opcode.

New C opcodes are added to the system using the Csound API function

```
int csound::AppendOpcode(CSOUND *, const char *opname,
                                int dsblksiz, int flags,
                                const char *outypes, const char *intypes,
                                int (*init)(CSOUND *, void *),
                                int (*perf)(CSOUND *, void *),
                                int (*deinit)(CSOUND *, void *));
```

The C code is given as a string to `c_module_compile` using the `{{ }}` multiline
string. Note that this requires any backslashes (`\`) found in the
code to be escaped with another backslash (`\\`).

{% raw %}
```
SCode = {{
 #include <csdl.h>
 struct dataspace {
    OPDS h;
    MYFLT *out, *in, *gain;
 } DATASPACE;

 static int init(CSOUND *csound, DATASPACE *p) {
       return OK;
 }

 static int perf(CSOUND *csound, DATASPACE *p) {
    MYFLT *out = p->out, *in = p->in, g = *p->gain;
    uint32_t offset = p->h.insdshead->ksmps_offset;
    uint32_t early  = p->h.insdshead->ksmps_no_end;
    uint32_t n, nsmps = CS_KSMPS;

    if (UNLIKELY(offset)) memset(out,0, offset*sizeof(MYFLT));
    if (UNLIKELY(early)) {
      nsmps -= early;
      memset(&out[nsmps],0, early*sizeof(MYFLT));
    }

    for(n=offset; n < nsmps; n++) out[n] = in[n]*g;
    return OK;
 }

 int module_init(CSOUND *csound) {
    csound->AppendOpcode(csound, "amp",sizeof(DATASPACE),0,"a","ak",
                         (SUBR) init, (SUBR) perf, NULL);
    return 0;
 }
 }}

ires,ihandle c_module_compile SCode, "module_init"
```
{% endraw %}

This compiles the new opcode (`amp`) using the JIT compiler and executes the `module_init` function to add
the opcode to the Csound instance. Now we can use it in our Csound instruments.

{% raw %}
```
SCscode = {{
    instr 1
     a1 oscili 0dbfs,A4
     a2 amp a1, 0.5
     out a2
    endin
    }}

ires = compilestr(SCscode)
```
{% endraw %}

A more elaborate C++ example is also found in the examples
directory. In this particular use case, the handle provided by the
compiler opcode is not employed elsewhere.

Module function calls
------------------

Calling the module entry point after compilation is optional. If no
entry point, or an empty string, is given, no code is executed. In this
case, we can use the module compiler to provide general-purpose code
to be called at i- or perf-time.

A C function with the signature 

```
 int func(CSOUND *csound, OPDS h, MYFLT*out[], MYFLT *in[])
```

or a C++ function with the signature

```
extern "C" int func(CSOUND *csound, const OPDS &h, MYFLT *out[], MYFLT *in[])
```

may be invoked at a later time using 

```
ir1[,ir2, ...]  c_module_fcall ihandle, Sfunc[,...]  // C
ir1[,ir2, ...]  cxx_module_fcall ihandle, Sfunc[,...]  // C++
```

and/or

```
xr1[,xr2, ...]  c_module_fcallk ihandle, Sfunc[,...]  // C
xr1[,xr2, ...]  cxx_module_fcallk ihandle, Sfunc[,...]  // C++
```

These functions take a handle to a JIT compiler containing the code to be executed.
The former C or C++ code runs at i-time only and the latter is called at perf-time,
on every k-cycle, and the function name is passed as the string parameter `Sfunc`.
The opcodes can use up to 32 outputs and 256 inputs whose types may be
determined by the C or C++ code. These are available to the
function as the `MYFLT *` arrays `out` and `in`.  The
`jit_example.csd` demonstrates a C-language example in which one JIT
compiler object is used to provide two separate functions that are
invoked later at init and perf time. The `jit_example_c++.csd` example
demonstrate two C++ compilers providing two separate JIT objects
each one with a function that is called  at init and perf time.
The `oscil_example.csd` shows a simple sinusoidal oscillator
written in C++ and implemented with these opcodes.

C++ opcode objects
----------

In addition to function calls, it is possible to construct and run C++
objects at i, k, or a rates (or a combination of these). For these,
the code needs to provide a class implementing the opcode processing,
and an entry function to instantiate objects of this class.

The class should be derived from the `JITPlugin` base class provided
by the `jitplugin.h` header file. The class should implement a
constructor calling the base class constructor and passing the OPDS
object to it. It can then implement one or
both of the processing methods called at init and perf time.

```
 struct OpcodeObj : JITPlugin {
   OpcodeObj(OPDS h) : JITPlugin(h) {};  // constructor
   int init()  { return OK; }  // called at init-time
   int perf() { return OK; }   // called at perf time
 };
 ```

The entry point function is then used to instantiate and return the
class object in the following form

```
auto entry(OPDS h) {
 return new OpcodeObj(h);
}
```

Once the object is defined in the C++ code it can be run
by passing the entry point name and the JIT handle to the appropriate
`cxx_opcode_` opcode.

```
ires[,..] cxx_opcode_i ihandle,Sentry[,...]  // i-time only
ksig[,..] cxx_opcode_k ihandle,Sentry[,...] // perf-time only ksig
xsig[,..] cxx_opcode_a ihandle,Sentry[,...] // perf-time only xsig
k/ivar[,..] cxx_opcode_ik ihandle,Sentry[,...] // i-time and perf-time i/kvars
xvar[,..] cxx_opcode_ia ihandle,Sentry[,...] // i-time and perf-time xvars
```

Supports for argument access etc are provided in a similar form to
that in CPOF. However, since the code is running fully within a C++
environment, classes can use the full range of supports from the
C++ standard libraries and other APIs. Objects are automatically
deleted at instrument deinit time, but any dynamically allocated
resources should be disposed of in a class destructor. A simple
example is given in the `opcode_class_c++.csd` code, and a
version of the C++ opcode example using an opcode object is
given in `delay_example.csd`.

UDO compilation
---------------

Alternatively, we can write Csound code directly in a UDO, which is then parsed
and transpiled into a C++ opcode.

```
ires,ihandle udo_compile Scode[, Scflags]
```

`Scode` should contain a single Csound opcode definition. It is parsed with
`csoundParseOrc`, translated to a C++ opcode implementing the same signature
using Csound 7's `cs_float` type, compiled through the Clang/LLVM JIT pipeline,
and registered in the running Csound instance via `AppendOpcode`; `ires` is zero
on success and a non-zero init error otherwise. Because the opcode is registered
at i-time, instruments calling it must be compiled afterwards (for example with
`compilestr`).

What is supported:

- A single `i`, `k`, or `a` output and `i`/`k`/`a` inputs, including
  multi-dimensional arrays (`i[]`, `k[]`, `a[]`, `i[][]`, `k[][]`, `a[][]`,
  up to 8 dimensions) and a single `xout`.
- Scalar arithmetic (`+`, `-`, `*`, `/`, `%`, `^`) and i-time scalar `init`,
  plus the unary builtins `int`, `frac`, `floor`, `ceil`, `round`, `abs`,
  `sqrt`, `sin`, `cos`, `exp`, `log`. The global constants `sr`, `kr`, and
  `ksmps` can be used in expressions (resolved through the local performance
  context).
- `i`/`k` control flow: `if`/`elseif`/`else`/`endif`, `while-do/od`, and
  `until-do/od`, with comparison and logical operators (`>`, `<`, `>=`, `<=`,
  `==`, `!=`, `&&`, `||`, `!`). Lowered synthetic labels/gotos are emitted as
  C control flow.
- Elementwise array arithmetic with scalar broadcast and array copies.
  Private array temporaries are backed by `AuxAlloc` and caller-provided
  output arrays are sized with `tabinit_like_context`.
- Vector access on scalar `a` variables (`var:a -> var[]`) for reading and
  writing with `i`/`k` index expressions, using direct C-array access with a
  hard range check (`PerfError`/`InitError`) and a sample-accurate bounds
  warning. Writes to input `a` variables use a private copy so callers are not
  mutated.
- Locally declared 1D `k[]` arrays: `kArr[] init <len>` (i-time allocation,
  zero-filled), `lenarray(kArr)`, and scalar `kArr[idx]` reads/writes with
  bounds checking. This enables sample-by-sample delay lines written in Csound
  without `delayr`/`delayw`, for example:

{% raw %}
```
opcode MyDelay(aIn:a, kFb:k, iTime:i):a
  kDel[] init int(sr*iTime)
  ilen = lenarray(kDel)
  kp init 0
  aOut init 0
  kn = 0
  while kn < ksmps do
    aOut[kn] = kDel[kp]
    kDel[kp] = aIn[kn] + aOut[kn]*kFb
    kp = kp + 1
    if kp >= ilen then
      kp = 0
    endif
    kn = kn + 1
  od
  xout(aOut)
endop
```
{% endraw %}

What remains unsupported:

- Sample-by-sample `a`-rate control flow, `?:`, `for-in`, and user labels/gotos
  are rejected.
- Indexing of array-typed variables passed as UDO inputs (local 1D `k[]` arrays
  only), and arbitrary Csound opcodes inside the UDO body, are rejected.
- Future work: fusing selected numeric Csound opcode source into a single
  sample-by-sample inner loop without function calls, generalising to typed
  opcodes with source/shape/init-perf-deinit contracts, and a serialised
  compiled-UDO artifact format for save/load/register.

See `tests/udo_compile_accept.csd`, `tests/udo_compile_stage2.csd`,
`tests/udo_compile_stage3.csd`, `tests/udo_compile_stage3_bounds.csd`,
`tests/udo_compile_stage4_cf.csd`, `tests/udo_compile_delay.csd`,
`examples/udo_compile_delay_example.csd`, and `tests/udo_compile_reject_*.csd`.
Smoke test results (25/25 PASS with `-DCSOUND_JIT_WERROR=ON`): native-vs-JIT parity error is `0.000000` for both
the control-flow and delayline UDO cases.

Benchmarks
----------

120-second note (`i1 0 120`), sr = 44100, ksmps = 64, `0dbfs = 1`,
`a1 oscili 0.2, 440`, delay = 0.1 s, feedback = 0.5, headless (`-n -d`),
median CPU time over 5 runs (seconds). All three produce `overall amps: 0.40000`:

| Implementation | CPU time (s) |
| --- | --- |
| Original array-delay Csound UDO | 1.482 |
| C++ JIT module (`cxx_module_compile`, `examples/opcode_compile_example_c++.csd`) | 0.577 |
| JIT-Compiled Csound UDO (`udo_compile`) | 0.347 |

The compiled UDO runs roughly 4.3x faster than the native Csound UDO and 1.7x
faster than the hand-written C++ JIT module example.

Building the opcodes
---------

Supported platforms and toolchains:

| Platform | CMake | LLVM/Clang | Csound |
| --- | --- | --- | --- |
| macOS (Apple Silicon / Intel) | >= 3.20 | 15 <= version < 19 | 7.x |
| Linux | >= 3.20 | 15 <= version < 19 | 7.x |

LLVM and Clang CMake packages (`LLVMConfig.cmake`, `ClangConfig.cmake`) and
Csound headers are required. On Linux, Csound is discovered through
pkg-config (`csound64` or `csound`) or standard include/library paths; on
macOS, the `CsoundLib64` or `CsoundLib` framework is used. Pass
`-DLLVM_DIR=...`, `-DClang_DIR=...`, `-DCSOUND_ROOT=...` or
`-DCSOUND_INCLUDE_DIR_HINT=...` if packages are installed in non-standard
locations.

The Clang resource directory, SDK sysroot, and Csound/JIT include paths are
detected at configure time and baked into the plugin; no hardcoded Xcode or
Linux paths are needed at runtime.

```
cmake -S . -B build
cmake --build build --parallel
```

Useful CMake options:

- `-DCSOUND_JIT_WERROR=ON`: treat plugin compiler warnings as errors (off by default).
- `-DCSOUND_JIT_VERBOSE=ON`: print the JIT driver arguments at runtime.
- `-DPLUGIN_INSTALL_DIR=...`: override the Csound user plugin directory.
- `-DAPIVERSION=7.0`: override the API version in the default install path.

To install in the default user plugin location:

```
cmake --install build
```

Smoke check (configures, builds, and runs every `.csd` in `examples/`
headless against the built plugin):

```
CSOUND_BIN=/path/to/csound ./tests/smoke.sh
```

On macOS, LLVM 15 packages built with zstd may require `zstd_DIR` to point at
the Homebrew Cellar CMake config directory if Homebrew did not link it into
`/opt/homebrew/lib/cmake/zstd`; the build script checks the Cellar
automatically.

Victor Lazzarini  
October 2021  
Updated for Csound 7, March 2025    
UDO compiler added, December 2026
