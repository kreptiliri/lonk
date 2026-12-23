/* Native arm64 host exercise. The test runner appends the production probe
   through the resume label and replaces its patch slots with a plain RET. */
.text
.globl _main
_main:
    stp x29, x30, [sp, #-32]!
    mrs x9, fpcr
    mrs x10, fpsr
    stp x9, x10, [sp, #16]
    mov x29, sp
    mov x0, #31
    mov x8, #47
    movi v31.16b, #77
    mov x9, #0x400000
    msr fpcr, x9
    mov x9, #1
    msr fpsr, x9
    cmp x0, x8
    bl lonk_probe
    b.ge fail
    cmp x0, #31
    b.ne fail
    cmp x8, #47
    b.ne fail
    umov x9, v31.d[1]
    mov x10, #0x4d4d
    movk x10, #0x4d4d, lsl #16
    movk x10, #0x4d4d, lsl #32
    movk x10, #0x4d4d, lsl #48
    cmp x9, x10
    b.ne fail
    mrs x9, fpcr
    cmp x9, #0x400, lsl #12
    b.ne fail
    mrs x9, fpsr
    cmp x9, #1
    b.ne fail
    cmp sp, x29
    b.ne fail
    mov w0, #0
    b done
fail:
    mov w0, #1
done:
    mov sp, x29
    ldp x9, x10, [sp, #16]
    msr fpcr, x9
    msr fpsr, x10
    ldp x29, x30, [sp], #32
    ret
lonk_probe_tick:
    mov x0, #0
    mov x8, #0
    movi v31.16b, #0
    msr fpcr, xzr
    msr fpsr, xzr
    cmp x0, x0
    ret
