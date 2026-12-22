all: gitsub build

gitsub:
	git submodule update --init --recursive

asn1:
	asn1c -S ./lib/asn1_skeletons -D ./lib/asn1 -no-gen-example -no-gen-OER -no-gen-PER -pdu=all seader.asn1
	python3 tools/compact_asn1.py

build:
	ufbt

HOST_TEST_CFLAGS = -std=c11 -Wall -Wextra -Werror -DSEADER_HOST_TEST -DTC_USER_CONFIG=\"tc_user_config.h\" -DTC_EXPECTED_CONFIG_FINGERPRINT=0xd2617a47dbfd84d7ULL -Ilib/host_tests/vendor/munit -Ilib/host_tests -Ilib/asn1 -Ilib/tiny-crypto-c/src -I.
ASN1_TEST_CFLAGS = -std=c11 -Wall -Wextra -Werror -Wno-error=unused-function -Wno-error=unused-parameter -DASN_DISABLE_PER_SUPPORT -DASN_DISABLE_OER_SUPPORT -DASN_DISABLE_XER_SUPPORT -DASN_DISABLE_RANDOM_FILL -Ilib/host_tests/vendor/munit -Ilib/host_tests -Ilib/asn1 -Ilib/asn1_skeletons -I.

test-vectors:
	python3 tools/check_test_vectors.py

test-python:
	PYTHONPATH=tools:. python3 -m unittest tools/test_seader_usb_test.py tools/test_hardware_exerciser_capture.py tools/test_monza_recovery_model.py tools/test_check_test_vectors.py tools/test_uhf_scan_sd.py

test-host: test-vectors test-uhf-scan-radio test-uhf-scan-plugin test-uhf-scan-model
	mkdir -p build/host_tests
	$(CC) $(HOST_TEST_CFLAGS) \
		lib/host_tests/vendor/munit/munit.c \
		lib/host_tests/test_main.c \
			lib/host_tests/test_board_identity.c \
			lib/host_tests/test_lrc.c \
			lib/host_tests/test_board_power_lifecycle.c \
			lib/host_tests/test_board_bringup.c \
			lib/host_tests/test_hf_read_lifecycle.c \
			lib/host_tests/test_hf_buffer_pool.c \
			lib/host_tests/test_sam_startup_ui.c \
			lib/host_tests/test_sam_key_label.c \
		lib/host_tests/test_ccid_logic.c \
		lib/host_tests/test_usb_sam_reader_logic.c \
		lib/host_tests/test_iclass_crypto.c \
		lib/host_tests/test_plugin_settings.c \
		lib/host_tests/test_usb_ccid_command_logic.c \
		lib/host_tests/test_reader_identity.c \
		lib/host_tests/test_sam_response_policy.c \
		lib/host_tests/test_uart_tx_logic.c \
		lib/host_tests/test_uart_rx_logic.c \
		lib/host_tests/test_t1_existing.c \
		lib/host_tests/test_t1_protocol.c \
		lib/host_tests/test_snmp.c \
			lib/host_tests/test_uhf_status_label.c \
			lib/host_tests/test_uhf_frame.c \
			lib/host_tests/test_uhf_logic.c \
			lib/host_tests/test_uhf_settings.c \
			lib/host_tests/test_uhf_radio_profile.c \
			lib/host_tests/test_uhf_scan_protocol.c \
			lib/host_tests/test_uhf_scan_store.c \
			lib/host_tests/test_uhf_routed.c \
			lib/host_tests/test_credential_sio_label.c \
			lib/host_tests/test_hf_read_plan.c \
			lib/host_tests/test_hf_bridge_policy.c \
			lib/host_tests/test_hf_14a_session.c \
			lib/host_tests/test_hf_sam_response_view.c \
			lib/host_tests/test_pacs_bits.c \
			lib/host_tests/test_hf_session_vectors.c \
			lib/host_tests/test_uhf_session_vectors.c \
			lib/host_tests/test_sam_session_vectors.c \
			lib/host_tests/test_wiegand_plugin.c \
			lib/host_tests/test_runtime_policy.c \
			lib/host_tests/test_resource_metrics.c \
			lib/host_tests/test_uhf_release_sequence.c \
			lib/host_tests/test_uhf_settings_change.c \
			lib/host_tests/test_hardware_exerciser_protocol.c \
			lib/host_tests/test_usb_test_protocol.c \
			lib/host_tests/test_ui_memory_policy.c \
		lib/host_tests/t1_test_stubs.c \
		lib/host_tests/bit_buffer_mock.c \
		hardware_exerciser/protocol.c \
		usb_test_protocol.c \
			lrc.c \
			board_identity.c \
			board_power_lifecycle.c \
			board_bringup_logic.c \
			sam_startup_ui.c \
			ccid_logic.c \
			uhf_settings_fal/policy.c \
			uhf_radio_profile.c \
			usb_sam_reader_logic.c \
			hf_buffer_pool.c \
			uart_tx_logic.c \
			uart_rx_logic.c \
			allocation_policy.c \
			worker_loop_policy.c \
		plugin_settings.c \
		usb_ccid_command_logic.c \
		reader_identity.c \
		sam_response_policy.c \
		credential_sio_label.c \
		picopass_sio.c \
		t_1_logic.c \
		t_1.c \
		sam_key_label.c \
		snmp_ber_view.c \
		snmp_codec.c \
		snmp_response_view.c \
			uhf_status_label.c \
			uhf_tag_config_view.c \
			snmp_probe_state.c uhf_snmp_probe.c \
			uhf_frame.c \
			uhf_scan_protocol.c \
			uhf_scan_store.c \
			uhf_logic.c \
			uhf_routed.c \
			hf_read_lifecycle.c \
			hf_bridge_policy.c \
			hf_14a_session.c \
			hf_sam_response_view.c \
			pacs_bits.c \
			seader_hf_read_plan.c \
			wiegand_logic.c \
		runtime_policy.c \
		resource_metrics.c \
		uhf_release_sequence.c \
		uhf_settings_change.c \
		ui_memory_policy.c \
		lib/loclass/optimized_cipher.c \
		lib/loclass/optimized_cipherutils.c \
		lib/loclass/optimized_elite.c \
		lib/loclass/optimized_ikeys.c \
		lib/tiny-crypto-c/src/common.c \
		lib/tiny-crypto-c/src/des_modes.c \
		lib/tiny-crypto-c/src/des_mac.c \
		lib/tiny-crypto-c/src/des_bindings.c \
		lib/tiny-crypto-c/src/des.c \
		lib/tiny-crypto-c/src/block_modes.c \
		-o build/host_tests/seader_tests
	python3 tools/run_munit_gate.py build/host_tests/seader_tests

SCAN_FILE_TEST_CFLAGS = -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -Ilib/host_tests/scan_file_mock -I.
SCAN_FILE_TEST_SOURCES = uhf_scan_store.c uhf_scan_file.c lib/host_tests/scan_file_mock/storage_posix.c lib/host_tests/test_uhf_scan_file.c
SCAN_RADIO_TEST_CFLAGS = -std=c11 -Wall -Wextra -Werror -Ilib/host_tests/scan_radio_mock -I.
SCAN_RADIO_TEST_SOURCES = uhf_scan_radio.c uhf_scan_protocol.c uhf_frame.c lib/host_tests/test_uhf_scan_radio_mock.c

test-uhf-scan-radio:
	mkdir -p build/host_tests
	$(CC) $(SCAN_RADIO_TEST_CFLAGS) $(SCAN_RADIO_TEST_SOURCES) -o build/host_tests/uhf_scan_radio_test
	build/host_tests/uhf_scan_radio_test

SCAN_PLUGIN_TEST_CFLAGS = -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror \
	-Ilib/host_tests/scan_plugin_mock -Ilib/host_tests -I.
SCAN_PLUGIN_TEST_SOURCES = uhf_scan_radio.c uhf_scan_protocol.c uhf_frame.c uhf_scan_store.c \
	uhf_scan_file.c uhf_settings_fal/policy.c lib/host_tests/scan_file_mock/storage_posix.c \
	lib/host_tests/test_uhf_scan_plugin.c

test-uhf-scan-plugin:
	mkdir -p build/host_tests
	$(CC) $(SCAN_PLUGIN_TEST_CFLAGS) $(SCAN_PLUGIN_TEST_SOURCES) -o build/host_tests/uhf_scan_plugin_test
	build/host_tests/uhf_scan_plugin_test

test-uhf-scan-plugin-sanitize:
	mkdir -p build/host_tests
	$(SANITIZER_CC) $(SCAN_PLUGIN_TEST_CFLAGS) -g -fsanitize=address,undefined \
		-fno-omit-frame-pointer $(SCAN_PLUGIN_TEST_SOURCES) -o build/host_tests/uhf_scan_plugin_sanitize
	ASAN_OPTIONS=detect_leaks=$(SANITIZER_LEAKS) UBSAN_OPTIONS=halt_on_error=1 \
		build/host_tests/uhf_scan_plugin_sanitize

test-uhf-scan-file:
	mkdir -p build/host_tests
	$(CC) $(SCAN_FILE_TEST_CFLAGS) $(SCAN_FILE_TEST_SOURCES) -o build/host_tests/uhf_scan_file_test
	build/host_tests/uhf_scan_file_test

SCAN_MODEL_TEST_SOURCES = uhf_scan_store.c uhf_scan_file.c lib/host_tests/scan_file_mock/storage_posix.c lib/host_tests/test_uhf_scan_model.c

test-uhf-scan-model:
	mkdir -p build/host_tests
	$(CC) $(SCAN_FILE_TEST_CFLAGS) -O1 $(SCAN_MODEL_TEST_SOURCES) -o build/host_tests/uhf_scan_model_test
	build/host_tests/uhf_scan_model_test

# Apple Clang lacks LeakSanitizer. Prefer upstream LLVM when installed on macOS.
SANITIZER_CC = $(CC)
SANITIZER_LEAKS = 1
ifeq ($(shell uname -s),Darwin)
LLVM_CLANG := $(firstword $(wildcard /opt/homebrew/opt/llvm/bin/clang /usr/local/opt/llvm/bin/clang))
ifneq ($(LLVM_CLANG),)
SANITIZER_CC = $(LLVM_CLANG) -isysroot "$(shell xcrun --show-sdk-path)"
else ifneq ($(findstring Apple,$(shell $(CC) --version)),)
SANITIZER_LEAKS = 0
endif
endif

test-uhf-scan-file-sanitize:
	mkdir -p build/host_tests
	$(SANITIZER_CC) $(SCAN_FILE_TEST_CFLAGS) -g -fsanitize=address,undefined \
		-fno-omit-frame-pointer $(SCAN_FILE_TEST_SOURCES) -o build/host_tests/uhf_scan_file_sanitize
	ASAN_OPTIONS=detect_leaks=$(SANITIZER_LEAKS) UBSAN_OPTIONS=halt_on_error=1 \
		build/host_tests/uhf_scan_file_sanitize

test-uhf-scan-model-sanitize:
	mkdir -p build/host_tests
	$(SANITIZER_CC) $(SCAN_FILE_TEST_CFLAGS) -O1 -g -fsanitize=address,undefined \
		-fno-omit-frame-pointer $(SCAN_MODEL_TEST_SOURCES) -o build/host_tests/uhf_scan_model_sanitize
	ASAN_OPTIONS=detect_leaks=$(SANITIZER_LEAKS) UBSAN_OPTIONS=halt_on_error=1 \
		build/host_tests/uhf_scan_model_sanitize

test-uhf-scan-radio-sanitize:
	mkdir -p build/host_tests
	$(SANITIZER_CC) $(SCAN_RADIO_TEST_CFLAGS) -g -fsanitize=address,undefined \
		-fno-omit-frame-pointer $(SCAN_RADIO_TEST_SOURCES) -o build/host_tests/uhf_scan_radio_sanitize
	ASAN_OPTIONS=detect_leaks=$(SANITIZER_LEAKS) UBSAN_OPTIONS=halt_on_error=1 \
		build/host_tests/uhf_scan_radio_sanitize

test-host-sanitize: test-sam-codec-sanitize test-uhf-scan-file-sanitize test-uhf-scan-radio-sanitize test-uhf-scan-plugin-sanitize test-uhf-scan-model-sanitize
	ASAN_OPTIONS=detect_leaks=$(SANITIZER_LEAKS) UBSAN_OPTIONS=halt_on_error=1 $(MAKE) test-host CC='$(SANITIZER_CC)' \
		HOST_TEST_CFLAGS='$(HOST_TEST_CFLAGS) -g -fsanitize=address,undefined -fno-omit-frame-pointer'

COVERAGE_SOURCES = allocation_policy.c board_bringup_logic.c board_identity.c \
	board_power_lifecycle.c \
	ccid_logic.c credential_sio_label.c hf_14a_session.c hf_bridge_policy.c \
	hf_buffer_pool.c hf_read_lifecycle.c hf_sam_response_view.c lrc.c \
	pacs_bits.c picopass_sio.c plugin_settings.c reader_identity.c \
	resource_metrics.c runtime_policy.c sam_key_label.c sam_response_policy.c \
	sam_startup_ui.c seader_hf_read_plan.c snmp_ber_view.c snmp_codec.c \
	snmp_response_view.c t_1.c t_1_logic.c uart_rx_logic.c uart_tx_logic.c \
	ui_memory_policy.c \
	uhf_frame.c uhf_logic.c uhf_release_sequence.c uhf_routed.c \
	uhf_settings_change.c \
	uhf_settings_fal/policy.c \
	uhf_radio_profile.c \
	snmp_probe_state.c uhf_snmp_probe.c uhf_status_label.c uhf_tag_config_view.c \
	usb_ccid_command_logic.c usb_sam_reader_logic.c usb_test_protocol.c \
	wiegand_logic.c worker_loop_policy.c

test-host-coverage: test-uhf-scan-file
	LLVM_PROFILE_FILE=build/host_tests/seader.profraw $(MAKE) test-host \
		CC=clang HOST_TEST_CFLAGS='$(HOST_TEST_CFLAGS) -fprofile-instr-generate -fcoverage-mapping'
	llvm-profdata merge -sparse build/host_tests/seader.profraw -o build/host_tests/seader.profdata
	llvm-cov report build/host_tests/seader_tests \
		-instr-profile=build/host_tests/seader.profdata \
		$(COVERAGE_SOURCES)
	python3 tools/check_host_coverage.py build/host_tests/seader_tests \
		build/host_tests/seader.profdata $(COVERAGE_SOURCES)

ASN1_TEST_SOURCES = \
	lib/host_tests/vendor/munit/munit.c \
	lib/host_tests/test_card_details_main.c \
	lib/host_tests/test_card_details_builder.c \
	card_details_builder.c \
	lib/asn1/CardDetails.c \
	lib/asn1/Protocol.c \
	lib/asn1/FrameProtocol.c \
	lib/asn1/RunTimerValue.c \
	lib/asn1_skeletons/OCTET_STRING.c \
	lib/asn1_skeletons/BOOLEAN.c \
	lib/asn1_skeletons/NativeInteger.c \
	lib/asn1_skeletons/NativeEnumerated.c \
	lib/asn1_skeletons/INTEGER.c \
	lib/asn1_skeletons/OPEN_TYPE.c \
	lib/asn1_skeletons/constr_CHOICE.c \
	lib/asn1_skeletons/constr_SEQUENCE.c \
	lib/asn1_skeletons/constr_TYPE.c \
	lib/asn1_skeletons/asn_application.c \
	lib/asn1_skeletons/asn_codecs_prim.c \
	lib/asn1_skeletons/ber_tlv_tag.c \
	lib/asn1_skeletons/ber_tlv_length.c \
	lib/asn1_skeletons/ber_decoder.c \
	lib/asn1_skeletons/der_encoder.c \
	lib/asn1_skeletons/constraints.c \
	lib/asn1_skeletons/asn_internal.c
ASN1_COMPACT_FLAGS = -DSEADER_COMPACT_ASN1 -DASN_DISABLE_PRINT_SUPPORT -DASN_DISABLE_COMPARE_SUPPORT

test-asn1-integration: test-sam-codec
	mkdir -p build/host_tests
	cc $(ASN1_TEST_CFLAGS) $(ASN1_TEST_SOURCES) -o build/host_tests/seader_card_details_tests
	python3 tools/run_munit_gate.py build/host_tests/seader_card_details_tests
	cc $(ASN1_TEST_CFLAGS) $(ASN1_COMPACT_FLAGS) $(subst asn1_skeletons,asn1,$(ASN1_TEST_SOURCES)) \
		-o build/host_tests/seader_compact_tests
	python3 tools/run_munit_gate.py build/host_tests/seader_compact_tests

test-sam-codec:
	mkdir -p build/host_tests
	cc -w $(ASN1_TEST_CFLAGS) sam_codec.c sam_decode.c der_writer.c snmp_ber_view.c uhf_response_codec.c \
		lib/host_tests/test_sam_codec.c lib/asn1/*.c \
		-o build/host_tests/seader_sam_codec_tests
	build/host_tests/seader_sam_codec_tests

test-sam-codec-sanitize:
	mkdir -p build/host_tests
	$(SANITIZER_CC) -w $(ASN1_TEST_CFLAGS) -DSEADER_CODEC_SANITIZE -g -fsanitize=address,undefined \
		-fno-omit-frame-pointer sam_codec.c sam_decode.c der_writer.c snmp_ber_view.c \
		uhf_response_codec.c lib/host_tests/test_sam_codec.c lib/asn1/*.c \
		-o build/host_tests/seader_sam_codec_sanitize
	ASAN_OPTIONS=detect_leaks=$(SANITIZER_LEAKS) UBSAN_OPTIONS=halt_on_error=1 \
		build/host_tests/seader_sam_codec_sanitize

test-runtime-integration:
	mkdir -p build/host_tests
	cc $(HOST_TEST_CFLAGS) \
		lib/host_tests/vendor/munit/munit.c \
		lib/host_tests/test_runtime_integration_main.c \
		lib/host_tests/test_hf_release_sequence.c \
		hf_release_sequence.c \
		-o build/host_tests/seader_runtime_integration_tests
	python3 tools/run_munit_gate.py build/host_tests/seader_runtime_integration_tests

launch:
	ufbt launch

format:
	ufbt format

clean:
	rm -rf dist
	rm -rf build/host_tests
