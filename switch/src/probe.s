/* Single-word direct-branch probe. Own the entire frame before storing LR.
   No register context escapes to C++. Restore flags and FP state as well. */
.section .text.lonk_probe,"ax",%progbits
.balign 8
.global lonk_probe
.hidden lonk_probe
.type lonk_probe,%function
lonk_probe:
    sub sp, sp, #0x320
    stp x0, x1, [sp, #0x00]
    stp x2, x3, [sp, #0x10]
    stp x4, x5, [sp, #0x20]
    stp x6, x7, [sp, #0x30]
    stp x8, x9, [sp, #0x40]
    stp x10, x11, [sp, #0x50]
    stp x12, x13, [sp, #0x60]
    stp x14, x15, [sp, #0x70]
    stp x16, x17, [sp, #0x80]
    stp x18, x19, [sp, #0x90]
    stp x20, x21, [sp, #0xa0]
    stp x22, x23, [sp, #0xb0]
    stp x24, x25, [sp, #0xc0]
    stp x26, x27, [sp, #0xd0]
    stp x28, x29, [sp, #0xe0]
    mrs x0, nzcv
    mrs x1, fpcr
    mrs x2, fpsr
    stp x30, x0, [sp, #0xf0]
    stp x1, x2, [sp, #0x100]
    stp q0, q1, [sp, #0x120]
    stp q2, q3, [sp, #0x140]
    stp q4, q5, [sp, #0x160]
    stp q6, q7, [sp, #0x180]
    stp q8, q9, [sp, #0x1a0]
    stp q10, q11, [sp, #0x1c0]
    stp q12, q13, [sp, #0x1e0]
    stp q14, q15, [sp, #0x200]
    stp q16, q17, [sp, #0x220]
    stp q18, q19, [sp, #0x240]
    stp q20, q21, [sp, #0x260]
    stp q22, q23, [sp, #0x280]
    stp q24, q25, [sp, #0x2a0]
    stp q26, q27, [sp, #0x2c0]
    stp q28, q29, [sp, #0x2e0]
    stp q30, q31, [sp, #0x300]
    bl lonk_probe_tick
    ldp q30, q31, [sp, #0x300]
    ldp q28, q29, [sp, #0x2e0]
    ldp q26, q27, [sp, #0x2c0]
    ldp q24, q25, [sp, #0x2a0]
    ldp q22, q23, [sp, #0x280]
    ldp q20, q21, [sp, #0x260]
    ldp q18, q19, [sp, #0x240]
    ldp q16, q17, [sp, #0x220]
    ldp q14, q15, [sp, #0x200]
    ldp q12, q13, [sp, #0x1e0]
    ldp q10, q11, [sp, #0x1c0]
    ldp q8, q9, [sp, #0x1a0]
    ldp q6, q7, [sp, #0x180]
    ldp q4, q5, [sp, #0x160]
    ldp q2, q3, [sp, #0x140]
    ldp q0, q1, [sp, #0x120]
    ldp x1, x2, [sp, #0x100]
    ldp x30, x0, [sp, #0xf0]
    msr nzcv, x0
    msr fpcr, x1
    msr fpsr, x2
    ldp x28, x29, [sp, #0xe0]
    ldp x26, x27, [sp, #0xd0]
    ldp x24, x25, [sp, #0xc0]
    ldp x22, x23, [sp, #0xb0]
    ldp x20, x21, [sp, #0xa0]
    ldp x18, x19, [sp, #0x90]
    ldp x16, x17, [sp, #0x80]
    ldp x14, x15, [sp, #0x70]
    ldp x12, x13, [sp, #0x60]
    ldp x10, x11, [sp, #0x50]
    ldp x8, x9, [sp, #0x40]
    ldp x6, x7, [sp, #0x30]
    ldp x4, x5, [sp, #0x20]
    ldp x2, x3, [sp, #0x10]
    ldp x0, x1, [sp, #0x00]
    add sp, sp, #0x320
    .balign 8
.global lonk_resume
.hidden lonk_resume
lonk_resume:
    /* Filled and flushed before publishing the entry branch. */
    brk #0
    brk #0
    .quad 0
.size lonk_probe, .-lonk_probe
