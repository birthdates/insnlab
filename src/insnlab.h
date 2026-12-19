/* insnlab - ARM64 Instruction Micro-Analyzer & Cycle-Cost TUI Workbench
 * License: GPL-3.0
 */
#ifndef INSNLAB_H
#define INSNLAB_H

#include <stddef.h>
#include <stdint.h>

typedef enum {
    INSN_UNKNOWN    = 0,
    INSN_ALU_IMM    = 1,
    INSN_ALU_REG    = 2,
    INSN_BRANCH     = 3,
    INSN_LOAD_STORE = 4,
    INSN_SIMD_FP    = 5,
    INSN_MUL_DIV    = 6,
    INSN_SYSTEM     = 7,
    INSN_PC_REL     = 8,
    INSN_CLASS_COUNT = 9
} InsnClass;

typedef struct {
    uint32_t raw;
    uint8_t  cls;
    uint8_t  rd;
    uint8_t  rn;
    uint8_t  rm;
    uint8_t  latency;
    uint8_t  is_branch;
    uint8_t  is_mem;
    uint8_t  is_simd;
} InsnInfo;

typedef struct {
    uint64_t total;
    uint64_t counts[INSN_CLASS_COUNT];
    uint64_t est_cycles;
    uint64_t basic_blocks;
    uint32_t gpr_mask;
    uint32_t pad;
} InsnStats;

/* ARM64 Assembly Engine Exports */
extern int      arm64_decode_insn(uint32_t insn, InsnInfo *out);
extern void     arm64_analyze_stream(const uint32_t *insns, size_t count, InsnStats *stats);
extern uint64_t arm64_read_cntvct(void);
extern uint64_t arm64_read_cntfrq(void);
extern uint64_t arm64_bench_alu_add(uint64_t iterations);
extern uint64_t arm64_bench_neon_fma(uint64_t iterations);
extern uint64_t arm64_bench_mul_chain(uint64_t iterations);
extern uint64_t arm64_bench_mem_seq(const uint64_t *buf, uint64_t count, uint64_t rounds);
extern uint32_t arm64_popcount32(uint32_t x);
extern void     arm64_u32_to_hex(uint32_t val, char *out);

static inline const char *insn_class_name(uint8_t cls) {
    static const char *names[INSN_CLASS_COUNT] = {
        "UNKNOWN", "ALU_IMM", "ALU_REG", "BRANCH",
        "LD/ST",   "SIMD/FP", "MUL/DIV", "SYSTEM", "PC_REL"
    };
    return (cls < INSN_CLASS_COUNT) ? names[cls] : "UNKNOWN";
}

#endif /* INSNLAB_H */
