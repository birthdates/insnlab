CC      := clang
CFLAGS  := -Wall -Wextra -Werror -O2 -std=c11
ASM_SRC := src/asm/decoder.s src/asm/stats.s src/asm/bench.s src/asm/format.s
C_SRC   := src/main.c
TEST_SRC := tests/test_insnlab.c

BUILD_DIR := build
BIN       := $(BUILD_DIR)/insnlab
TEST_BIN  := $(BUILD_DIR)/test_insnlab

.PHONY: all test bench demo run clean

all: $(BIN)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BIN): $(ASM_SRC) $(C_SRC) src/insnlab.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(ASM_SRC) $(C_SRC) -o $(BIN)

$(TEST_BIN): $(ASM_SRC) $(TEST_SRC) src/insnlab.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(ASM_SRC) $(TEST_SRC) -o $(TEST_BIN)

test: $(TEST_BIN)
	./$(TEST_BIN)

bench: $(BIN)
	./$(BIN) --bench

demo: $(BIN)
	./$(BIN) --demo

run: $(BIN)
	./$(BIN)

clean:
	rm -rf $(BUILD_DIR) data/history.json
