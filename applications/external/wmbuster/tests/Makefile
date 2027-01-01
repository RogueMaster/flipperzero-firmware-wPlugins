# Host-side tests. Run with `make -C tests`.
CC      ?= cc
CFLAGS  ?= -O2 -Wall -Wextra -std=c11 -I../src
SRC      = test_link.c \
           ../src/protocol/wmbus_link.c \
           ../src/protocol/wmbus_manuf.c \
           ../src/protocol/wmbus_medium.c

test_link: $(SRC)
	$(CC) $(CFLAGS) $(SRC) -o $@

IZAR_SRC = test_izar.c \
           ../src/drivers/europe/diehl/izar.c \
           ../src/drivers/europe/diehl/diehl.c \
           ../src/drivers/europe/apator/apator_na1.c \
           ../src/drivers/europe/misc/misc.c \
           ../src/drivers/engine/driver.c \
           ../src/protocol/wmbus_link.c \
           ../src/protocol/wmbus_manuf.c \
           ../src/protocol/wmbus_medium.c \
           ../src/protocol/wmbus_app_layer.c

test_izar: $(IZAR_SRC)
	$(CC) $(CFLAGS) $(IZAR_SRC) -o $@

APATOR_HCA_SRC = test_apator_hca.c \
           ../src/drivers/europe/apator/apator.c \
           ../src/drivers/engine/driver.c \
           ../src/protocol/wmbus_link.c \
           ../src/protocol/wmbus_manuf.c \
           ../src/protocol/wmbus_medium.c \
           ../src/protocol/wmbus_app_layer.c

test_apator_hca: $(APATOR_HCA_SRC)
	$(CC) $(CFLAGS) $(APATOR_HCA_SRC) -o $@

APATOR_WATER_SRC = test_apator_water.c \
               ../src/app/telegram.c \
               ../src/app/text_rows.c \
               ../src/drivers/engine/driver.c \
               ../src/drivers/engine/oms_split.c \
               ../src/drivers/engine/registry.c \
               $(wildcard ../src/drivers/europe/*/*.c) \
               $(wildcard ../src/protocol/*.c)

test_apator_water: $(APATOR_WATER_SRC)
	$(CC) $(CFLAGS) $(APATOR_WATER_SRC) -o $@

PORTS_SRC = test_ports.c \
            ../src/drivers/europe/addgrup/wmp.c \
            ../src/drivers/europe/bmeters/hydrodigit.c \
            ../src/drivers/europe/bmeters/hydroclima_v34.c \
            ../src/drivers/europe/engelmann/hydroclima.c \
            ../src/drivers/europe/sontex/rfmtx1.c \
            ../src/drivers/europe/zenner/zenner0b.c \
            ../src/drivers/europe/techem/mkradio3a.c \
            ../src/drivers/europe/misc/gwfwater.c \
            ../src/drivers/europe/misc/bfw240radio.c \
            ../src/drivers/europe/misc/misc.c \
            ../src/drivers/europe/sontex/sontex.c \
            ../src/drivers/europe/sensors/sensors.c \
            ../src/drivers/europe/qundis/hca_compact.c \
            ../src/drivers/europe/qundis/qundis_walkby.c \
            ../src/drivers/europe/qundis/qundis_walkby_crypt.c \
            ../src/drivers/engine/driver.c \
            ../src/drivers/engine/oms_split.c \
            ../src/protocol/wmbus_link.c \
            ../src/protocol/wmbus_aes.c \
            ../src/protocol/wmbus_manuf.c \
            ../src/protocol/wmbus_medium.c \
            ../src/protocol/wmbus_app_layer.c

test_ports: $(PORTS_SRC)
	$(CC) $(CFLAGS) $(PORTS_SRC) -o $@

AES_SRC = test_aes.c \
          ../src/protocol/wmbus_aes.c

CRC_SRC = test_crc.c \
          ../src/protocol/wmbus_crc.c

test_crc: $(CRC_SRC)
	$(CC) $(CFLAGS) $(CRC_SRC) -o $@

test_aes: $(AES_SRC)
	$(CC) $(CFLAGS) $(AES_SRC) -o $@

KAMSTRUP_SRC = test_kamstrup.c \
               ../src/drivers/europe/kamstrup/multical21.c \
               ../src/protocol/wmbus_compact.c \
               ../src/drivers/engine/driver.c \
               ../src/protocol/wmbus_link.c \
               ../src/protocol/wmbus_ell.c \
               ../src/protocol/wmbus_aes.c \
               ../src/protocol/wmbus_crc.c \
               ../src/protocol/wmbus_manuf.c \
               ../src/protocol/wmbus_medium.c \
               ../src/protocol/wmbus_app_layer.c

test_kamstrup: $(KAMSTRUP_SRC)
	$(CC) $(CFLAGS) $(KAMSTRUP_SRC) -o $@

TECHEM_SRC = test_techem.c \
             ../src/drivers/europe/techem/_compact.c \
             ../src/drivers/europe/techem/fhkv_hca.c \
             ../src/drivers/europe/techem/mkradio_water.c \
             ../src/drivers/europe/techem/fmradio4.c \
             ../src/drivers/europe/techem/compact5_heat.c \
             ../src/drivers/europe/techem/vario_heat.c \
             ../src/drivers/europe/techem/smoke.c \
             ../src/drivers/europe/techem/tsd2.c \
             ../src/drivers/europe/techem/mkradio3a.c \
             ../src/drivers/engine/driver.c \
             ../src/protocol/wmbus_link.c \
             ../src/protocol/wmbus_manuf.c \
             ../src/protocol/wmbus_medium.c \
             ../src/protocol/wmbus_app_layer.c

test_techem: $(TECHEM_SRC)
	$(CC) $(CFLAGS) $(TECHEM_SRC) -o $@

RSSI_HIST_SRC = test_rssi_hist.c \
                ../src/app/rssi_hist.c

test_rssi_hist: $(RSSI_HIST_SRC)
	$(CC) $(CFLAGS) $(RSSI_HIST_SRC) -o $@

SETTINGS_SRC = test_settings.c \
               ../src/app/settings.c

test_settings: $(SETTINGS_SRC)
	$(CC) $(CFLAGS) $(SETTINGS_SRC) -o $@

FAV_SRC = test_favourites.c \
          ../src/app/favourites.c \
          ../src/app/meter_order.c \
          ../src/protocol/wmbus_manuf.c

test_favourites: $(FAV_SRC)
	$(CC) $(CFLAGS) $(FAV_SRC) -o $@

METERS_STORE_SRC = test_meters_store.c \
                   ../src/app/meters_store.c \
                   ../src/app/meter_data.c \
                   ../src/app/rssi_hist.c \
                   ../src/app/meter_interval.c \
                   ../src/protocol/wmbus_manuf.c \
                   ../src/protocol/wmbus_medium.c

test_meters_store: $(METERS_STORE_SRC)
	$(CC) $(CFLAGS) $(METERS_STORE_SRC) -o $@

METERS_MERGE_SRC = test_meters_merge.c \
                   ../src/app/meters_merge.c \
                   ../src/app/meters_store.c \
                   ../src/app/meter_table.c \
                   ../src/app/meter_type.c \
                   ../src/app/water_history.c \
                   ../src/app/meter_data.c \
                   ../src/app/favourites.c \
                   ../src/protocol/wmbus_manuf.c \
                   ../src/protocol/wmbus_medium.c

test_meters_merge: $(METERS_MERGE_SRC)
	$(CC) $(CFLAGS) $(METERS_MERGE_SRC) -o $@

METER_KINDS_SRC = test_meter_kinds.c \
                  ../src/app/meter_kinds.c \
                  ../src/app/meter_interval.c

test_meter_kinds: $(METER_KINDS_SRC)
	$(CC) $(CFLAGS) $(METER_KINDS_SRC) -o $@

METER_INTERVAL_SRC = test_meter_interval.c \
                     ../src/app/meter_interval.c

test_meter_interval: $(METER_INTERVAL_SRC)
	$(CC) $(CFLAGS) $(METER_INTERVAL_SRC) -o $@

TPL_CRYPTO_SRC = test_tpl_crypto.c \
                 ../src/protocol/wmbus_tpl_crypto.c \
                 ../src/protocol/wmbus_aes.c \
                 ../src/protocol/wmbus_link.c \
                 ../src/protocol/wmbus_manuf.c \
                 ../src/protocol/wmbus_medium.c

test_tpl_crypto: $(TPL_CRYPTO_SRC)
	$(CC) $(CFLAGS) $(TPL_CRYPTO_SRC) -o $@

COMPACT_SRC = test_compact.c \
              ../src/protocol/wmbus_compact.c \
              ../src/protocol/wmbus_crc.c \
              ../src/protocol/wmbus_tpl_crypto.c \
              ../src/protocol/wmbus_aes.c \
              ../src/protocol/wmbus_link.c \
              ../src/protocol/wmbus_manuf.c \
              ../src/protocol/wmbus_medium.c \
              ../src/protocol/wmbus_app_layer.c

test_compact: $(COMPACT_SRC)
	$(CC) $(CFLAGS) $(COMPACT_SRC) -o $@

KEY_LINE_SRC = test_key_line.c \
               ../src/app/key_line.c \
               ../src/protocol/wmbus_manuf.c

test_key_line: $(KEY_LINE_SRC)
	$(CC) $(CFLAGS) $(KEY_LINE_SRC) -o $@

REGISTRY_SRC = test_registry.c \
               ../src/drivers/engine/driver.c \
               ../src/drivers/engine/oms_split.c \
               ../src/drivers/engine/registry.c \
               $(wildcard ../src/drivers/europe/*/*.c) \
               ../src/protocol/wmbus_link.c \
               ../src/protocol/wmbus_ell.c \
               ../src/protocol/wmbus_aes.c \
               ../src/protocol/wmbus_crc.c \
               ../src/protocol/wmbus_manuf.c \
               ../src/protocol/wmbus_medium.c \
               ../src/protocol/wmbus_app_layer.c

test_registry: $(REGISTRY_SRC)
	$(CC) $(CFLAGS) $(REGISTRY_SRC) -o $@

PACKS_SRC = test_packs.c \
            ../src/drivers/packs/route.c \
            ../src/drivers/engine/driver.c \
            ../src/drivers/engine/oms_split.c \
            $(wildcard ../src/drivers/europe/*/*.c) \
            ../src/protocol/wmbus_link.c \
            ../src/protocol/wmbus_aes.c \
            ../src/protocol/wmbus_crc.c \
            ../src/protocol/wmbus_manuf.c \
            ../src/protocol/wmbus_medium.c \
            ../src/protocol/wmbus_app_layer.c

test_packs: $(PACKS_SRC)
	$(CC) $(CFLAGS) $(PACKS_SRC) -o $@

APP_LAYER_SRC = test_app_layer.c \
                ../src/protocol/wmbus_app_layer.c \
                ../src/drivers/engine/oms_split.c

test_app_layer: $(APP_LAYER_SRC)
	$(CC) $(CFLAGS) $(APP_LAYER_SRC) -o $@

SLICER_SRC = test_slicer.c \
             ../src/radio/wmbus_slicer.c \
             ../src/protocol/wmbus_3of6.c \
             ../src/protocol/wmbus_manchester.c \
             ../src/protocol/wmbus_crc.c

test_slicer: $(SLICER_SRC)
	$(CC) $(CFLAGS) $(SLICER_SRC) -o $@

PRESETS_SRC = test_presets.c

test_presets: $(PRESETS_SRC)
	$(CC) $(CFLAGS) $(PRESETS_SRC) -lm -o $@

LOG_BUF_SRC = test_log_buf.c \
              ../src/app/log_buf.c

test_log_buf: $(LOG_BUF_SRC)
	$(CC) $(CFLAGS) $(LOG_BUF_SRC) -o $@

TELEGRAM_SRC = test_telegram.c \
               ../src/app/telegram.c \
               ../src/app/text_rows.c \
               ../src/app/meter_data.c \
               ../src/app/meters_store.c \
               ../src/ui/status_rows.c \
               ../src/drivers/engine/driver.c \
               ../src/drivers/engine/oms_split.c \
               ../src/drivers/engine/registry.c \
               $(wildcard ../src/drivers/europe/*/*.c) \
               $(wildcard ../src/protocol/*.c)

test_telegram: $(TELEGRAM_SRC)
	$(CC) $(CFLAGS) $(TELEGRAM_SRC) -o $@

METER_TABLE_SRC = test_meter_table.c \
                  ../src/app/meter_type.c \
                  ../src/app/water_history.c \
                  ../src/app/meter_data.c \
                  ../src/app/favourites.c \
                  ../src/protocol/wmbus_manuf.c

SCAN_SCROLL_SRC = test_scan_scroll.c \
                  ../src/ui/scan_scroll.c

test_scan_scroll: $(SCAN_SCROLL_SRC)
	$(CC) $(CFLAGS) $(SCAN_SCROLL_SRC) -o $@

ROW_LAYOUT_SRC = test_row_layout.c \
                 ../src/ui/row_layout.c

test_row_layout: $(ROW_LAYOUT_SRC)
	$(CC) $(CFLAGS) $(ROW_LAYOUT_SRC) -o $@

# meter_table.c is included by the test, which counts its allocations.
test_meter_table: $(METER_TABLE_SRC) ../src/app/meter_table.c
	$(CC) $(CFLAGS) $(METER_TABLE_SRC) -o $@

METERS_SWAP_SRC = test_meters_swap.c \
                  ../src/app/meters_swap.c \
                  ../src/app/meters_merge.c \
                  ../src/app/meters_store.c \
                  ../src/app/meter_table.c \
                  ../src/app/meter_type.c \
                  ../src/app/water_history.c \
                  ../src/app/meter_data.c \
                  ../src/app/favourites.c \
                  ../src/protocol/wmbus_manuf.c \
                  ../src/protocol/wmbus_medium.c

# fake/ holds the storage API of the firmware, on a card that can fail.
test_meters_swap: $(METERS_SWAP_SRC)
	$(CC) $(CFLAGS) -Ifake $(METERS_SWAP_SRC) -o $@

WATER_HISTORY_SRC = test_water_history.c \
                    ../src/app/history_queue.c \
                    ../src/app/water_history.c \
                    ../src/app/water_history_file.c \
                    ../src/protocol/wmbus_manuf.c

test_water_history: $(WATER_HISTORY_SRC)
	$(CC) $(CFLAGS) -Ifake $(WATER_HISTORY_SRC) -o $@

WATER_LITRES_SRC = test_water_litres.c \
                   ../src/app/telegram.c \
                   ../src/drivers/engine/driver.c \
                   ../src/drivers/engine/oms_split.c \
                   ../src/drivers/engine/registry.c \
                   $(wildcard ../src/drivers/europe/*/*.c) \
                   $(wildcard ../src/protocol/*.c)

test_water_litres: $(WATER_LITRES_SRC)
	$(CC) $(CFLAGS) $(WATER_LITRES_SRC) -o $@

QUNDIS_SRC = test_qundis.c \
             ../src/drivers/europe/qundis/hca_compact.c \
             ../src/drivers/europe/qundis/qundis_water_heat.c \
             ../src/drivers/europe/qundis/qundis_walkby.c \
             ../src/drivers/europe/qundis/qundis_walkby_crypt.c \
             ../src/drivers/engine/driver.c \
             ../src/drivers/engine/oms_split.c \
             ../src/protocol/wmbus_link.c \
             ../src/protocol/wmbus_aes.c \
             ../src/protocol/wmbus_manuf.c \
             ../src/protocol/wmbus_medium.c \
             ../src/protocol/wmbus_app_layer.c

test_qundis: $(QUNDIS_SRC)
	$(CC) $(CFLAGS) $(QUNDIS_SRC) -o $@

# Every test_*.c here is a test binary with a rule above.
TESTS   := $(sort $(patsubst %.c,%,$(wildcard test_*.c)))
HEADERS := $(sort $(shell find ../src . -name '*.h'))

# A changed header rebuilds every test. The recipes name their sources instead
# of $^, so headers stay off the compiler command line.
$(TESTS): $(HEADERS)

check: $(TESTS)
	@set -e; for t in $(TESTS); do echo "./$$t"; "./$$t"; done
	@if command -v python3 >/dev/null; then CC="$(CC)" python3 -B ../scripts/check_packs.py; \
	else echo "packs: skipped (needs python3)"; fi
	@if [ -f ../scripts/hooks/test_guard_bash.py ] && command -v python3 >/dev/null && command -v jq >/dev/null; then \
		python3 -B ../scripts/hooks/test_guard_bash.py; \
	else echo "guard: skipped (needs scripts/, python3 and jq)"; fi

# scripts/flipper against a fake Flipper. Needs .ufbt/, takes about 25 s.
check-flipper:
	../.ufbt/toolchain/current/bin/python3 -B ../scripts/test_flipper.py

clean:
	rm -f $(TESTS)

.PHONY: check check-flipper clean
