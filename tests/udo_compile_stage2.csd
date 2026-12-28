<CsoundSynthesizer>
<CsOptions>
-n -d
</CsOptions>
<CsInstruments>
ksmps = 64
sr = 44100
nchnls = 1

opcode NatGain(sig:a, gain:k):a
  xout(sig * gain)
endop

opcode NatAdd(x:k, y:k):k
  xout(x + y)
endop

opcode NatScale(x:i, y:i):i
  xout(x * y + 1)
endop

SJitGain = {{
opcode JitGain(sig:a, gain:k):a
  xout(sig * gain)
endop
}}

SJitAdd = {{
opcode JitAdd(x:k, y:k):k
  xout(x + y)
endop
}}

SJitScale = {{
opcode JitScale(x:i, y:i):i
  xout(x * y + 1)
endop
}}

SInst = {{
instr 10
  iJit = JitScale(3, 4)
  iNat = NatScale(3, 4)
  if iJit != iNat then
    prints "FAIL i-scale "
  endif

  kJit = JitAdd(0.1, 0.2)
  kNat = NatAdd(0.1, 0.2)
  kErrK = abs(kJit - kNat)

  aSrc = 0.5
  aJit = JitGain(aSrc, 0.25)
  aNat = NatGain(aSrc, 0.25)
  aErr = aJit - aNat
  kErrA rms aErr

  printks "kJit=%f kJit_nat=%f kErrK=%f kErrA=%f ", 0.01, kJit, kNat, kErrK, kErrA
  if kErrK > 0.000001 || kErrA > 0.000001 then
    printks "FAIL numeric ", 0.01
  endif
endin
}}

iRes1,ih1 udo_compile SJitGain
iRes2,ih2 udo_compile SJitAdd
iRes3,ih3 udo_compile SJitScale
if iRes1 == 0 && iRes2 == 0 && iRes3 == 0 then
  iRes4 = compilestr(SInst)
  if iRes4 != 0 then
    prints "FAIL compilestr\n"
  endif
else
  prints "FAIL udo_compile\n"
endif
</CsInstruments>
<CsScore>
i10 0 0.05
</CsScore>
</CsoundSynthesizer>
