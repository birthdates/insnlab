// insnlab - ARM64 Hardware Counter Microbenchmark Kernels (Mach-O ARM64 Assembly)
// License: GPL-3.0
//
// Uses CNTVCT_EL0 (virtual counter) and CNTFRQ_EL0 (counter frequency)
// to measure real execution throughput of tight ARM64 instruction loops.

.text
.p2align 2

// uint64_t arm64_read_cntvct(void)
.globl _arm64_read_cntvct
_arm64_read_cntvct:
    isb
    mrs     x0, cntvct_el0
    ret

// uint64_t arm64_read_cntfrq(void)
.globl _arm64_read_cntfrq
_arm64_read_cntfrq:
    mrs     x0, cntfrq_el0
    ret

// uint64_t arm64_bench_alu_add(uint64_t iterations)
// Measures independent integer ADD throughput (4-way ILP unrolled).
// Returns elapsed counter ticks.
.globl _arm64_bench_alu_add
_arm64_bench_alu_add:
    mov     x1, #1
    mov     x2, #2
    mov     x3, #3
    mov     x4, #4
    lsr     x5, x0, #2          // 4 ops per iteration
    cbz     x5, .Lalu_zero

    isb
    mrs     x6, cntvct_el0
.p2align 4
.Lalu_loop:
    add     x1, x1, x1
    add     x2, x2, x2
    add     x3, x3, x3
    add     x4, x4, x4
    subs    x5, x5, #1
    b.ne    .Lalu_loop
    isb
    mrs     x7, cntvct_el0
    sub     x0, x7, x6
    ret
.Lalu_zero:
    mov     x0, #0
    ret

// uint64_t arm64_bench_neon_fma(uint64_t iterations)
// Measures NEON vector float32x4 FMA throughput (4 independent accumulators).
// Returns elapsed counter ticks.
.globl _arm64_bench_neon_fma
_arm64_bench_neon_fma:
    movi    v0.4s, #1
    movi    v1.4s, #1
    movi    v2.4s, #1
    movi    v3.4s, #1
    movi    v4.4s, #2
    lsr     x5, x0, #2
    cbz     x5, .Lneon_zero

    isb
    mrs     x6, cntvct_el0
.p2align 4
.Lneon_loop:
    fmla    v0.4s, v4.4s, v4.4s
    fmla    v1.4s, v4.4s, v4.4s
    fmla    v2.4s, v4.4s, v4.4s
    fmla    v3.4s, v4.4s, v4.4s
    subs    x5, x5, #1
    b.ne    .Lneon_loop
    isb
    mrs     x7, cntvct_el0
    sub     x0, x7, x6
    ret
.Lneon_zero:
    mov     x0, #0
    ret

// uint64_t arm64_bench_mul_chain(uint64_t iterations)
// Measures dependent integer MUL latency chain.
// Returns elapsed counter ticks.
.globl _arm64_bench_mul_chain
_arm64_bench_mul_chain:
    mov     x1, #3
    mov     x2, #7
    mov     x5, x0
    cbz     x5, .Lmul_zero

    isb
    mrs     x6, cntvct_el0
.p2align 4
.Lmul_loop:
    mul     x1, x1, x2
    subs    x5, x5, #1
    b.ne    .Lmul_loop
    isb
    mrs     x7, cntvct_el0
    sub     x0, x7, x6
    ret
.Lmul_zero:
    mov     x0, #0
    ret

// uint64_t arm64_bench_mem_seq(const uint64_t *buf, uint64_t count, uint64_t rounds)
// Measures sequential 64-bit load bandwidth.
// Returns elapsed counter ticks.
.globl _arm64_bench_mem_seq
_arm64_bench_mem_seq:
    cbz     x0, .Lmem_zero
    cbz     x1, .Lmem_zero
    cbz     x2, .Lmem_zero

    isb
    mrs     x6, cntvct_el0
.p2align 4
.Lmem_round:
    mov     x3, x0
    mov     x4, x1
.Lmem_inner:
    ldr     x9, [x3], #8
    subs    x4, x4, #1
    b.ne    .Lmem_inner
    subs    x2, x2, #1
    b.ne    .Lmem_round
    isb
    mrs     x7, cntvct_el0
    sub     x0, x7, x6
    ret
.Lmem_zero:
    mov     x0, #0
    ret
