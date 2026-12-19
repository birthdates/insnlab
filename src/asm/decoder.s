// insnlab - ARM64 Instruction Decoder (Mach-O ARM64 Assembly)
// License: GPL-3.0
//
// Decodes a 32-bit AArch64 instruction word into a compact InsnInfo struct:
//   struct InsnInfo {
//       uint32_t raw;         // offset 0
//       uint8_t  cls;         // offset 4 (InsnClass enum 0..8)
//       uint8_t  rd;          // offset 5 (0..31, 0xFF if unused)
//       uint8_t  rn;          // offset 6 (0..31, 0xFF if unused)
//       uint8_t  rm;          // offset 7 (0..31, 0xFF if unused)
//       uint8_t  latency;     // offset 8 (estimated cycles)
//       uint8_t  is_branch;   // offset 9 (1 if branch/ret)
//       uint8_t  is_mem;      // offset 10 (1 if load/store)
//       uint8_t  is_simd;     // offset 11 (1 if SIMD/FP)
//   }; // total 12 bytes
//
// InsnClass enum:
//   0 = UNKNOWN
//   1 = ALU_IMM
//   2 = ALU_REG
//   3 = BRANCH
//   4 = LOAD_STORE
//   5 = SIMD_FP
//   6 = MUL_DIV
//   7 = SYSTEM
//   8 = PC_REL (ADR/ADRP)

.text
.p2align 2

// int arm64_decode_insn(uint32_t insn, InsnInfo *out)
// w0 = 32-bit instruction word
// x1 = pointer to InsnInfo (12 bytes)
// returns class id in w0
.globl _arm64_decode_insn
_arm64_decode_insn:
    cbz     x1, .Ldec_null

    // Store raw word
    str     w0, [x1, #0]

    // Default fields: rd=0xFF, rn=0xFF, rm=0xFF, latency=1, flags=0
    mov     w9, #0xFF
    strb    w9, [x1, #5]        // rd
    strb    w9, [x1, #6]        // rn
    strb    w9, [x1, #7]        // rm
    mov     w9, #1
    strb    w9, [x1, #8]        // latency
    strb    wzr, [x1, #9]       // is_branch
    strb    wzr, [x1, #10]      // is_mem
    strb    wzr, [x1, #11]      // is_simd

    // Extract op0 = bits [28:25]
    ubfx    w2, w0, #25, #4

    // Common register fields
    and     w3, w0, #0x1F       // rd = [4:0]
    ubfx    w4, w0, #5, #5      // rn = [9:5]
    ubfx    w5, w0, #16, #5     // rm = [20:16]

    // 1. Check PC-relative (ADR/ADRP): (insn & 0x1F000000) == 0x10000000
    and     w6, w0, #0x1F000000
    movz    w7, #0x1000, lsl #16
    cmp     w6, w7
    b.eq    .Lcls_pcrel

    // 2. Data Processing -- Immediate: op0 == 100x (8 or 9)
    and     w6, w2, #0xE
    cmp     w6, #0x8
    b.eq    .Lcls_alu_imm

    // 3. Branches, Exception, System: op0 == 101x (10 or 11)
    cmp     w6, #0xA
    b.eq    .Lcls_br_or_sys

    // 4. Loads and Stores: (op0 & 0x5) == 0x4
    mov     w7, #0x5
    and     w6, w2, w7
    cmp     w6, #0x4
    b.eq    .Lcls_ldst

    // 5. Data Processing -- Register: (op0 & 0x7) == 0x5
    and     w6, w2, #0x7
    cmp     w6, #0x5
    b.eq    .Lcls_dp_reg

    // 6. SIMD / Floating-Point: (op0 & 0x7) == 0x7
    cmp     w6, #0x7
    b.eq    .Lcls_simd

    // Fallback: UNKNOWN
    mov     w8, #0
    strb    w8, [x1, #4]
    mov     w0, w8
    ret

.Lcls_pcrel:
    mov     w8, #8              // PC_REL
    strb    w8, [x1, #4]
    strb    w3, [x1, #5]        // rd
    mov     w9, #1
    strb    w9, [x1, #8]
    mov     w0, w8
    ret

.Lcls_alu_imm:
    mov     w8, #1              // ALU_IMM
    strb    w8, [x1, #4]
    strb    w3, [x1, #5]        // rd
    strb    w4, [x1, #6]        // rn
    mov     w9, #1
    strb    w9, [x1, #8]
    mov     w0, w8
    ret

.Lcls_br_or_sys:
    // Check if System: (insn & 0xFFC00000) == 0xD5000000 (MSR/MRS/HINT/NOP/BARRIER)
    lsr     w6, w0, #22
    cmp     w6, #0x354          // 0xD50 >> 2 == 0x354
    b.eq    .Lcls_system
    cmp     w6, #0x355
    b.eq    .Lcls_system
    // Check SVC/BRK/HLT: (insn & 0xFF000000) == 0xD4000000
    lsr     w6, w0, #24
    cmp     w6, #0xD4
    b.eq    .Lcls_system

    // Otherwise BRANCH (B, BL, B.cond, CBZ, CBNZ, TBZ, TBNZ, BR, BLR, RET)
    mov     w8, #3              // BRANCH
    strb    w8, [x1, #4]
    mov     w9, #1
    strb    w9, [x1, #9]        // is_branch = 1
    strb    w9, [x1, #8]        // latency = 1 (best case)
    // For register branches (BR/BLR/RET), top byte is 0xD6
    cmp     w6, #0xD6
    b.ne    .Lbr_done
    strb    w4, [x1, #6]        // rn = target register
.Lbr_done:
    mov     w0, w8
    ret

.Lcls_system:
    mov     w8, #7              // SYSTEM
    strb    w8, [x1, #4]
    mov     w9, #2
    strb    w9, [x1, #8]        // latency heuristic = 2
    mov     w0, w8
    ret

.Lcls_ldst:
    mov     w8, #4              // LOAD_STORE
    strb    w8, [x1, #4]
    strb    w3, [x1, #5]        // rt
    strb    w4, [x1, #6]        // rn (base)
    mov     w9, #1
    strb    w9, [x1, #10]       // is_mem = 1
    mov     w9, #4
    strb    w9, [x1, #8]        // L1 hit latency ~4 cycles
    mov     w0, w8
    ret

.Lcls_dp_reg:
    // Distinguish MUL/MADD/DIV from standard ALU_REG:
    // 3-source (MADD/MSUB/MUL/SMADDL): (insn & 0x1F000000) == 0x1B000000
    and     w6, w0, #0x1F000000
    movz    w7, #0x1B00, lsl #16
    cmp     w6, w7
    b.eq    .Lcls_muldiv
    // UDIV/SDIV: (insn & 0x1FE0FC00) == 0x1AC00800
    ubfx    w6, w0, #10, #6
    and     w7, w0, #0x1FE00000
    movz    w9, #0x1AC0, lsl #16
    cmp     w7, w9
    b.ne    .Lcls_alu_reg
    cmp     w6, #0x2
    b.eq    .Lcls_muldiv
    cmp     w6, #0x3
    b.eq    .Lcls_muldiv

.Lcls_alu_reg:
    mov     w8, #2              // ALU_REG
    strb    w8, [x1, #4]
    strb    w3, [x1, #5]        // rd
    strb    w4, [x1, #6]        // rn
    strb    w5, [x1, #7]        // rm
    mov     w9, #1
    strb    w9, [x1, #8]
    mov     w0, w8
    ret

.Lcls_muldiv:
    mov     w8, #6              // MUL_DIV
    strb    w8, [x1, #4]
    strb    w3, [x1, #5]        // rd
    strb    w4, [x1, #6]        // rn
    strb    w5, [x1, #7]        // rm
    mov     w9, #3
    strb    w9, [x1, #8]        // mul/div latency heuristic
    mov     w0, w8
    ret

.Lcls_simd:
    mov     w8, #5              // SIMD_FP
    strb    w8, [x1, #4]
    strb    w3, [x1, #5]        // vd
    strb    w4, [x1, #6]        // vn
    strb    w5, [x1, #7]        // vm
    mov     w9, #1
    strb    w9, [x1, #11]       // is_simd = 1
    mov     w9, #2
    strb    w9, [x1, #8]        // SIMD latency heuristic
    mov     w0, w8
    ret

.Ldec_null:
    mov     w0, #0
    ret
