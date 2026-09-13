# tinyrouter build (run inside WSL/Linux).
#
#   make                    build build/$(MODE)/tinyrouter
#   make unit               build + run C unit tests (no root needed)
#   make integration        build + run pytest network tests (root: creates namespaces)
#   make check              unit + integration
#   make MODE=asan ...      AddressSanitizer + UBSan      MODE=tsan  ThreadSanitizer (M6+)
#   make lab-up / lab-down  create / delete the lab topology
#   make clean

SHELL := /bin/bash
CC    := gcc
MODE  ?= debug
BUILD := build/$(MODE)

WARN := -Wall -Wextra -Wshadow -Wno-unused-parameter -Wno-unused-function
BASE := -std=c11 -g3 -fno-omit-frame-pointer -D_GNU_SOURCE -Isrc -Icommon -pthread -MMD -MP

ifeq ($(MODE),debug)
  OPT :=
  SAN :=
else ifeq ($(MODE),asan)
  OPT := -O1
  SAN := -fsanitize=address,undefined -fno-sanitize-recover=undefined
else ifeq ($(MODE),tsan)
  OPT := -O1
  SAN := -fsanitize=thread
else ifeq ($(MODE),release)
  OPT := -O2
  SAN :=
else
  $(error MODE must be one of: debug asan tsan release)
endif

CFLAGS  := $(BASE) $(WARN) $(OPT) $(SAN)
LDFLAGS := -pthread $(SAN)

SRCS      := $(shell find src -name '*.c' | sort)
LIB_SRCS  := $(filter-out src/main.c,$(SRCS))
LIB_OBJS  := $(patsubst %.c,$(BUILD)/%.o,$(LIB_SRCS))
UNIT_SRCS := $(wildcard tests/unit/test_*.c)
UNIT_BINS := $(patsubst tests/unit/%.c,$(BUILD)/tests/%,$(UNIT_SRCS))
BIN       := $(BUILD)/tinyrouter

.PHONY: all unit integration check lab-up lab-down clean
all: $(BIN)

$(BUILD)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

$(BIN): $(BUILD)/src/main.o $(LIB_OBJS)
	$(CC) $(LDFLAGS) -o $@ $^

$(BUILD)/tests/%: $(BUILD)/tests/unit/%.o $(LIB_OBJS)
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) -o $@ $^

unit: $(UNIT_BINS)
	@rc=0; for t in $(UNIT_BINS); do echo "== $$t"; ./$$t || rc=1; done; exit $$rc

integration: $(BIN)
	TR_BIN=$(abspath $(BIN)) python3 -m pytest -q tests/integration

check: unit integration

lab-up:
	bash lab/topo.sh up

lab-down:
	bash lab/topo.sh down

clean:
	rm -rf build

-include $(shell find build -name '*.d' 2>/dev/null)
