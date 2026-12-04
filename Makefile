# Host tests + FAP via fbt. Symlink under applications_user (matches apps_data path).
PROJECT_NAME = avocado_zero

FAP_APPID = flipper_avocado_zero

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

.PHONY: all help test test-bins prepare fap clean clean_firmware format format-check linter

all: test

help:
	@echo "Targets for $(PROJECT_NAME):"
	@echo "  make test           - Build and run unit tests (domain rules on host)"
	@echo "  make test-bins      - Build the unit tests without running them"
	@echo "  make prepare        - Symlink app into firmware applications_user"
	@echo "  make fap            - Clean firmware build + compile .fap"
	@echo "  make format         - clang-format"
	@echo "  make format-check   - clang-format dry run (CI)"
	@echo "  make linter         - cppcheck"
	@echo "  make clean          - Remove build/"
	@echo "  make clean_firmware - rm firmware build dir"

# --- host tests ---
SRCS = src/domain/avocado_rules.c src/domain/avocado_store_status.c
TEST_BINS = $(BUILD)/test_avocado_rules $(BUILD)/test_avocado_store_status

$(BUILD)/test_avocado_rules: $(BUILD)/src/domain/avocado_rules.o
$(BUILD)/test_avocado_store_status: $(BUILD)/src/domain/avocado_store_status.o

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
	cppcheck --enable=all --inline-suppr --error-exitcode=1 --check-level=exhaustive -I. \
		--suppress=missingIncludeSystem \
		--suppress=unusedFunction:main.c \
		$(LINT_FILES)

prepare:
	@if [ -d "$(FLIPPER_FIRMWARE_PATH)" ]; then \
		mkdir -p $(FLIPPER_FIRMWARE_PATH)/applications_user; \
		ln -sfn $(PWD) $(FLIPPER_FIRMWARE_PATH)/applications_user/$(PROJECT_NAME); \
		echo "Linked to $(FLIPPER_FIRMWARE_PATH)/applications_user/$(PROJECT_NAME)"; \
	else \
		echo "Firmware not found at $(FLIPPER_FIRMWARE_PATH)"; \
	fi

clean_firmware:
	@if [ -d "$(FLIPPER_FIRMWARE_PATH)/build" ]; then \
		rm -rf $(FLIPPER_FIRMWARE_PATH)/build; \
	fi

fap: prepare clean_firmware clean
	@if [ -d "$(FLIPPER_FIRMWARE_PATH)" ]; then \
		cd $(FLIPPER_FIRMWARE_PATH) && ./fbt fap_$(FAP_APPID); \
	fi

clean:
	rm -rf $(BUILD)
