<CsoundSynthesizer>
<CsOptions>
-n -d
</CsOptions>
<CsInstruments>
ksmps = 64
sr = 44100
SCode = {{
opcode Bad(x:k):k
  goto skip
skip:
  xout(x)
endop
}}
ires,ihandle udo_compile SCode
</CsInstruments>
<CsScore>
</CsScore>
</CsoundSynthesizer>
