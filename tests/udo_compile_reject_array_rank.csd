<CsoundSynthesizer>
<CsOptions>
-n -d
</CsOptions>
<CsInstruments>
ksmps = 64
sr = 44100

SCode = {{
opcode BadRank(x:k[]):k[][]
  xout(x)
endop
}}

ires,ihandle udo_compile SCode
if ires != 0 then
  prints "FAIL udo_compile\n"
endif
</CsInstruments>
<CsScore>
</CsScore>
</CsoundSynthesizer>
