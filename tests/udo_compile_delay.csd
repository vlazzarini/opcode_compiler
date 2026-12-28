<CsoundSynthesizer>
<CsOptions>
-n -d
</CsOptions>
<CsInstruments>
sr=44100
ksmps=64
0dbfs=1
nchnls=1

opcode NatDelay(aIn:a, kFb:k, iTime:i):a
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

SCode = {{
opcode JitDelay(aIn:a, kFb:k, iTime:i):a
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
instr 10
  a1 oscili 0.2, 440
  aN NatDelay a1, 0.5, 0.1
  aJ JitDelay a1, 0.5, 0.1
  kErr rms (aN - aJ)
  printks "kErr=%f ", 0.1, kErr
  if kErr > 0.000001 then
    printks "FAIL numeric ", 0.1
  endif
endin
}}

ires,ih udo_compile SCode
if ires == 0 then
  ires2 = compilestr(SInst)
else
  prints "FAIL udo_compile\n"
endif
</CsInstruments>
<CsScore>
i10 0 1
</CsScore>
</CsoundSynthesizer>
