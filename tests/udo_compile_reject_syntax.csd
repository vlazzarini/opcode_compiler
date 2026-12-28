<CsoundSynthesizer>
<CsOptions>
-n -d
</CsOptions>
<CsInstruments>
ksmps = 64

SBad = {{
opcode Bad(x:k):k
  xout(@)
endop
}}

ires,ihandle udo_compile SBad
</CsInstruments>
<CsScore>
</CsScore>
</CsoundSynthesizer>
