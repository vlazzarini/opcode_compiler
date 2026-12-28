<CsoundSynthesizer>
<CsOptions>
-n -d
</CsOptions>
<CsInstruments>
ksmps = 64
sr = 44100
SCode = {{
opcode Bad(x:k):k
  y:k = x > 0 ? 10 : 1
  xout(y)
endop
}}
ires,ihandle udo_compile SCode
</CsInstruments>
<CsScore>
</CsScore>
</CsoundSynthesizer>
