/* insnlab - Unit Tests for ARM64 Assembly Engine
 * License: GPL-3.0
 */
#include "../src/insnlab.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int g_tests_run = 0;

#define RUN_TEST(fn) do { \
    printf("  [TEST] %-34s ", #fn); \
    fn(); \
    g_tests_run++; \
    printf("PASS\n"); \
} while (0)

static void test_decode_alu_imm(void) {
    InsnInfo info;
    /* ADD X0, X1, #42 -> 0x9100A820 */
    int cls = arm64_decode_insn(0x9100A820u, &info);
    assert(cls == INSN_ALU_IMM);
    assert(info.cls == INSN_ALU_IMM);
    assert(info.rd == 0);
    assert(info.rn == 1);
    assert(info.latency == 1);
}

static void test_decode_alu_reg(void) {
    InsnInfo info;
    /* ADD X2, X3, X4 -> 0x8B040062 */
    int cls = arm64_decode_insn(0x8B040062u, &info);
    assert(cls == INSN_ALU_REG);
    assert(info.rd == 2);
    assert(info.rn == 3);
    assert(info.rm == 4);
}

static void test_decode_branch_ret(void) {
    InsnInfo info;
    /* RET -> 0xD65F03C0 */
    int cls = arm64_decode_insn(0xD65F03C0u, &info);
    assert(cls == INSN_BRANCH);
    assert(info.is_branch == 1);
    assert(info.rn == 30);
}

static void test_decode_system_nop(void) {
    InsnInfo info;
    /* NOP -> 0xD503201F */
    int cls = arm64_decode_insn(0xD503201Fu, &info);
    assert(cls == INSN_SYSTEM);
}

static void test_decode_load_store(void) {
    InsnInfo info;
    /* LDR X5, [X6] -> 0xF94000C5 */
    int cls = arm64_decode_insn(0xF94000C5u, &info);
    assert(cls == INSN_LOAD_STORE);
    assert(info.is_mem == 1);
    assert(info.rd == 5);
    assert(info.rn == 6);
    assert(info.latency == 4);
}

static void test_decode_simd(void) {
    InsnInfo info;
    /* FMLA V0.4S, V1.4S, V2.4S -> 0x4E22CC20 */
    int cls = arm64_decode_insn(0x4E22CC20u, &info);
    assert(cls == INSN_SIMD_FP);
    assert(info.is_simd == 1);
}

static void test_decode_mul_div(void) {
    InsnInfo info;
    /* MUL X0, X1, X2 -> 0x9B027C20 */
    int cls = arm64_decode_insn(0x9B027C20u, &info);
    assert(cls == INSN_MUL_DIV);
    assert(info.latency == 3);
}

static void test_decode_pcrel(void) {
    InsnInfo info;
    /* ADRP X8, #0 -> 0x90000008 */
    int cls = arm64_decode_insn(0x90000008u, &info);
    assert(cls == INSN_PC_REL);
    assert(info.rd == 8);
}

static void test_analyze_stream(void) {
    const uint32_t stream[] = {
        0x9100A820u, /* ALU_IMM  */
        0x8B040062u, /* ALU_REG  */
        0xF94000C5u, /* LD/ST    */
        0xD503201Fu, /* SYSTEM   */
        0xD65F03C0u, /* BRANCH   */
    };
    InsnStats stats;
    arm64_analyze_stream(stream, 5, &stats);
    assert(stats.total == 5);
    assert(stats.counts[INSN_ALU_IMM] == 1);
    assert(stats.counts[INSN_ALU_REG] == 1);
    assert(stats.counts[INSN_LOAD_STORE] == 1);
    assert(stats.counts[INSN_SYSTEM] == 1);
    assert(stats.counts[INSN_BRANCH] == 1);
    assert(stats.basic_blocks == 2);
    assert(stats.est_cycles == 1 + 1 + 4 + 2 + 1);
    assert(arm64_popcount32(stats.gpr_mask) >= 7);
}

static void test_popcount_and_hex(void) {
    assert(arm64_popcount32(0x00000000u) == 0);
    assert(arm64_popcount32(0xFFFFFFFFu) == 32);
    assert(arm64_popcount32(0xA5A50F0Fu) == 16);

    char buf[12];
    arm64_u32_to_hex(0xDEADBEEFu, buf);
    assert(strcmp(buf, "DEADBEEF") == 0);
    arm64_u32_to_hex(0x00000001u, buf);
    assert(strcmp(buf, "00000001") == 0);
}

static void test_hw_counters(void) {
    uint64_t freq = arm64_read_cntfrq();
    assert(freq > 0);
    uint64_t t1 = arm64_bench_alu_add(40000ULL);
    uint64_t t2 = arm64_bench_neon_fma(40000ULL);
    uint64_t t3 = arm64_bench_mul_chain(10000ULL);
    (void)t1; (void)t2; (void)t3;
}

int main(void) {
    printf("Running insnlab ARM64 Assembly Engine tests...\n");
    RUN_TEST(test_decode_alu_imm);
    RUN_TEST(test_decode_alu_reg);
    RUN_TEST(test_decode_branch_ret);
    RUN_TEST(test_decode_system_nop);
    RUN_TEST(test_decode_load_store);
    RUN_TEST(test_decode_simd);
    RUN_TEST(test_decode_mul_div);
    RUN_TEST(test_decode_pcrel);
    RUN_TEST(test_analyze_stream);
    RUN_TEST(test_popcount_and_hex);
    RUN_TEST(test_hw_counters);
    printf("All %d tests passed.\n", g_tests_run);
    return 0;
}
