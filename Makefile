# Host tests + FAP via fbt. Symlink under applications_user (matches apps_data path).
PROJECT_NAME = trivia_zero

FAP_APPID = flipper_trivia_zero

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

.PHONY: all help test test-bins prepare fap clean clean_firmware format format-check linter pack py-install py-test py-lint py-format py-typecheck

all: test

help:
	@echo "Targets for $(PROJECT_NAME):"
	@echo "  make test           - Build and run host unit tests"
	@echo "  make test-bins      - Build the unit tests without running them"
	@echo "  make prepare        - Symlink app into firmware applications_user"
	@echo "  make fap            - Clean firmware build + compile .fap"
	@echo "  make format         - clang-format"
	@echo "  make format-check   - clang-format dry run (CI)"
	@echo "  make linter         - cppcheck"
	@echo "  make py-install     - uv sync the Python pipeline deps (in tools/.venv)"
	@echo "  make py-test        - pytest the Python pipeline"
	@echo "  make py-lint        - ruff check the Python pipeline"
	@echo "  make py-format      - ruff format the Python pipeline"
	@echo "  make py-typecheck   - mypy --strict the Python pipeline"
	@echo "  make pack           - rerun the pipeline (only TZ_TRANSLATOR=anthropic rewrites the committed pack)"
	@echo "  make clean          - Remove build/"
	@echo "  make clean_firmware - rm firmware build dir"

# --- host tests ---
SRCS = src/domain/category.c src/domain/anti_repeat.c src/domain/history_buffer.c src/domain/question_pool.c src/i18n/strings.c src/infrastructure/settings_storage.c src/infrastructure/pack_reader.c src/ui/question_view.c
TEST_BINS = $(BUILD)/test_version $(BUILD)/test_category $(BUILD)/test_anti_repeat $(BUILD)/test_history_buffer $(BUILD)/test_question_pool $(BUILD)/test_strings $(BUILD)/test_settings_storage $(BUILD)/test_pack_reader $(BUILD)/test_pack_integration $(BUILD)/test_pack_corrupt $(BUILD)/test_question_view_layout

$(BUILD)/test_category: $(BUILD)/src/domain/category.o
$(BUILD)/test_anti_repeat: $(BUILD)/src/domain/anti_repeat.o
$(BUILD)/test_history_buffer: $(BUILD)/src/domain/history_buffer.o
$(BUILD)/test_question_pool: $(BUILD)/src/domain/question_pool.o $(BUILD)/src/domain/anti_repeat.o
$(BUILD)/test_strings: $(BUILD)/src/i18n/strings.o
$(BUILD)/test_settings_storage: $(BUILD)/src/infrastructure/settings_storage.o
$(BUILD)/test_pack_reader: $(BUILD)/src/infrastructure/pack_reader.o $(BUILD)/tests/embedded_pack_stub.o
$(BUILD)/test_pack_integration: $(BUILD)/src/infrastructure/pack_reader.o $(BUILD)/tests/embedded_pack_stub.o
$(BUILD)/test_pack_corrupt: $(BUILD)/src/infrastructure/pack_reader.o $(BUILD)/tests/embedded_pack_stub_corrupt.o
$(BUILD)/test_question_view_layout: $(BUILD)/src/ui/question_view.o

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
LINT_FILES := $(filter-out src/data/embedded_pack_en.c src/data/embedded_pack_es.c,$(shell git ls-files '*.c' 2>/dev/null))
format:
	clang-format -i $(FORMAT_FILES)
format-check:
	clang-format --dry-run --Werror $(FORMAT_FILES)
linter:
	cppcheck --enable=all --check-level=exhaustive --inline-suppr --error-exitcode=1 -I. \
		--suppress=missingIncludeSystem \
		--suppress=unusedFunction:main.c \
		--suppress=unusedFunction:src/platform/random_port.c \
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

UV = cd tools && uv run

py-install:
	cd tools && uv sync --all-groups

py-test: py-install
	$(UV) pytest

py-lint: py-install
	$(UV) ruff check .

py-format: py-install
	$(UV) ruff format .

py-typecheck: py-install
	$(UV) mypy --strict trivia_pack

pack: py-install
	$(UV) python build_pack.py
