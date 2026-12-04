# HyperFocus Calc — host tests + FAP via fbt.
PROJECT_NAME = hyperfocus_calc

FAP_APPID = flipper_hyper_focus_calc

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
LDFLAGS = -lm

.PHONY: all help test test-bins prepare fap clean clean_firmware format format-check linter

all: test

help:
	@echo "Targets for $(PROJECT_NAME):"
	@echo "  make test           - Build and run unit tests (hyperfocal + sensor CoC + sensors recovery on host)"
	@echo "  make test-bins      - Build the unit tests without running them"
	@echo "  make prepare        - Symlink app into firmware applications_user"
	@echo "  make fap            - Clean firmware build + compile .fap"
	@echo "  make format         - clang-format"
	@echo "  make format-check   - clang-format dry run (CI)"
	@echo "  make linter         - cppcheck"
	@echo "  make clean          - Remove build/"
	@echo "  make clean_firmware - rm firmware build dir"

# --- host tests ---
SRCS = src/domain/sensor_data.c src/domain/hyperfocal.c src/domain/sensors_codec.c src/domain/sensors_recovery.c
TEST_BINS = $(BUILD)/test_hyperfocal $(BUILD)/test_sensors_recovery

$(BUILD)/test_hyperfocal: $(BUILD)/src/domain/sensor_data.o $(BUILD)/src/domain/hyperfocal.o
$(BUILD)/test_sensors_recovery: $(BUILD)/src/domain/sensor_data.o $(BUILD)/src/domain/sensors_codec.o $(BUILD)/src/domain/sensors_recovery.o

test: test-bins
	@for t in $(TEST_BINS); do ./$$t || exit 1; done
test-bins: $(TEST_BINS)

$(BUILD)/test_%: $(BUILD)/tests/test_%.o
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)
$(BUILD)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@
.SECONDARY:
-include $(shell find $(BUILD) -name '*.d' 2>/dev/null)

# --- format / lint ---
FORMAT_FILES := $(shell git ls-files '*.c' '*.h' 2>/dev/null)
# Firmware-only sources need the furi headers and are not host-analysed.
LINT_FILES := $(filter-out main.c src/app/hyperfocus_app.c src/persistence/sensors_store.c src/ui/calc_scene.c,$(shell git ls-files '*.c' 2>/dev/null))
format:
	clang-format -i $(FORMAT_FILES)
format-check:
	clang-format --dry-run --Werror $(FORMAT_FILES)
linter:
	cppcheck --enable=all --check-level=exhaustive --inline-suppr --error-exitcode=1 -I. \
		--suppress=missingIncludeSystem \
		--suppress=unusedFunction:src/domain/hyperfocal.c \
		--suppress=unusedFunction:src/domain/sensor_data.c \
		--suppress=redundantAssignment:tests/test_sensors_recovery.c \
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
