PROJECT_NAME = gurpil
FAP_APPID = flipper_gurpil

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
	@echo "  make test           - Build and run host unit tests (domain logic)"
	@echo "  make test-bins      - Build the unit tests without running them"
	@echo "  make prepare        - Symlink app into firmware applications_user"
	@echo "  make fap            - Clean firmware build + compile .fap"
	@echo "  make format         - clang-format"
	@echo "  make format-check   - clang-format dry run (CI)"
	@echo "  make linter         - cppcheck"
	@echo "  make clean          - Remove build/"
	@echo "  make clean_firmware - rm firmware build dir"

# --- host tests ---
# Each tests/test_<suite>.c is its own suite with its own `main`, linked into test_gurpil_<suite>.
# Add a suite by appending its binary to TEST_BINS and listing its source objects below.
SRCS = src/domain/version_info.c src/domain/shapes.c src/domain/terrain.c src/domain/speed_ramp.c src/domain/sim.c src/domain/endless.c src/domain/record.c src/application/game.c src/ui/render_map.c
TEST_BINS = $(BUILD)/test_gurpil_smoke $(BUILD)/test_gurpil_shapes $(BUILD)/test_gurpil_terrain $(BUILD)/test_gurpil_speed_ramp $(BUILD)/test_gurpil_sim $(BUILD)/test_gurpil_endless $(BUILD)/test_gurpil_record $(BUILD)/test_gurpil_game $(BUILD)/test_gurpil_render_map

$(BUILD)/test_gurpil_smoke: $(BUILD)/src/domain/version_info.o
$(BUILD)/test_gurpil_shapes: $(BUILD)/src/domain/shapes.o
$(BUILD)/test_gurpil_terrain: $(BUILD)/src/domain/terrain.o
$(BUILD)/test_gurpil_speed_ramp: $(BUILD)/src/domain/speed_ramp.o
$(BUILD)/test_gurpil_sim: $(BUILD)/src/domain/terrain.o $(BUILD)/src/domain/shapes.o $(BUILD)/src/domain/speed_ramp.o $(BUILD)/src/domain/sim.o
$(BUILD)/test_gurpil_endless: $(BUILD)/src/domain/endless.o
$(BUILD)/test_gurpil_record: $(BUILD)/src/domain/record.o
$(BUILD)/test_gurpil_game: $(BUILD)/src/domain/terrain.o $(BUILD)/src/domain/shapes.o $(BUILD)/src/domain/speed_ramp.o $(BUILD)/src/domain/sim.o $(BUILD)/src/domain/endless.o $(BUILD)/src/application/game.o
$(BUILD)/test_gurpil_render_map: $(BUILD)/src/ui/render_map.o

test: test-bins
	@for t in $(TEST_BINS); do ./$$t || exit 1; done
test-bins: $(TEST_BINS)

$(BUILD)/test_gurpil_%: $(BUILD)/tests/test_%.o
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

# unusedFunction suppression: main.c's entry point (gurpil_app) is only called by the firmware
# loader, which cppcheck can't see from this host-analyzed source set. Every other furi-facing
# function (platform_random_seed, best_store_load/save, gurpil_render, the render_map helpers)
# now has a real caller inside this same set — src/app/gurpil_app.c wires them all into the main
# loop — so no other suppression is needed.
linter:
	cppcheck --enable=all --inline-suppr --error-exitcode=1 -I. \
		--suppress=missingIncludeSystem \
		--suppress=unusedFunction:main.c \
		$(LINT_FILES)

# --- build the .fap via the firmware tree (ufbt/fbt) ---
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
