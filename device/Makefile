SHELL := /bin/sh

HOST_CC  ?= gcc
ARM64_CC ?= aarch64-linux-gnu-gcc
STATIC   ?= 1

CFLAGS := -std=c11 -Wall -Wextra -Werror -Wpedantic -O2 -Iinclude -D_POSIX_C_SOURCE=200809L
ARM64_LDFLAGS :=
ifeq ($(STATIC),1)
  ARM64_LDFLAGS += -static
endif

LIB_SRCS := \
  src/log.c \
  src/config.c \
  src/time_manager.c \
  src/storage_sqlite.c \
  src/student_manager.c \
  src/recognition_adapter.c \
  src/attendance_manager.c \
  src/sync_manager.c

APP_SRCS  := $(LIB_SRCS) src/main.c
TEST_SRCS := $(LIB_SRCS) tests/test_skeleton.c

BUILD_DIR  := build
HOST_BIN   := $(BUILD_DIR)/host/attendance-app
ARM64_BIN  := $(BUILD_DIR)/arm64/attendance-app
TEST_BIN   := $(BUILD_DIR)/host/test_skeleton

.PHONY: all host arm64 test clean

all: host arm64

host: $(HOST_BIN)

arm64: $(ARM64_BIN)

$(HOST_BIN): $(APP_SRCS) $(wildcard include/*.h)
	@mkdir -p $(dir $@)
	$(HOST_CC) $(CFLAGS) $(APP_SRCS) -o $@

$(ARM64_BIN): $(APP_SRCS) $(wildcard include/*.h)
	@mkdir -p $(dir $@)
	$(ARM64_CC) $(CFLAGS) $(ARM64_LDFLAGS) $(APP_SRCS) -o $@

$(TEST_BIN): $(TEST_SRCS) $(wildcard include/*.h)
	@mkdir -p $(dir $@)
	$(HOST_CC) $(CFLAGS) $(TEST_SRCS) -o $@

test: $(TEST_BIN)
	./$(TEST_BIN)

clean:
	rm -rf $(BUILD_DIR)
