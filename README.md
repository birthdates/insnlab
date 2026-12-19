# insnlab

[![CI](https://github.com/liam/insnlab/actions/workflows/ci.yml/badge.svg)](https://github.com/liam/insnlab/actions/workflows/ci.yml)
[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](LICENSE)
[![Arch: ARM64](https://img.shields.io/badge/Arch-ARM64%20(AArch64)-cyan.svg)](#)

An **ARM64 Instruction Micro-Analyzer & Interactive Cycle-Cost TUI Workbench**, built with a hand-written **AArch64 Assembly** core engine and a zero-dependency C terminal UI.

```text
╔══════════════════════════════════════════════════════════════════════════════╗
║  insnlab v0.1.0  —  ARM64 Instruction Micro-Analyzer & Cycle-Cost TUI      ║
╚══════════════════════════════════════════════════════════════════════════════╝
  [1:Decoder]   2:Histogram   3:Benchmarks   4:History   5:Themes    ?:Help  q:Quit
────────────────────────────────────────────────────────────────────────────────
  Source: arm64_decode_insn() live .text (192 insns)  |  Basic Blocks: 37  |  Est. Cycles: 387

  IDX    HEX WORD   CLASS       RD    RN    RM    LAT   FLAGS
  ─────  ─────────  ──────────  ────  ────  ────  ────  ─────────
▸ 0000  0xB4000861  BRANCH      -     -     -      1c   BR
  0001  0xB9000020  LD/ST       X0    X1    -      4c   MEM
  0002  0x52801FE9  ALU_IMM     X9    X31   -      1c   -
  0003  0x39001429  LD/ST       X9    X1    -      4c   MEM
```

## Why I built this

When tuning hot loops on Apple Silicon or other ARM64 servers, I wanted a tiny, instant, zero-dependency tool that could decode raw AArch64 instruction words, visualize register pressure, and run real `CNTVCT_EL0` hardware-counter microbenchmarks without spinning up a full profiler suite.

## Features

| Feature | Implementation |
| --- | --- |
| **Instruction Decoder** | Pure ARM64 Assembly (`src/asm/decoder.s`) classifying `ALU_IMM`, `ALU_REG`, `BRANCH`, `LD/ST`, `SIMD/FP`, `MUL/DIV`, `SYSTEM`, `PC_REL` |
| **Stream Analyzer** | Pure ARM64 Assembly (`src/asm/stats.s`) computing histograms, basic blocks, estimated cycle cost, and X0–X30 GPR bitmasks |
| **Hardware Benchmarks** | Pure ARM64 Assembly (`src/asm/bench.s`) reading `CNTVCT_EL0` / `CNTFRQ_EL0` for 4-way ILP ALU, NEON FMLA, MUL chain, and memory bandwidth |
| **NEON Helpers** | Pure ARM64 Assembly (`src/asm/format.s`) using `cnt` / `uaddlv` popcount and branchless hex formatting |
| **Interactive TUI** | 5 live views, 4 hot-swappable color themes (`t`), undo/redo (`u`/`R`), `?` help overlay, JSON snapshot history (`s`) |
| **CLI & Automation** | `--analyze <file>`, `--bench`, `--json`, `--demo`, `--version` |

## Quick Start

Requires macOS on Apple Silicon (ARM64) with `clang` and `make`.

```bash
git clone https://github.com/liam/insnlab.git
cd insnlab
make all && make test
./build/insnlab
```

Other commands:

```bash
make demo      # Print a non-interactive snapshot of the dashboard
make bench     # Run live CNTVCT_EL0 microbenchmarks
./build/insnlab --json   # Machine-readable JSON report
```

## Benchmarks (Apple Silicon, `CNTFRQ_EL0` = 24.00 MHz)

Measured via `./build/insnlab --bench`:

| Kernel | Latency / Bandwidth | Throughput |
| --- | ---: | ---: |
| `ALU ADD` (4-way ILP unrolled) | `0.2488 ns/op` | `4.02 Gops/s` |
| `NEON FMLA v4s` (4-way unrolled) | `0.9184 ns/op` | `1.09 Gops/s` |
| `MUL` Latency Chain | `2.8246 ns/op` | `0.35 Gops/s` |
| `SEQ LDR` (64-bit sequential) | `8.37 GB/s` | `62 MB read` |

## License

Licensed under the **GNU General Public License v3.0 (GPL-3.0)** — see [LICENSE](LICENSE).
