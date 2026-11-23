
CC := gcc

CFLAGS := -std=c11 -O2 -Wall -Wextra -Wpedantic \
          -D_POSIX_C_SOURCE=200809L

BUILD_DIR := build

.PHONY: all test clean help

all: $(BUILD_DIR)/protocol.o

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/protocol.o: common/protocol.c common/protocol.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c common/protocol.c -o $@

$(BUILD_DIR)/test_protocol: tests/test_protocol.c $(BUILD_DIR)/protocol.o | $(BUILD_DIR)
	$(CC) $(CFLAGS) tests/test_protocol.c $(BUILD_DIR)/protocol.o -o $@

$(BUILD_DIR)/test_rules: tests/test_rules.c common/game-rules.h game/game.h common/protocol.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) tests/test_rules.c -o $@

test: $(BUILD_DIR)/test_protocol $(BUILD_DIR)/test_rules
	./$(BUILD_DIR)/test_protocol
	./$(BUILD_DIR)/test_rules

help:
	@echo "make       - compile shared protocol module"
	@echo "make test  - run common code tests"
	@echo "make clean - remove generated files"
	@echo "Server/client targets will be added later."

clean:
	rm -rf $(BUILD_DIR)
