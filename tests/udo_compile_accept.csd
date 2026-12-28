<CsoundSynthesizer>
<CsOptions>
-n -d
</CsOptions>
<CsInstruments>
ksmps = 64

SUdo = {{
opcode MyGain(sig:a, gain:k):a
  xout(sig * gain)
endop
}}

ires,ihandle udo_compile SUdo
if ires != 0 then
  prints "FAIL: udo_compile returned %d\n", ires
endif
ires2,ihandle2 udo_compile SUdo, ""
if ires2 != 0 then
  prints "FAIL: udo_compile with cflags returned %d\n", ires2
endif

instr 1
  prints "stage 1 accept ok\n"
endin
</CsInstruments>
<CsScore>
i1 0 0.1
</CsScore>
</CsoundSynthesizer>
