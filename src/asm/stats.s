// insnlab - ARM64 Instruction Stream Statistics Engine (Mach-O ARM64 Assembly)
// License: GPL-3.0
//
// Analyzes an array of 32-bit ARM64 instructions using _arm64_decode_insn
// and populates an InsnStats struct:
//
//   struct InsnStats {
//       uint64_t total;          // offset 0
//       uint64_t counts[9];      // offset 8..79 (one per InsnClass 0..8)
//       uint64_t est_cycles;     // offset 80
//       uint64_t basic_blocks;   // offset 88
//       uint32_t gpr_mask;       // offset 96 (bitmask of X0..X30 used)
//       uint32_t pad;            // offset 100
//   }; // total 104 bytes

.text
.p2align 2

// void arm64_analyze_stream(const uint32_t *insns, size_t count, InsnStats *stats)
// x0 = pointer to uint32_t instruction array
// x1 = count
// x2 = pointer to InsnStats
.globl _arm64_analyze_stream
_arm64_analyze_stream:
    cbz     x2, .Lstat_ret

    // Save callee-saved registers & allocate 16 bytes for InsnInfo on stack
    stp     x29, x30, [sp, #-48]!
    mov     x29, sp
    stp     x19, x20, [sp, #16]
    stp     x21, x22, [sp, #32]

    mov     x19, x0             // insns ptr
    mov     x20, x1             // remaining count
    mov     x21, x2             // stats ptr

    // Zero stats struct (104 bytes = 13 qwords)
    mov     x9, #0
    mov     x10, #13
    mov     x11, x21
.Lzero_loop:
    str     xzr, [x11], #8
    subs    x10, x10, #1
    b.ne    .Lzero_loop

    cbz     x20, .Lstat_done

    // Allocate stack buffer for InsnInfo (16 bytes)
    sub     sp, sp, #16
    mov     x22, sp             // &info

    // Start with 1 basic block
    mov     x9, #1
    str     x9, [x21, #88]
    str     x20, [x21, #0]      // total = count

.Lstat_loop:
    ldr     w0, [x19], #4       // load next instruction
    mov     x1, x22             // &info
    bl      _arm64_decode_insn

    // Increment counts[cls]
    ldrb    w9, [x22, #4]       // cls
    cmp     w9, #8
    b.hi    .Lskip_cls
    add     x10, x21, #8
    ldr     x11, [x10, x9, lsl #3]
    add     x11, x11, #1
    str     x11, [x10, x9, lsl #3]
.Lskip_cls:

    // Add latency to est_cycles
    ldrb    w9, [x22, #8]
    ldr     x10, [x21, #80]
    add     x10, x10, x9
    str     x10, [x21, #80]

    // If branch, increment basic_blocks
    ldrb    w9, [x22, #9]
    cbz     w9, .Lno_bb
    ldr     x10, [x21, #88]
    add     x10, x10, #1
    str     x10, [x21, #88]
.Lno_bb:

    // Update gpr_mask for non-SIMD instructions
    ldrb    w9, [x22, #11]
    cbnz    w9, .Lnext_insn

    ldr     w10, [x21, #96]     // current gpr_mask
    mov     w12, #1

    ldrb    w9, [x22, #5]       // rd
    cmp     w9, #31
    b.hs    .Lchk_rn
    lsl     w11, w12, w9
    orr     w10, w10, w11
.Lchk_rn:
    ldrb    w9, [x22, #6]       // rn
    cmp     w9, #31
    b.hs    .Lchk_rm
    lsl     w11, w12, w9
    orr     w10, w10, w11
.Lchk_rm:
    ldrb    w9, [x22, #7]       // rm
    cmp     w9, #31
    b.hs    .Lstore_mask
    lsl     w11, w12, w9
    orr     w10, w10, w11
.Lstore_mask:
    str     w10, [x21, #96]

.Lnext_insn:
    subs    x20, x20, #1
    b.ne    .Lstat_loop

    add     sp, sp, #16

.Lstat_done:
    ldp     x21, x22, [sp, #32]
    ldp     x19, x20, [sp, #16]
    ldp     x29, x30, [sp], #48
.Lstat_ret:
    ret
