<CsoundSynthesizer>
<CsOptions>
-n -d
</CsOptions>
<CsInstruments>
sr = 44100
ksmps = 64
0dbfs = 1
nchnls = 1

; Csound UDO compiled to a native opcode at i-time with udo_compile.
; Because it is registered at i-time, instruments calling it must be
; compiled afterwards with compilestr.
SCode = {{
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
}}

SInst = {{
instr 1
  a1 oscili 0.2, 440
  a2 MyDelay a1, 0.5, 0.1
  out a2
endin
}}

ires,ihandle udo_compile SCode
if ires == 0 then
  ires = compilestr(SInst)
else
  prints "FAIL udo_compile\n"
endif
</CsInstruments>
<CsScore>
i1 0 1
</CsScore>
</CsoundSynthesizer>
