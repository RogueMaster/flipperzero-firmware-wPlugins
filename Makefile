# Path to your Flipper Zero firmware directory
FLIPPER_FIRMWARE_PATH ?= /home/<YOUR_PATH>/flipperzero-firmware
PWD = $(shell pwd)

ifeq ($(origin CC),default)
CC = gcc
endif
CFLAGS = -Wall -Wextra -Werror -std=c11 -I.
BUILD = build

.PHONY: all help test test-bins prepare fap clean clean_firmware format format-check linter

all: test

help:
	@echo "Available commands:"
	@echo "  make test           - Build and run unit tests for the logic"
	@echo "  make test-bins      - Build the unit tests without running them"
	@echo "  make prepare        - Link this app to the Flipper firmware source"
	@echo "  make fap            - Clean firmware build and build the Flipper Zero application"
	@echo "  make format         - Run clang-format to format code"
	@echo "  make format-check   - Check formatting with clang-format (CI)"
	@echo "  make linter         - Run cppcheck to analyze code"
	@echo "  make clean          - Remove build/"
	@echo "  make clean_firmware - Remove firmware build directory"

# --- host tests ---
SRCS = logic.c
TEST_BINS = $(BUILD)/test_logic

$(BUILD)/test_logic: $(BUILD)/logic.o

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

# --- format / lint ---
FORMAT_FILES := $(shell git ls-files '*.c' '*.h' 2>/dev/null)
LINT_FILES := $(shell git ls-files '*.c' 2>/dev/null)
format:
	clang-format -i $(FORMAT_FILES)
format-check:
	clang-format --dry-run --Werror $(FORMAT_FILES)
linter:
	cppcheck --enable=all --check-level=exhaustive --error-exitcode=1 --suppress=missingIncludeSystem --suppress=unusedFunction --suppress=missingInclude $(LINT_FILES)

prepare:
	@if [ -d "$(FLIPPER_FIRMWARE_PATH)" ]; then \
		mkdir -p $(FLIPPER_FIRMWARE_PATH)/applications_user; \
		ln -sfn $(PWD) $(FLIPPER_FIRMWARE_PATH)/applications_user/sub_duplicate_finder; \
		echo "App linked to $(FLIPPER_FIRMWARE_PATH)/applications_user/sub_duplicate_finder"; \
	else \
		echo "Error: Flipper firmware path not found at $(FLIPPER_FIRMWARE_PATH)."; \
	fi

clean_firmware:
	@if [ -d "$(FLIPPER_FIRMWARE_PATH)/build" ]; then \
		echo "Cleaning firmware build directory..."; \
		rm -rf $(FLIPPER_FIRMWARE_PATH)/build; \
	fi

fap: prepare clean_firmware clean
	@if [ -d "$(FLIPPER_FIRMWARE_PATH)" ]; then \
		cd $(FLIPPER_FIRMWARE_PATH) && ./fbt fap_sub_dup_finder; \
	fi

clean:
	rm -rf $(BUILD)
