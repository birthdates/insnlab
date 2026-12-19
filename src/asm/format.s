// insnlab - ARM64 Bit & Formatting Helpers (Mach-O ARM64 Assembly)
// License: GPL-3.0

.text
.p2align 2

// uint32_t arm64_popcount32(uint32_t x)
// Fast NEON CNT popcount for 32-bit register masks.
.globl _arm64_popcount32
_arm64_popcount32:
    fmov    s0, w0
    cnt     v0.8b, v0.8b
    uaddlv  h0, v0.8b
    fmov    w0, s0
    ret

// void arm64_u32_to_hex(uint32_t val, char *out)
// Writes 8 uppercase hex chars + NUL terminator into out (needs >= 9 bytes).
.globl _arm64_u32_to_hex
_arm64_u32_to_hex:
    cbz     x1, .Lhex_ret
    mov     w2, #8
    mov     x3, x1
.Lhex_loop:
    lsr     w4, w0, #28
    and     w4, w4, #0xF
    cmp     w4, #10
    b.lt    .Lhex_digit
    add     w4, w4, #('A' - 10)
    b       .Lhex_store
.Lhex_digit:
    add     w4, w4, #'0'
.Lhex_store:
    strb    w4, [x3], #1
    lsl     w0, w0, #4
    subs    w2, w2, #1
    b.ne    .Lhex_loop
    strb    wzr, [x3]
.Lhex_ret:
    ret
