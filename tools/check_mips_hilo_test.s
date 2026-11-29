    .text
    .globl __start
__start:
    lui $4, %hi(big)
    lw $3, %lo(big+0x1000)($4)
    lw $2, %lo(big+0x6000)($4)
    jr $31
    nop
    .bss
    .space 0x5530
    .globl big
big:
    .space 0x7000
