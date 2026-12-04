PROJECT_NAME = flipper_tutu
FAP_APPID = flipper_tutu

# Local override: create a gitignored `local.mk` with your real path, e.g.
#   FLIPPER_FIRMWARE_PATH = /home/you/flipperzero-firmware
# The committed default below is a placeholder on purpose — never commit a real path.
-include local.mk
FLIPPER_FIRMWARE_PATH ?= <Path>/flipperzero-firmware
PWD = $(shell pwd)

ifeq ($(origin CC),default)
CC = gcc
endif
CFLAGS = -Wall -Wextra -Werror -std=c11 -I.
BUILD = build

.PHONY: all help test test-bins prepare fap clean clean_firmware format format-check linter levels
all: test

# --- host tests ---
SRCS = src/domain/board.c src/persistence/progress.c src/data/levels.c
TEST_BINS = $(BUILD)/test_board $(BUILD)/test_progress $(BUILD)/test_levels_data

$(BUILD)/test_board: $(BUILD)/src/domain/board.o
$(BUILD)/test_progress: $(BUILD)/src/persistence/progress.o
$(BUILD)/test_levels_data: $(BUILD)/src/data/levels.o $(BUILD)/src/domain/board.o

test: test-bins
	@for t in $(TEST_BINS); do ./$$t || exit 1; done
test-bins: $(TEST_BINS)

$(BUILD)/test_%: $(BUILD)/tests/test_%.o
	$(CC) $(CFLAGS) -o $@ $^
$(BUILD)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@
.SECONDARY:
-include $(shell find $(BUILD) -name '*.d' 2>/dev/null)

# --- regenerate embedded bank from committed tools/levels.json ---
levels:
	node tools/gen-levels-header.mjs

# --- format / lint ---
FORMAT_FILES := $(shell git ls-files '*.c' '*.h' 2>/dev/null | grep -v 'levels_data\.h')
LINT_FILES := $(shell git ls-files '*.c' 2>/dev/null)
format:
	clang-format -i $(FORMAT_FILES)
format-check:
	clang-format --dry-run --Werror $(FORMAT_FILES)
linter:
	cppcheck --enable=all --inline-suppr --error-exitcode=1 -I. \
	  --suppress=missingIncludeSystem \
	  --suppress=unusedFunction:main.c \
	  $(LINT_FILES)
	node tools/gen-levels-header.mjs
	git diff --exit-code src/data/levels_data.h

# --- build the .fap ---
prepare:
	@if [ -d "$(FLIPPER_FIRMWARE_PATH)" ]; then \
		mkdir -p $(FLIPPER_FIRMWARE_PATH)/applications_user; \
		ln -sfn $(PWD) $(FLIPPER_FIRMWARE_PATH)/applications_user/$(PROJECT_NAME); \
	fi
clean_firmware:
	@[ -d "$(FLIPPER_FIRMWARE_PATH)/build" ] && rm -rf $(FLIPPER_FIRMWARE_PATH)/build || true
fap: prepare clean_firmware clean
	@cd $(FLIPPER_FIRMWARE_PATH) && ./fbt fap_$(FAP_APPID)
clean:
	rm -rf $(BUILD)
