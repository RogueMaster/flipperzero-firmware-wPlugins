CC ?= cc
CFLAGS ?= -O2 -g -Wall -Wextra -Wno-unused-parameter -std=c11 -D_DEFAULT_SOURCE
CORE := ../app/core/dstar.c ../app/core/dstar_rx.c ../app/core/dstar_tx.c ../app/core/cdr.c ../app/core/mmdvm.c ../app/core/setup.c ../app/core/cw.c
OUT := out

all: $(OUT)/test_core $(OUT)/fixture_rx $(OUT)/gfsk_tx $(OUT)/vmodem $(OUT)/runs_rx

$(OUT):
	mkdir -p $(OUT)

$(OUT)/test_core: tests/test_core.c $(CORE) | $(OUT)
	$(CC) $(CFLAGS) -o $@ $^ -lm

$(OUT)/fixture_rx: sim/fixture_rx.c sim/cc1101_sim.c $(CORE) | $(OUT)
	$(CC) $(CFLAGS) -o $@ $^ -lm

$(OUT)/gfsk_tx: sim/gfsk_tx.c $(CORE) | $(OUT)
	$(CC) $(CFLAGS) -o $@ $^ -lm

$(OUT)/vmodem: sim/vmodem.c sim/cc1101_sim.c $(CORE) | $(OUT)
	$(CC) $(CFLAGS) -o $@ $^ -lm -lutil

$(OUT)/runs_rx: sim/runs_rx.c ../app/core/cdr.c ../app/core/dstar.c ../app/core/dstar_rx.c | $(OUT)
	$(CC) $(CFLAGS) -o $@ $^ -lm

test: $(OUT)/test_core
	./$(OUT)/test_core

clean:
	rm -rf $(OUT)

.PHONY: all test clean
