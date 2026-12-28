<CsoundSynthesizer>
<CsOptions>
-n -d
</CsOptions>
<CsInstruments>
ksmps = 64
sr = 44100

SCode = {{
opcode BadVec(a:a, j:k):k
  xout(a[j])
endop
}}

SInst = {{
instr 10
  aSig = 0.5
  kOut = BadVec(aSig, 100)
  printks "kOut=%f ", 0.01, kOut
endin
}}

ires,ihandle udo_compile SCode
if ires == 0 then
  ires2 = compilestr(SInst)
endif
</CsInstruments>
<CsScore>
i10 0 0.02
</CsScore>
</CsoundSynthesizer>
