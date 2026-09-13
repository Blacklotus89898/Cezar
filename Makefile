# Embedded Systems C/C++ crash course — build system (run inside WSL/Linux).
#
#   make list                          list all exercises
#   make test EX=ex03_ringbuf          build + run one exercise (substring match)
#   make test EX=ex03_ringbuf T=wrap   ...only tests whose name contains "wrap"
#   make test-all                      build + run everything, print a scoreboard
#   make MODE=asan test EX=...         AddressSanitizer + UBSan
#   make MODE=tsan test EX=...         ThreadSanitizer (concurrency modules)
#   make MODE=release test EX=...      -O2, for benchmarks
#   make gdb EX=...                    run the exercise's tests under gdb
#   make valgrind EX=...               run under valgrind memcheck (use MODE=debug)
#   make lab                           build the debugging lab (module 06)
#   make clean

SHELL := /bin/bash
CC    := gcc
CXX   := g++
MODE  ?= debug
BUILD := build/$(MODE)

WARN  := -Wall -Wextra -Wshadow -Wno-unused-parameter -Wno-unused-function
BASE  := -g3 -fno-omit-frame-pointer -D_GNU_SOURCE -Icommon -pthread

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

CFLAGS   := -std=c11   $(BASE) $(WARN) $(OPT) $(SAN)
CXXFLAGS := -std=c++17 $(BASE) $(WARN) $(OPT) $(SAN)
LDFLAGS  := -pthread $(SAN)
LDLIBS   := -lrt

# An exercise is any directory under modules/ containing a test_*.c or test_*.cpp.
TEST_SRCS := $(wildcard modules/*/*/test_*.c modules/*/*/test_*.cpp)
EXERCISES := $(sort $(patsubst %/,%,$(dir $(TEST_SRCS))))

# Per-exercise rules. An optional DEPS file lists extra source files (repo-relative)
# from other exercises to link in; their directories are added to the include path.
define EX_RULES
$(1)_DEPS := $$(shell cat $(1)/DEPS 2>/dev/null)
$(1)_OWN  := $$(wildcard $(1)/*.c $(1)/*.cpp)
$(1)_OBJS := $$(patsubst %,$(BUILD)/%.o,$$($(1)_OWN) $$($(1)_DEPS))
$$(patsubst %,$(BUILD)/%.o,$$($(1)_OWN)): EXTRA_INC := $$(addprefix -I,$$(patsubst %/,%,$$(sort $$(dir $$($(1)_DEPS)))))
$(BUILD)/$(1)/run_tests: $$($(1)_OBJS)
	$$(CXX) $$(LDFLAGS) -o $$@ $$^ $$(LDLIBS)
endef
$(foreach e,$(EXERCISES),$(eval $(call EX_RULES,$(e))))

$(BUILD)/%.c.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -I$(<D) $(EXTRA_INC) -MMD -MP -c $< -o $@

$(BUILD)/%.cpp.o: %.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -I$(<D) $(EXTRA_INC) -MMD -MP -c $< -o $@

-include $(shell find $(BUILD) -name '*.d' 2>/dev/null)

# Resolve EX=<substring> to exactly one exercise directory.
ifdef EX
  SEL := $(strip $(foreach e,$(EXERCISES),$(if $(findstring $(EX),$(e)),$(e))))
endif

define need_one
  @if [ -z "$(EX)" ]; then echo "usage: make $@ EX=<exercise substring>   (see: make list)"; exit 2; fi
  @if [ -z "$(SEL)" ]; then echo "no exercise matches '$(EX)'   (see: make list)"; exit 2; fi
  @if [ "$(words $(SEL))" != "1" ]; then echo "'$(EX)' is ambiguous: $(SEL)"; exit 2; fi
endef

TSAN_ENV := TSAN_OPTIONS="halt_on_error=1 second_deadlock_stack=1"
ASAN_ENV := ASAN_OPTIONS="detect_leaks=1:abort_on_error=0" UBSAN_OPTIONS="print_stacktrace=1"

.PHONY: all list build test test-all build-all gdb valgrind lab clean
all: list

list:
	@printf '%s\n' $(EXERCISES)

build:
	$(need_one)
	@$(MAKE) --no-print-directory $(BUILD)/$(SEL)/run_tests

test: build
	$(ASAN_ENV) $(TSAN_ENV) timeout 180 ./$(BUILD)/$(SEL)/run_tests $(T)

build-all: $(foreach e,$(EXERCISES),$(BUILD)/$(e)/run_tests)

test-all:
	@python3 scripts/grade.py --mode $(MODE)

gdb: build
	gdb -q --args ./$(BUILD)/$(SEL)/run_tests $(T)

valgrind: build
	valgrind --leak-check=full --show-leak-kinds=definite --error-exitcode=99 \
	    --track-origins=yes ./$(BUILD)/$(SEL)/run_tests $(T)

# ---- Module 06: debugging lab — one binary per source file ------------------
LAB_DIR  := modules/06-debugging-lab
LAB_SRCS := $(wildcard $(LAB_DIR)/*.c $(LAB_DIR)/*.cpp)
LAB_BINS := $(patsubst $(LAB_DIR)/%,$(BUILD)/lab/%,$(basename $(LAB_SRCS)))

lab: $(LAB_BINS)
	@echo "lab binaries are in $(BUILD)/lab/"

$(BUILD)/lab/%: $(LAB_DIR)/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS) $(LDLIBS)

$(BUILD)/lab/%: $(LAB_DIR)/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -o $@ $< $(LDFLAGS) $(LDLIBS)

clean:
	rm -rf build
