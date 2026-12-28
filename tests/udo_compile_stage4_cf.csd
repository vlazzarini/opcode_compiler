<CsoundSynthesizer>
<CsOptions>
-n -d
</CsOptions>
<CsInstruments>
ksmps = 64
sr = 44100
nchnls = 1

opcode NatIf(x:k):k
  if x > 0 then
    x = 10
  elseif x < 0 then
    x = -10
  else
    x = 1
  endif
  xout(x)
endop

opcode NatWhile(x:k):k
  kcount = 0
  while kcount < 4 do
    x = x + 2
    kcount = kcount + 1
  od
  xout(x)
endop

opcode NatUntil(x:k):k
  kcount = 0
  until x >= 10 do
    x = x + 3
    kcount = kcount + 1
  od
  xout(x)
endop

opcode NatLogic(x:k, y:k):k
  if x > 0 && y == 2 then
    x = 100
  elseif !(y < 0) then
    x = 50
  else
    x = 0
  endif
  xout(x)
endop

opcode NatGate(a:a, g:k):a
  aOut = a
  if g > 0 then
    aOut = a * 2
  else
    aOut = a * 0.5
  endif
  xout(aOut)
endop

SJit1 = {{
opcode JitIf(x:k):k
  if x > 0 then
    x = 10
  elseif x < 0 then
    x = -10
  else
    x = 1
  endif
  xout(x)
endop
}}

SJit2 = {{
opcode JitWhile(x:k):k
  kcount = 0
  while kcount < 4 do
    x = x + 2
    kcount = kcount + 1
  od
  xout(x)
endop
}}

SJit3 = {{
opcode JitUntil(x:k):k
  kcount = 0
  until x >= 10 do
    x = x + 3
    kcount = kcount + 1
  od
  xout(x)
endop
}}

SJit4 = {{
opcode JitLogic(x:k, y:k):k
  if x > 0 && y == 2 then
    x = 100
  elseif !(y < 0) then
    x = 50
  else
    x = 0
  endif
  xout(x)
endop
}}

SJit5 = {{
opcode JitGate(a:a, g:k):a
  aOut = a
  if g > 0 then
    aOut = a * 2
  else
    aOut = a * 0.5
  endif
  xout(aOut)
endop
}}

SInst = {{
instr 10
  kErr1 = abs(NatIf(3) - JitIf(3)) + abs(NatIf(-2) - JitIf(-2)) + abs(NatIf(0) - JitIf(0))
  kErr2 = abs(NatWhile(1) - JitWhile(1))
  kErr3 = abs(NatUntil(1) - JitUntil(1))
  kErr4 = abs(NatLogic(1,2) - JitLogic(1,2)) + abs(NatLogic(1,3) - JitLogic(1,3))
  aSig = 0.25
  aN = NatGate(aSig, 1)
  aJ = JitGate(aSig, 1)
  aN2 = NatGate(aSig, 0)
  aJ2 = JitGate(aSig, 0)
  kErr5 rms (aN - aJ) + (aN2 - aJ2)
  printks "kErr1=%f kErr2=%f kErr3=%f kErr4=%f kErr5=%f ", 0.01, kErr1, kErr2, kErr3, kErr4, kErr5
  if kErr1 > 0.000001 || kErr2 > 0.000001 || kErr3 > 0.000001 || kErr4 > 0.000001 || kErr5 > 0.000001 then
    printks "FAIL numeric ", 0.01
  endif
endin
}}

iRes1,ih1 udo_compile SJit1
iRes2,ih2 udo_compile SJit2
iRes3,ih3 udo_compile SJit3
iRes4,ih4 udo_compile SJit4
iRes5,ih5 udo_compile SJit5
if iRes1 == 0 && iRes2 == 0 && iRes3 == 0 && iRes4 == 0 && iRes5 == 0 then
  iRes6 = compilestr(SInst)
  if iRes6 != 0 then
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
