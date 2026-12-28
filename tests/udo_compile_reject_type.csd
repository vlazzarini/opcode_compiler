<CsoundSynthesizer>
<CsOptions>
-n -d
</CsOptions>
<CsInstruments>
ksmps = 64
SBad = {{
opcode Bad(x:S):k
  xout(1)
endop
}}
ires,ihandle udo_compile SBad
</CsInstruments>
<CsScore>
</CsScore>
</CsoundSynthesizer>
