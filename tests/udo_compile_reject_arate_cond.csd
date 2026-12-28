<CsoundSynthesizer>
<CsOptions>
-n -d
</CsOptions>
<CsInstruments>
ksmps = 64
sr = 44100
SCode = {{
opcode Bad(a:a):a
  if a > 0 then
    a = 0
  endif
  xout(a)
endop
}}
ires,ihandle udo_compile SCode
</CsInstruments>
<CsScore>
</CsScore>
</CsoundSynthesizer>
