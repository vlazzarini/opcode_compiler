<CsoundSynthesizer>
<CsOptions>
-n -d
</CsOptions>
<CsInstruments>
ksmps = 64
sr = 44100
SCode = {{
opcode Bad(x:k[]):k
  ksum = 0
  for kval in x do
    ksum = ksum + kval
  od
  xout(ksum)
endop
}}
ires,ihandle udo_compile SCode
</CsInstruments>
<CsScore>
</CsScore>
</CsoundSynthesizer>
