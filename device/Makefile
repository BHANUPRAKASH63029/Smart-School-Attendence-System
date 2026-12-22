SHELL := /bin/sh

HOST_CC  ?= gcc
ARM64_CC ?= aarch64-linux-gnu-gcc
STATIC   ?= 1

SQLITE_DIR   := third_party/sqlite
SQLITE_SRC   := $(SQLITE_DIR)/sqlite3.c
SQLITE_INC   := -I$(SQLITE_DIR)
SQLITE_DEFS  := -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_THREADSAFE=1 -DSQLITE_DEFAULT_FOREIGN_KEYS=1

CFLAGS        := -std=c11 -Wall -Wextra -Werror -Wpedantic -O2 -Iinclude $(SQLITE_INC) -D_POSIX_C_SOURCE=200809L
SQLITE_CFLAGS := -O2 $(SQLITE_DEFS) -w

HOST_LDFLAGS  := -lpthread -lm
ARM64_LDFLAGS := -lpthread -lm
ifeq ($(STATIC),1)
  ARM64_LDFLAGS := -static $(ARM64_LDFLAGS)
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

APP_SRCS := $(LIB_SRCS) src/main.c

BUILD_DIR        := build
HOST_SQLITE_OBJ  := $(BUILD_DIR)/host/sqlite3.o
ARM64_SQLITE_OBJ := $(BUILD_DIR)/arm64/sqlite3.o
HOST_BIN         := $(BUILD_DIR)/host/attendance-app
ARM64_BIN        := $(BUILD_DIR)/arm64/attendance-app
TEST2_BIN        := $(BUILD_DIR)/host/test_skeleton
TEST3_BIN        := $(BUILD_DIR)/host/test_phase3
TEST4_BIN        := $(BUILD_DIR)/host/test_phase4
TEST6_BIN        := $(BUILD_DIR)/host/test_phase6

.PHONY: all host arm64 test clean check-sqlite

all: host arm64

check-sqlite:
	@if [ ! -f "$(SQLITE_SRC)" ]; then \
	  echo "ERROR: $(SQLITE_SRC) missing. Run ../scripts/fetch-sqlite.sh first." >&2; \
	  exit 1; \
	fi

host: $(HOST_BIN)
arm64: $(ARM64_BIN)

$(HOST_SQLITE_OBJ): $(SQLITE_SRC)
	@mkdir -p $(dir $@)
	$(HOST_CC) $(SQLITE_CFLAGS) -c $(SQLITE_SRC) -o $@

$(ARM64_SQLITE_OBJ): $(SQLITE_SRC)
	@mkdir -p $(dir $@)
	$(ARM64_CC) $(SQLITE_CFLAGS) -c $(SQLITE_SRC) -o $@

$(HOST_BIN): $(APP_SRCS) $(wildcard include/*.h) $(HOST_SQLITE_OBJ)
	@mkdir -p $(dir $@)
	$(HOST_CC) $(CFLAGS) $(APP_SRCS) $(HOST_SQLITE_OBJ) -o $@ $(HOST_LDFLAGS)

$(ARM64_BIN): $(APP_SRCS) $(wildcard include/*.h) $(ARM64_SQLITE_OBJ)
	@mkdir -p $(dir $@)
	$(ARM64_CC) $(CFLAGS) $(APP_SRCS) $(ARM64_SQLITE_OBJ) -o $@ $(ARM64_LDFLAGS)

$(TEST2_BIN): $(LIB_SRCS) tests/test_skeleton.c $(wildcard include/*.h) $(HOST_SQLITE_OBJ)
	@mkdir -p $(dir $@)
	$(HOST_CC) $(CFLAGS) $(LIB_SRCS) tests/test_skeleton.c $(HOST_SQLITE_OBJ) -o $@ $(HOST_LDFLAGS)

$(TEST3_BIN): $(LIB_SRCS) tests/test_phase3.c $(wildcard include/*.h) $(HOST_SQLITE_OBJ)
	@mkdir -p $(dir $@)
	$(HOST_CC) $(CFLAGS) $(LIB_SRCS) tests/test_phase3.c $(HOST_SQLITE_OBJ) -o $@ $(HOST_LDFLAGS)

$(TEST4_BIN): $(LIB_SRCS) tests/test_phase4.c $(wildcard include/*.h) $(HOST_SQLITE_OBJ)
	@mkdir -p $(dir $@)
	$(HOST_CC) $(CFLAGS) $(LIB_SRCS) tests/test_phase4.c $(HOST_SQLITE_OBJ) -o $@ $(HOST_LDFLAGS)

$(TEST6_BIN): $(LIB_SRCS) tests/test_phase6.c $(wildcard include/*.h) $(HOST_SQLITE_OBJ)
	@mkdir -p $(dir $@)
	$(HOST_CC) $(CFLAGS) $(LIB_SRCS) tests/test_phase6.c $(HOST_SQLITE_OBJ) -o $@ $(HOST_LDFLAGS)

test: $(TEST2_BIN) $(TEST3_BIN) $(TEST4_BIN) $(TEST6_BIN)
	./$(TEST2_BIN)
	./$(TEST3_BIN)
	./$(TEST4_BIN)
	./$(TEST6_BIN)

clean:
	rm -rf $(BUILD_DIR)
