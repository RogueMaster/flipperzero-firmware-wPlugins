# Host tests + FAP via fbt.
PROJECT_NAME = impostor_game

FAP_APPID = flipper_impostor_game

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
	@echo "  make test           - Build and run host unit tests (strings, game_rules, session, player_roster)"
	@echo "  make test-bins      - Build the unit tests without running them"
	@echo "  make prepare        - Symlink app into firmware applications_user"
	@echo "  make fap            - Clean firmware build + compile .fap"
	@echo "  make format         - clang-format"
	@echo "  make format-check   - clang-format dry run (CI)"
	@echo "  make linter         - cppcheck"
	@echo "  make clean          - Remove build/"
	@echo "  make clean_firmware - rm firmware build dir"

# --- host tests ---
SRCS = src/i18n/strings.c src/domain/game_rules.c src/domain/session.c src/domain/player_roster.c
TEST_BINS = $(BUILD)/test_strings $(BUILD)/test_game_rules $(BUILD)/test_session $(BUILD)/test_player_roster

$(BUILD)/test_strings: $(BUILD)/src/i18n/strings.o
$(BUILD)/test_game_rules: $(BUILD)/src/domain/game_rules.o
$(BUILD)/test_session: $(BUILD)/src/domain/session.o $(BUILD)/src/domain/game_rules.o
$(BUILD)/test_player_roster: $(BUILD)/src/domain/player_roster.o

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

# constParameterCallback suppression: pass_input_callback and card_input_callback are assigned to
# view_set_input_callback, whose ViewInputCallback is `bool (*)(InputEvent*, void*)`. They only read
# the event, so cppcheck asks for `const InputEvent *` — but that signature no longer matches the SDK
# typedef and the FAP build fails with -Werror=incompatible-pointer-types, so the only way to take
# the advice would be a function-pointer cast at both registrations. The advice cannot be applied;
# it is not a latent bug. Scoped to src/ui/ rather than repo-wide: the draw callbacks used to be
# reported too and are fixed, their model locals no longer carry a redundant const.
linter:
	cppcheck --enable=all --check-level=exhaustive --inline-suppr --error-exitcode=1 -I. \
		--suppress=missingIncludeSystem \
		--suppress=unusedFunction:main.c \
		--suppress=constParameterCallback:src/ui/*_view.c \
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
