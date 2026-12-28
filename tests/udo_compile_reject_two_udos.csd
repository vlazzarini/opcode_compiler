<CsoundSynthesizer>
<CsOptions>
-n -d
</CsOptions>
<CsInstruments>
ksmps = 64

STwo = {{
opcode Foo(x:k):k
  xout(x)
endop
opcode Bar(x:k):k
  xout(x)
endop
}}

ires,ihandle udo_compile STwo
</CsInstruments>
<CsScore>
</CsScore>
</CsoundSynthesizer>
