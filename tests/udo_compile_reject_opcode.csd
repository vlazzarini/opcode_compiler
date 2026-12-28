<CsoundSynthesizer>
<CsOptions>
-n -d
</CsOptions>
<CsInstruments>
ksmps = 64
SBad = {{
opcode Bad(x:k):k
  xout(oscili(x, 440))
endop
}}
ires,ihandle udo_compile SBad
</CsInstruments>
<CsScore>
</CsScore>
</CsoundSynthesizer>
