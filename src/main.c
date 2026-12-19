/* insnlab - Interactive ARM64 Instruction Micro-Analyzer & Cycle-Cost TUI
 * License: GPL-3.0
 */
#include "insnlab.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <termios.h>
#include <sys/ioctl.h>
#include <time.h>

#define VERSION "0.1.0"
#define HISTORY_PATH "data/history.json"
#define MAX_INSNS 4096
#define MAX_SNAPSHOTS 64

/* ANSI Theme Definition */
typedef struct {
    const char *name;
    const char *primary;
    const char *accent;
    const char *good;
    const char *warn;
    const char *muted;
    const char *bar;
} Theme;

static const Theme THEMES[] = {
    { "Neon Cyan",   "\033[1;36m", "\033[1;35m", "\033[1;32m", "\033[1;33m", "\033[90m", "\033[36m" },
    { "Amber CRT",   "\033[1;33m", "\033[1;31m", "\033[1;32m", "\033[33m",   "\033[90m", "\033[33m" },
    { "Matrix",      "\033[1;32m", "\033[1;37m", "\033[32m",   "\033[1;33m", "\033[90m", "\033[32m" },
    { "Nord Ice",    "\033[1;34m", "\033[1;36m", "\033[1;32m", "\033[1;35m", "\033[90m", "\033[34m" },
};
static const int NUM_THEMES = (int)(sizeof(THEMES) / sizeof(THEMES[0]));

/* Benchmark Results */
typedef struct {
    uint64_t freq_hz;
    uint64_t alu_ticks;
    uint64_t neon_ticks;
    uint64_t mul_ticks;
    uint64_t mem_ticks;
    uint64_t alu_iters;
    uint64_t neon_iters;
    uint64_t mul_iters;
    uint64_t mem_bytes;
} BenchResult;

/* Undo/Redo state for UI selection */
typedef struct {
    int view;
    int selected;
} UiState;

typedef struct {
    char label[64];
    uint64_t total_insns;
    uint64_t est_cycles;
    uint64_t gpr_used;
    double alu_ns;
    double neon_ns;
    double mul_ns;
} Snapshot;

/* Global App State */
static struct termios g_orig_termios;
static int g_raw_mode = 0;
static int g_view = 1;       /* 1..5 */
static int g_theme = 0;
static int g_show_help = 0;
static int g_selected = 0;
static int g_scroll = 0;
static char g_status[128] = "Ready — press ? for help, 1-5 to switch views, r to re-run benchmarks";
static char g_source_name[128] = "Built-in ARM64 Self-Analysis (.text)";

static uint32_t g_insns[MAX_INSNS];
static size_t   g_insn_count = 0;
static InsnInfo g_decoded[MAX_INSNS];
static InsnStats g_stats;
static BenchResult g_bench;

static Snapshot g_snaps[MAX_SNAPSHOTS];
static int g_snap_count = 0;

static UiState g_undo[32];
static int g_undo_top = -1;
static UiState g_redo[32];
static int g_redo_top = -1;

static void push_undo(void) {
    if (g_undo_top < 31) g_undo_top++;
    g_undo[g_undo_top].view = g_view;
    g_undo[g_undo_top].selected = g_selected;
    g_redo_top = -1;
}

static void disable_raw_mode(void) {
    if (g_raw_mode) {
        tcsetattr(STDIN_FILENO, TCSAFLUSH, &g_orig_termios);
        printf("\033[?25h\033[0m");
        fflush(stdout);
        g_raw_mode = 0;
    }
}

static void enable_raw_mode(void) {
    if (!isatty(STDIN_FILENO)) return;
    if (tcgetattr(STDIN_FILENO, &g_orig_termios) == -1) return;
    atexit(disable_raw_mode);
    struct termios raw = g_orig_termios;
    raw.c_lflag &= ~(ECHO | ICANON | IEXTEN);
    raw.c_iflag &= ~(IXON | ICRNL);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
    printf("\033[?25l");
    fflush(stdout);
    g_raw_mode = 1;
}

static void load_self_code(void) {
    /* Read real compiled ARM64 instructions directly from our own assembly engine */
    const uint32_t *fn = (const uint32_t *)(uintptr_t)&arm64_decode_insn;
    size_t max_words = 192;
    g_insn_count = 0;
    for (size_t i = 0; i < max_words && g_insn_count < MAX_INSNS; i++) {
        g_insns[g_insn_count++] = fn[i];
    }
    snprintf(g_source_name, sizeof(g_source_name), "arm64_decode_insn() live .text (%zu insns)", g_insn_count);
}

static int load_binary_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    g_insn_count = fread(g_insns, sizeof(uint32_t), MAX_INSNS, f);
    fclose(f);
    if (g_insn_count == 0) return -2;
    snprintf(g_source_name, sizeof(g_source_name), "%s (%zu insns)", path, g_insn_count);
    return 0;
}

static void analyze_loaded(void) {
    for (size_t i = 0; i < g_insn_count; i++) {
        arm64_decode_insn(g_insns[i], &g_decoded[i]);
    }
    arm64_analyze_stream(g_insns, g_insn_count, &g_stats);
}

static void run_benchmarks(void) {
    g_bench.freq_hz    = arm64_read_cntfrq();
    if (g_bench.freq_hz == 0) g_bench.freq_hz = 24000000ULL;

    g_bench.alu_iters  = 40000000ULL;
    g_bench.neon_iters = 40000000ULL;
    g_bench.mul_iters  = 10000000ULL;

    /* Warmup */
    (void)arm64_bench_alu_add(40000ULL);
    (void)arm64_bench_neon_fma(40000ULL);
    (void)arm64_bench_mul_chain(10000ULL);

    g_bench.alu_ticks  = arm64_bench_alu_add(g_bench.alu_iters);
    g_bench.neon_ticks = arm64_bench_neon_fma(g_bench.neon_iters);
    g_bench.mul_ticks  = arm64_bench_mul_chain(g_bench.mul_iters);

    const size_t buf_elems = 4096;
    uint64_t *buf = (uint64_t *)calloc(buf_elems, sizeof(uint64_t));
    if (buf) {
        const uint64_t rounds = 2000ULL;
        g_bench.mem_ticks = arm64_bench_mem_seq(buf, buf_elems, rounds);
        g_bench.mem_bytes = buf_elems * sizeof(uint64_t) * rounds;
        free(buf);
    }
}

static double ticks_to_ns(uint64_t ticks, uint64_t freq) {
    if (freq == 0) return 0.0;
    return ((double)ticks * 1e9) / (double)freq;
}

static void load_history(void) {
    FILE *f = fopen(HISTORY_PATH, "r");
    if (!f) return;
    g_snap_count = 0;
    char line[256];
    while (fgets(line, sizeof(line), f) && g_snap_count < MAX_SNAPSHOTS) {
        Snapshot *s = &g_snaps[g_snap_count];
        if (sscanf(line, "{\"label\":\"%63[^\"]\",\"insns\":%llu,\"cycles\":%llu,\"gprs\":%llu,\"alu_ns\":%lf,\"neon_ns\":%lf,\"mul_ns\":%lf}",
                   s->label,
                   (unsigned long long *)&s->total_insns,
                   (unsigned long long *)&s->est_cycles,
                   (unsigned long long *)&s->gpr_used,
                   &s->alu_ns, &s->neon_ns, &s->mul_ns) == 7) {
            g_snap_count++;
        }
    }
    fclose(f);
}

static void save_snapshot(void) {
    if (g_snap_count >= MAX_SNAPSHOTS) return;
    Snapshot *s = &g_snaps[g_snap_count++];
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    strftime(s->label, sizeof(s->label), "%Y-%m-%d %H:%M:%S", t);
    s->total_insns = g_stats.total;
    s->est_cycles  = g_stats.est_cycles;
    s->gpr_used    = arm64_popcount32(g_stats.gpr_mask);
    s->alu_ns      = ticks_to_ns(g_bench.alu_ticks, g_bench.freq_hz) / (double)g_bench.alu_iters;
    s->neon_ns     = ticks_to_ns(g_bench.neon_ticks, g_bench.freq_hz) / (double)g_bench.neon_iters;
    s->mul_ns      = ticks_to_ns(g_bench.mul_ticks, g_bench.freq_hz) / (double)g_bench.mul_iters;

    FILE *f = fopen(HISTORY_PATH, "w");
    if (!f) {
        snprintf(g_status, sizeof(g_status), "Error: could not write %s", HISTORY_PATH);
        return;
    }
    for (int i = 0; i < g_snap_count; i++) {
        Snapshot *p = &g_snaps[i];
        fprintf(f, "{\"label\":\"%s\",\"insns\":%llu,\"cycles\":%llu,\"gprs\":%llu,\"alu_ns\":%.4f,\"neon_ns\":%.4f,\"mul_ns\":%.4f}\n",
                p->label,
                (unsigned long long)p->total_insns,
                (unsigned long long)p->est_cycles,
                (unsigned long long)p->gpr_used,
                p->alu_ns, p->neon_ns, p->mul_ns);
    }
    fclose(f);
    snprintf(g_status, sizeof(g_status), "Saved snapshot #%d to %s", g_snap_count, HISTORY_PATH);
}

static void draw_bar(uint64_t val, uint64_t max_val, int width, const char *color) {
    int filled = (max_val > 0) ? (int)((val * (uint64_t)width) / max_val) : 0;
    if (filled > width) filled = width;
    printf("%s", color);
    for (int i = 0; i < filled; i++) printf("█");
    printf("\033[90m");
    for (int i = filled; i < width; i++) printf("░");
    printf("\033[0m");
}

static void render_header(const Theme *th) {
    printf("%s╔══════════════════════════════════════════════════════════════════════════════╗\033[0m\n", th->primary);
    printf("%s║\033[0m  %sinsnlab\033[0m %sv%s\033[0m  —  ARM64 Instruction Micro-Analyzer & Cycle-Cost TUI      %s║\033[0m\n",
           th->primary, th->accent, th->muted, VERSION, th->primary);
    printf("%s╚══════════════════════════════════════════════════════════════════════════════╝\033[0m\n", th->primary);

    const char *tabs[5] = { "1:Decoder", "2:Histogram", "3:Benchmarks", "4:History", "5:Themes" };
    printf("  ");
    for (int i = 0; i < 5; i++) {
        if (g_view == i + 1) {
            printf("%s[%s]\033[0m  ", th->accent, tabs[i]);
        } else {
            printf("%s %s \033[0m  ", th->muted, tabs[i]);
        }
    }
    printf("  %s?:Help  q:Quit\033[0m\n", th->muted);
    printf("%s────────────────────────────────────────────────────────────────────────────────\033[0m\n", th->muted);
}

static void render_view_decoder(const Theme *th) {
    printf("  Source: %s%s\033[0m  |  Basic Blocks: %s%llu\033[0m  |  Est. Cycles: %s%llu\033[0m\n\n",
           th->good, g_source_name,
           th->accent, (unsigned long long)g_stats.basic_blocks,
           th->warn, (unsigned long long)g_stats.est_cycles);

    printf("  %sIDX    HEX WORD   CLASS       RD    RN    RM    LAT   FLAGS\033[0m\n", th->muted);
    printf("  %s─────  ─────────  ──────────  ────  ────  ────  ────  ─────────\033[0m\n", th->muted);

    int rows = 14;
    if (g_selected < g_scroll) g_scroll = g_selected;
    if (g_selected >= g_scroll + rows) g_scroll = g_selected - rows + 1;

    char hexbuf[12];
    for (int i = 0; i < rows && (size_t)(g_scroll + i) < g_insn_count; i++) {
        int idx = g_scroll + i;
        InsnInfo *info = &g_decoded[idx];
        arm64_u32_to_hex(info->raw, hexbuf);
        const char *marker = (idx == g_selected) ? th->accent : "";
        const char *reset  = (idx == g_selected) ? "\033[0m" : "";
        char rd[8], rn[8], rm[8];
        if (info->rd < 32) snprintf(rd, sizeof(rd), "%c%u", info->is_simd ? 'V' : 'X', info->rd); else strcpy(rd, "-");
        if (info->rn < 32) snprintf(rn, sizeof(rn), "%c%u", info->is_simd ? 'V' : 'X', info->rn); else strcpy(rn, "-");
        if (info->rm < 32) snprintf(rm, sizeof(rm), "%c%u", info->is_simd ? 'V' : 'X', info->rm); else strcpy(rm, "-");

        char flags[16] = "";
        if (info->is_branch) strcat(flags, "BR ");
        if (info->is_mem)    strcat(flags, "MEM ");
        if (info->is_simd)   strcat(flags, "VEC");
        if (flags[0] == '\0') strcpy(flags, "-");

        printf("  %s%s%04d  0x%s  %-10s  %-4s  %-4s  %-4s  %2uc   %-9s%s\n",
               idx == g_selected ? "▸" : " ", marker, idx, hexbuf,
               insn_class_name(info->cls), rd, rn, rm, info->latency, flags, reset);
    }
}

static void render_view_histogram(const Theme *th) {
    uint64_t max_c = 1;
    for (int i = 0; i < INSN_CLASS_COUNT; i++) {
        if (g_stats.counts[i] > max_c) max_c = g_stats.counts[i];
    }
    printf("  %sInstruction Class Distribution (%llu total)\033[0m\n\n",
           th->primary, (unsigned long long)g_stats.total);

    for (int i = 1; i < INSN_CLASS_COUNT; i++) {
        double pct = g_stats.total > 0 ? (100.0 * (double)g_stats.counts[i]) / (double)g_stats.total : 0.0;
        printf("  %-9s  %4llu  (%5.1f%%)  ", insn_class_name((uint8_t)i),
               (unsigned long long)g_stats.counts[i], pct);
        draw_bar(g_stats.counts[i], max_c, 34, th->bar);
        printf("\n");
    }

    uint32_t used = arm64_popcount32(g_stats.gpr_mask);
    printf("\n  %sGPR Register Pressure (%u / 31 active)\033[0m\n  ", th->primary, used);
    for (int r = 0; r < 31; r++) {
        int active = (g_stats.gpr_mask >> r) & 1;
        if (active) printf("%sX%d\033[0m ", th->good, r);
        else        printf("%s·\033[0m  ", th->muted);
        if (r == 15) printf("\n  ");
    }
    printf("\n");
}

static void render_view_benchmarks(const Theme *th) {
    double freq_mhz = (double)g_bench.freq_hz / 1e6;
    double alu_ns   = ticks_to_ns(g_bench.alu_ticks, g_bench.freq_hz) / (double)g_bench.alu_iters;
    double neon_ns  = ticks_to_ns(g_bench.neon_ticks, g_bench.freq_hz) / (double)g_bench.neon_iters;
    double mul_ns   = ticks_to_ns(g_bench.mul_ticks, g_bench.freq_hz) / (double)g_bench.mul_iters;
    double mem_s    = ticks_to_ns(g_bench.mem_ticks, g_bench.freq_hz) / 1e9;
    double mem_gbps = mem_s > 0.0 ? ((double)g_bench.mem_bytes / 1e9) / mem_s : 0.0;

    printf("  %sLive ARM64 CNTVCT_EL0 Microbenchmarks\033[0m  (Timer freq: %.2f MHz)\n\n",
           th->primary, freq_mhz);
    printf("  %-26s  %10.4f ns/op   %10.2f Gops/s\n", "ALU ADD (4-way ILP)", alu_ns, alu_ns > 0 ? 1.0 / alu_ns : 0.0);
    printf("  %-26s  %10.4f ns/op   %10.2f Gops/s\n", "NEON FMLA v4s (4-way)", neon_ns, neon_ns > 0 ? 1.0 / neon_ns : 0.0);
    printf("  %-26s  %10.4f ns/op   %10.2f Gops/s\n", "MUL Latency Chain", mul_ns, mul_ns > 0 ? 1.0 / mul_ns : 0.0);
    printf("  %-26s  %10.2f GB/s    (%llu MB read)\n", "SEQ LDR (64-bit, L1/L2)", mem_gbps,
           (unsigned long long)(g_bench.mem_bytes / (1024 * 1024)));

    printf("\n  Press %sr\033[0m to re-run benchmarks  |  %ss\033[0m to save snapshot to %s\n",
           th->accent, th->accent, HISTORY_PATH);
}

static void render_view_history(const Theme *th) {
    printf("  %sSaved Snapshots (%d / %d)\033[0m  —  %s\n\n", th->primary, g_snap_count, MAX_SNAPSHOTS, HISTORY_PATH);
    if (g_snap_count == 0) {
        printf("  %sNo snapshots saved yet. Press 's' in any view to save the current run.\033[0m\n", th->muted);
        return;
    }
    printf("  %s#   TIMESTAMP            INSNS  CYCLES  GPRS  ALU ns/op  NEON ns/op  MUL ns/op\033[0m\n", th->muted);
    for (int i = g_snap_count - 1; i >= 0 && i >= g_snap_count - 12; i--) {
        Snapshot *s = &g_snaps[i];
        printf("  %-2d  %-19s  %5llu  %6llu  %4llu  %9.4f  %10.4f  %9.4f\n",
               i + 1, s->label,
               (unsigned long long)s->total_insns,
               (unsigned long long)s->est_cycles,
               (unsigned long long)s->gpr_used,
               s->alu_ns, s->neon_ns, s->mul_ns);
    }
}

static void render_view_themes(const Theme *th) {
    printf("  %sColor Themes\033[0m  (press %st\033[0m to cycle)\n\n", th->primary, th->accent);
    for (int i = 0; i < NUM_THEMES; i++) {
        printf("  %s %s%s\033[0m  %sSample\033[0m  %sAccent\033[0m  %sGood\033[0m\n",
               (i == g_theme) ? "▸" : " ",
               THEMES[i].primary, THEMES[i].name,
               THEMES[i].bar, THEMES[i].accent, THEMES[i].good);
    }
}

static void render_help(const Theme *th) {
    printf("\n  %sKeyboard Shortcuts\033[0m\n\n", th->primary);
    printf("    1-5       Switch views (Decoder, Histogram, Benchmarks, History, Themes)\n");
    printf("    j / k     Move selection down / up in Decoder\n");
    printf("    r         Re-run live ARM64 microbenchmarks\n");
    printf("    s         Save current analysis + benchmark snapshot\n");
    printf("    t         Cycle color theme\n");
    printf("    u / R     Undo / Redo view & selection change\n");
    printf("    ?         Toggle this help overlay\n");
    printf("    q         Quit insnlab\n");
}

static void render_screen(void) {
    const Theme *th = &THEMES[g_theme];
    printf("\033[2J\033[H");
    render_header(th);

    if (g_show_help) {
        render_help(th);
    } else {
        switch (g_view) {
            case 1: render_view_decoder(th); break;
            case 2: render_view_histogram(th); break;
            case 3: render_view_benchmarks(th); break;
            case 4: render_view_history(th); break;
            case 5: render_view_themes(th); break;
            default: render_view_decoder(th); break;
        }
    }

    printf("\n%s────────────────────────────────────────────────────────────────────────────────\033[0m\n", th->muted);
    printf("  %s%s\033[0m\n", th->muted, g_status);
    fflush(stdout);
}

static void print_json_report(void) {
    double alu_ns  = ticks_to_ns(g_bench.alu_ticks, g_bench.freq_hz) / (double)g_bench.alu_iters;
    double neon_ns = ticks_to_ns(g_bench.neon_ticks, g_bench.freq_hz) / (double)g_bench.neon_iters;
    double mul_ns  = ticks_to_ns(g_bench.mul_ticks, g_bench.freq_hz) / (double)g_bench.mul_iters;
    printf("{\n");
    printf("  \"version\": \"%s\",\n", VERSION);
    printf("  \"source\": \"%s\",\n", g_source_name);
    printf("  \"total_insns\": %llu,\n", (unsigned long long)g_stats.total);
    printf("  \"est_cycles\": %llu,\n", (unsigned long long)g_stats.est_cycles);
    printf("  \"basic_blocks\": %llu,\n", (unsigned long long)g_stats.basic_blocks);
    printf("  \"gprs_used\": %u,\n", arm64_popcount32(g_stats.gpr_mask));
    printf("  \"bench\": {\n");
    printf("    \"cntfrq_hz\": %llu,\n", (unsigned long long)g_bench.freq_hz);
    printf("    \"alu_add_ns_per_op\": %.4f,\n", alu_ns);
    printf("    \"neon_fmla_ns_per_op\": %.4f,\n", neon_ns);
    printf("    \"mul_chain_ns_per_op\": %.4f\n", mul_ns);
    printf("  }\n");
    printf("}\n");
}

int main(int argc, char **argv) {
    int mode_bench = 0;
    int mode_json  = 0;
    int mode_demo  = 0;
    const char *analyze_path = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            printf("insnlab v%s - ARM64 Instruction Micro-Analyzer & Cycle-Cost TUI\n", VERSION);
            printf("Usage: insnlab [options]\n");
            printf("  --analyze <file>   Analyze raw ARM64 machine code binary\n");
            printf("  --bench            Run ARM64 hardware-counter benchmarks and exit\n");
            printf("  --json             Output analysis and benchmark report as JSON\n");
            printf("  --demo             Print a non-interactive snapshot of the dashboard\n");
            printf("  --version          Show version\n");
            return 0;
        } else if (strcmp(argv[i], "--version") == 0) {
            printf("insnlab %s\n", VERSION);
            return 0;
        } else if (strcmp(argv[i], "--bench") == 0) {
            mode_bench = 1;
        } else if (strcmp(argv[i], "--json") == 0) {
            mode_json = 1;
        } else if (strcmp(argv[i], "--demo") == 0) {
            mode_demo = 1;
        } else if (strcmp(argv[i], "--analyze") == 0 && i + 1 < argc) {
            analyze_path = argv[++i];
        } else {
            fprintf(stderr, "Error: unknown option '%s'. Run 'insnlab --help' for usage.\n", argv[i]);
            return 1;
        }
    }

    if (analyze_path) {
        int rc = load_binary_file(analyze_path);
        if (rc != 0) {
            fprintf(stderr, "Error: could not read ARM64 binary '%s' (code %d).\n", analyze_path, rc);
            return 1;
        }
    } else {
        load_self_code();
    }

    analyze_loaded();
    run_benchmarks();
    load_history();

    if (mode_json) {
        print_json_report();
        return 0;
    }

    if (mode_bench) {
        render_view_benchmarks(&THEMES[0]);
        return 0;
    }

    if (mode_demo || !isatty(STDIN_FILENO)) {
        render_screen();
        return 0;
    }

    enable_raw_mode();
    render_screen();

    char c;
    while (read(STDIN_FILENO, &c, 1) == 1) {
        if (c == 'q' || c == 'Q') break;
        if (c == '?') { g_show_help = !g_show_help; }
        else if (c >= '1' && c <= '5') { push_undo(); g_view = c - '0'; g_show_help = 0; }
        else if (c == 'j' || c == 'J') {
            if (g_selected + 1 < (int)g_insn_count) { push_undo(); g_selected++; }
        } else if (c == 'k' || c == 'K') {
            if (g_selected > 0) { push_undo(); g_selected--; }
        } else if (c == 't' || c == 'T') {
            g_theme = (g_theme + 1) % NUM_THEMES;
            snprintf(g_status, sizeof(g_status), "Theme switched to %s", THEMES[g_theme].name);
        } else if (c == 'r') {
            run_benchmarks();
            snprintf(g_status, sizeof(g_status), "Re-ran ARM64 CNTVCT_EL0 benchmarks");
        } else if (c == 's' || c == 'S') {
            save_snapshot();
        } else if (c == 'u' && g_undo_top >= 0) {
            if (g_redo_top < 31) g_redo_top++;
            g_redo[g_redo_top].view = g_view;
            g_redo[g_redo_top].selected = g_selected;
            g_view = g_undo[g_undo_top].view;
            g_selected = g_undo[g_undo_top].selected;
            g_undo_top--;
            snprintf(g_status, sizeof(g_status), "Undo");
        } else if (c == 'R' && g_redo_top >= 0) {
            if (g_undo_top < 31) g_undo_top++;
            g_undo[g_undo_top].view = g_view;
            g_undo[g_undo_top].selected = g_selected;
            g_view = g_redo[g_redo_top].view;
            g_selected = g_redo[g_redo_top].selected;
            g_redo_top--;
            snprintf(g_status, sizeof(g_status), "Redo");
        }
        render_screen();
    }

    disable_raw_mode();
    return 0;
}
