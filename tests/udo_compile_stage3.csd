<CsoundSynthesizer>
<CsOptions>
-n -d
</CsOptions>
<CsInstruments>
ksmps = 64
sr = 44100
nchnls = 1

opcode NatIScale(x:i[]):i[]
  xout(x * 2 + 1)
endop

opcode NatKScale(x:k[], g:k):k[]
  y:k[] = x * g
  xout(y)
endop

opcode NatKAdd(x:k[], y:k[]):k[]
  xout(x + y)
endop

opcode NatAScale(x:a[], g:k):a[]
  xout(x * g)
endop

opcode NatMat(x:k[][]):k[][]
  xout(x + 1)
endop

opcode NatVec(a:a, j:k):k
  xout(a[j])
endop

opcode NatVecSet(a:a, j:k, v:k):a
  a[j] = v
  a[0] = v * 2
  xout(a)
endop

opcode NatAArr(x:a[][]):a[][]
  xout(x * 0.5)
endop

SJit1 = {{
opcode JitIScale(x:i[]):i[]
  xout(x * 2 + 1)
endop
}}

SJit2 = {{
opcode JitKScale(x:k[], g:k):k[]
  y:k[] = x * g
  xout(y)
endop
}}

SJit3 = {{
opcode JitKAdd(x:k[], y:k[]):k[]
  xout(x + y)
endop
}}

SJit4 = {{
opcode JitAScale(x:a[], g:k):a[]
  xout(x * g)
endop
}}

SJit5 = {{
opcode JitMat(x:k[][]):k[][]
  xout(x + 1)
endop
}}

SJit6 = {{
opcode JitVec(a:a, j:k):k
  xout(a[j])
endop
}}

SJit7 = {{
opcode JitVecSet(a:a, j:k, v:k):a
  a[j] = v
  a[0] = v * 2
  xout(a)
endop
}}

SJit8 = {{
opcode JitAArr(x:a[][]):a[][]
  xout(x * 0.5)
endop
}}

SInst = {{
instr 10
  iNat[] fillarray 1, 2, 3
  iJit[] fillarray 1, 2, 3
  iR1[] = NatIScale(iNat)
  iR2[] = JitIScale(iJit)
  if iR1[0] != iR2[0] || iR1[1] != iR2[1] || iR1[2] != iR2[2] then
    prints "FAIL i[] "
  endif

  kNat[] fillarray 0.5, 1.0, 1.5
  kJit[] fillarray 0.5, 1.0, 1.5
  kOutNat[] = NatKScale(kNat, 2)
  kOutJit[] = JitKScale(kJit, 2)
  kErr1 = abs(kOutNat[0] - kOutJit[0]) + abs(kOutNat[1] - kOutJit[1]) + abs(kOutNat[2] - kOutJit[2])

  kAddNat[] = NatKAdd(kOutNat, kNat)
  kAddJit[] = JitKAdd(kOutJit, kJit)
  kErr2 = abs(kAddNat[0] - kAddJit[0]) + abs(kAddNat[1] - kAddJit[1]) + abs(kAddNat[2] - kAddJit[2])

  kMatNat[][] init 2, 2
  kMatJit[][] init 2, 2
  kMatNat[0][0] = 1
  kMatNat[0][1] = 2
  kMatNat[1][0] = 3
  kMatNat[1][1] = 4
  kMatJit[0][0] = 1
  kMatJit[0][1] = 2
  kMatJit[1][0] = 3
  kMatJit[1][1] = 4
  kMOutNat[][] = NatMat(kMatNat)
  kMOutJit[][] = JitMat(kMatJit)
  kErr3 = abs(kMOutNat[0][0] - kMOutJit[0][0]) + abs(kMOutNat[1][1] - kMOutJit[1][1])

  aBase = 0.25
  aNat[] init 2
  aJit[] init 2
  aNat[0] = aBase
  aNat[1] = aBase * 2
  aJit[0] = aBase
  aJit[1] = aBase * 2
  aOutNat[] = NatAScale(aNat, 0.5)
  aOutJit[] = JitAScale(aJit, 0.5)
  kErr4 rms (aOutNat[0] - aOutJit[0]) + (aOutNat[1] - aOutJit[1])

  kIdx = 3
  kVecNat = NatVec(aBase, kIdx + 1)
  kVecJit = JitVec(aBase, kIdx + 1)
  kErr5 = abs(kVecNat - kVecJit)

  aSetNat = NatVecSet(aBase, 5, 0.75)
  aSetJit = JitVecSet(aBase, 5, 0.75)
  kErr6 rms aSetNat - aSetJit

  aMatNat[][] init 2, 2
  aMatJit[][] init 2, 2
  aMatNat[0][0] = aBase
  aMatNat[1][1] = aBase
  aMatJit[0][0] = aBase
  aMatJit[1][1] = aBase
  aMOutNat[][] = NatAArr(aMatNat)
  aMOutJit[][] = JitAArr(aMatJit)
  kErr7 rms (aMOutNat[0][0] - aMOutJit[0][0]) + (aMOutNat[1][1] - aMOutJit[1][1])

  printks "kErr1=%f kErr2=%f kErr3=%f kErr4=%f kErr5=%f kErr6=%f kErr7=%f ", 0.01, kErr1, kErr2, kErr3, kErr4, kErr5, kErr6, kErr7
  if kErr1 > 0.000001 || kErr2 > 0.000001 || kErr3 > 0.000001 || kErr4 > 0.000001 || kErr5 > 0.000001 || kErr6 > 0.000001 || kErr7 > 0.000001 then
    printks "FAIL numeric ", 0.01
  endif
endin
}}

iRes1,ih1 udo_compile SJit1
iRes2,ih2 udo_compile SJit2
iRes3,ih3 udo_compile SJit3
iRes4,ih4 udo_compile SJit4
iRes5,ih5 udo_compile SJit5
iRes6,ih6 udo_compile SJit6
iRes7,ih7 udo_compile SJit7
iRes9,ih9 udo_compile SJit8
if iRes1 == 0 && iRes2 == 0 && iRes3 == 0 && iRes4 == 0 && iRes5 == 0 && iRes6 == 0 && iRes7 == 0 && iRes9 == 0 then
  iRes8 = compilestr(SInst)
  if iRes8 != 0 then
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
