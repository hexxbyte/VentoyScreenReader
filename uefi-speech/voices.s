/* SVOX Pico US English voice data, built into the program. */
    .section .rdata,"dr"
    .globl voice_ta, voice_ta_end, voice_sg, voice_sg_end
    .p2align 4
voice_ta:
    .incbin "../pico-src/pico/lang/en-US_ta.bin"
voice_ta_end:
    .p2align 4
voice_sg:
    .incbin "../pico-src/pico/lang/en-US_lh0_sg.bin"
voice_sg_end:
