
# ==========================================
# MALA BATTLE - Final Makefile
# ==========================================

CC = gcc
CFLAGS = -std=c11 -O2 -Wall -Wextra -Wpedantic

BUILD_DIR = build

# Server source files
SERVER_SRC = server/server.c \
             server/game_manager.c \
             server/score.c \
             common/protocol.c \
             game/malatang.c \
             game/guobaorou.c \
             game/chinese.c \
             game/complaint.c \
             game/customer_reaction.c

# Client source files
CLIENT_SRC = client/client.c \
             client/input.c \
             client/ui.c \
             common/protocol.c

# Header files
SERVER_HEADERS = $(wildcard server/*.h game/*.h common/*.h)
CLIENT_HEADERS = $(wildcard client/*.h common/*.h)

SERVER_FLAGS = -D_POSIX_C_SOURCE=200809L
CLIENT_FLAGS = -D_XOPEN_SOURCE=700 -D_XOPEN_SOURCE_EXTENDED=1

SERVER_LIBS = -pthread
CLIENT_LIBS = -pthread -lncursesw

.PHONY: all clean rebuild

# Default target
all: $(BUILD_DIR)/mala_server $(BUILD_DIR)/mala_client

# Create build directory
$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

# Build server
$(BUILD_DIR)/mala_server: $(SERVER_SRC) $(SERVER_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(SERVER_FLAGS) $(SERVER_SRC) -o $@ $(SERVER_LIBS)

# Build client
$(BUILD_DIR)/mala_client: $(CLIENT_SRC) $(CLIENT_HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(CLIENT_FLAGS) $(CLIENT_SRC) -o $@ $(CLIENT_LIBS)

# Remove executable files
clean:
	rm -f $(BUILD_DIR)/mala_server $(BUILD_DIR)/mala_client

# Full rebuild
rebuild: clean
	$(MAKE) all
