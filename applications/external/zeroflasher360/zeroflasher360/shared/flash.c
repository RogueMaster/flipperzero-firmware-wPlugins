/* SPDX-License-Identifier: GPL-2.0-only */
/* Compile the workspace's GPIO and verified image primitives into the FAP. */
#include <furi.h>
#include "../zf_transport.h"
#include "../zf_host.h"
#include "../zf_protocol.h"
static bool zf_io_check(NandBus* bus) {
    if(zf_transport_ok()) return true;
    bus->status = NAND_BUS_ERROR_TIMEOUT;
    nand_bus_close(bus);
    return false;
}
#define NAND_BUS_CUSTOM_IO              1
#define NAND_BUS_IO_BEGIN()             zf_transport_begin()
#define NAND_BUS_IO_END()               zf_transport_end()
#define NAND_BUS_IO_MATCH(config)       zf_transport_match(config)
#define NAND_BUS_IO_FAIL()              zf_transport_invalidate()
#define NAND_BUS_IO_CHECK(bus)          zf_io_check(bus)
#define NAND_BUS_IO_CAN_WRITE(bus)      zf_transport_write_allowed((bus)->config)
#define NAND_BUS_POLL_DELAY()           zf_transport_poll()
#define NAND_BUS_WRITE_DATA(nand, data) zf_transport_write_page((nand), (data))
#define NAND_BUS_READ_DATA(nand, data)  zf_transport_read_page((nand), (data))
#define pin_mosi                        zf_pin_mosi
#define pin_miso                        zf_pin_miso
#define pin_clk                         zf_pin_clk
#define pin_ss                          zf_pin_ss
#define pin_dbg                         zf_pin_dbg
#define pin_reset                       zf_pin_reset
#define output                          zf_transport_output
#define delay_half                      zf_transport_delay
#define read_reg                        zf_transport_read
#define write_reg                       zf_transport_write
#include "../../app/nand_bus.c"
#undef output
#ifndef ZF_BUS_TEST
#include "../../app/nand_image.c"
#include "sha256.inc"
#define NAND_PUBLISH_BUFFER_BYTES 16384
#include "../../app/nand_publish.c"
#undef NAND_PUBLISH_BUFFER_BYTES
#include "../../app/nand_backup.c"
#include "../../app/nand_write_record.c"
#include "../../app/nand_notice.c"
#endif
#define output zf_transport_output

bool zf_emmc_card_info(NandBus* bus, uint8_t registers[544]) {
    if(!bus->active || !bus->emmc) return false;

    /* v4.2 xbox_emmc_read_cid_csd: CMD9 and CMD10 with RCA FFFF, then
       four little-endian response registers in controller order. */
    for(unsigned command = 9; command <= 10; ++command) {
        emmc_execute(0, 0, 0xFFFF0000u, (command << 24) | 0x00010000u);
        if(!emmc_wait(bus, 1, 100)) return false;
        for(uint8_t offset = 0x10; offset < 0x20; offset += 4) {
            uint32_t word = read_reg(offset);
            memcpy(registers, &word, sizeof(word));
            registers += sizeof(word);
        }
    }

    /* CMD8 reads EXT_CSD from the selected card without issuing CMD16. */
    emmc_execute(0, 0, 0xFFFF0000u, 0x071A0000u);
    if(!emmc_wait(bus, 1, 100)) return false;
    emmc_execute(1, 512, 0, 0x083A0010u);
    if(!emmc_wait(bus, 0x21, 1500)) return false;
    for(unsigned i = 0; i < 128; ++i) {
        uint32_t word = read_reg(MmcBuffer);
        memcpy(registers, &word, sizeof(word));
        registers += sizeof(word);
    }
    return emmc_deselect(bus);
}

uint32_t zf_bus_clock(uint32_t khz) {
    return zf_transport_clock(khz);
}

static bool zf_raw_nand_read(NandBus* bus, uint32_t page, uint8_t data[528]) {
    if(!bus->active || page > (UINT32_MAX >> 9)) return false;
    write_reg(RegStatus, read_reg(RegStatus));
    write_reg(RegAddress, page << 9);
    write_reg(RegCommand, 3);
    uint32_t start = furi_get_tick();
    for(;;) {
        bus->status = read_reg(RegStatus);
        if(bus->status == UINT32_MAX) return fail(bus, NAND_BUS_ERROR_CONFIG);
        if(!(bus->status & 1)) break;
        if((uint32_t)(furi_get_tick() - start) >= furi_ms_to_ticks(2000))
            return fail(bus, NAND_BUS_ERROR_TIMEOUT | bus->status);
        zf_transport_poll();
    }
    /* Raw recovery reads retain ECC/bad-block/replacement bytes. Never mask write,
       alignment, illegal-access or timeout errors. J-Runner Nand-X.cs status masks. */
    if(bus->status & (STATUS_ERROR_MASK & ~0x7cu)) return fail(bus, bus->status);
    write_reg(RegAddress, 0);
    if(!zf_transport_read_page(true, data)) return fail(bus, NAND_BUS_ERROR_TIMEOUT);
    return true;
}

/* Stream waits leave the pins owned until CMD12/reset/deselect has run. The
   ordinary emmc_wait closes the SMC immediately on error, too early for cleanup. */
static bool zf_stream_wait(NandBus* bus, uint32_t bits, uint32_t milliseconds) {
    uint32_t start = furi_get_tick();
    do {
        bus->status = read_reg(MmcInterrupt);
        if(!zf_transport_ok() || (bus->status & 0xFFFF8000u)) return false;
        if((bus->status & bits) == bits) return true;
        zf_transport_poll();
    } while((uint32_t)(furi_get_tick() - start) < furi_ms_to_ticks(milliseconds));
    bus->status |= NAND_BUS_ERROR_TIMEOUT;
    return false;
}

static bool zf_stream_reset(NandBus* bus) {
    if(!zf_transport_ok()) return false;
    const uint32_t mask = (1u << 25) | (1u << 26);
    write_reg(MmcClock, read_reg(MmcClock) | mask);
    uint32_t start = furi_get_tick();
    do {
        uint32_t clock = read_reg(MmcClock);
        if(!zf_transport_ok()) return false;
        if(!(clock & mask)) return true;
        zf_transport_poll();
    } while((uint32_t)(furi_get_tick() - start) < furi_ms_to_ticks(100));
    bus->status = NAND_BUS_ERROR_TIMEOUT;
    return false;
}

static bool zf_stream_stop(NandBus* bus, ZfBusStream* stream) {
    if(!stream->chunk_open) return true;
    stream->chunk_open = false;
    emmc_execute(0, 0, 0, 0x0C1A0000u); /* CMD12: STOP_TRANSMISSION. */
    return zf_stream_wait(bus, 1, 100);
}

bool zf_bus_stream_end(NandBus* bus, ZfBusStream* stream) {
    if(!stream->active) return true;
    stream->active = false;
    if(!bus->emmc) return true;
    if(!bus->active || !zf_transport_ok()) return fail(bus, NAND_BUS_ERROR_TIMEOUT);
    bool ok = zf_stream_stop(bus, stream);
    uint32_t error = ok ? 0 : bus->status;
    /* A cut-short CMD18 must release the MMCX command/data state, even if CMD12
       succeeded. Complete chunks retain the selected card for the next chunk. */
    if(stream->remaining || !ok) {
        if(!zf_stream_reset(bus)) {
            if(!error) error = bus->status;
            ok = false;
        }
    }
    if(stream->selected && zf_transport_ok()) {
        stream->selected = false;
        emmc_execute(0, 0, 0, 0x07000000u);
        if(!zf_stream_wait(bus, 1, 100)) {
            if(!error) error = bus->status;
            ok = false;
        }
    }
    if(!zf_transport_ok()) {
        error = NAND_BUS_ERROR_TIMEOUT;
        ok = false;
    }
    return ok ? true : fail(bus, error ? error : ZfProtocolError);
}

static bool zf_stream_failure(NandBus* bus, ZfBusStream* stream) {
    uint32_t error = bus->status ? bus->status : ZfProtocolError;
    zf_bus_stream_end(bus, stream);
    return fail(bus, error);
}

bool zf_bus_stream_begin(NandBus* bus, ZfBusStream* stream, uint32_t first, uint32_t count) {
    if(stream->active || !bus->active || first > 0x800000u || count > 0x800000u - first)
        return false;
    *stream = (ZfBusStream){.next = first, .remaining = count, .active = count != 0};
    if(!count || !bus->emmc) return true;
    stream->selected = true; /* Also clean up a partially successful card select. */
    emmc_execute(0, 0, 0xFFFF0000u, 0x071A0000u);
    if(!zf_stream_wait(bus, 1, 100)) return zf_stream_failure(bus, stream);
    emmc_execute(0, 0, 512, 0x101A0000u);
    if(!zf_stream_wait(bus, 1, 100)) return zf_stream_failure(bus, stream);
    return true;
}

bool zf_bus_stream_next(NandBus* bus, ZfBusStream* stream, uint8_t data[528]) {
    if(!stream->active || !stream->remaining) return false;
    if(!bus->active) return zf_stream_failure(bus, stream);
    if(!bus->emmc) {
        if(!zf_raw_nand_read(bus, stream->next, data)) return zf_stream_failure(bus, stream);
        ++stream->next;
        if(!--stream->remaining) stream->active = false;
        return true;
    }
    if(!stream->chunk_open) {
        stream->chunk_remaining = MIN(stream->remaining, 0x8000u);
        stream->chunk_open = true;
        /* CMD18: READ_MULTIPLE_BLOCK, block count enable and multi-block. */
        emmc_execute(stream->chunk_remaining, 512, stream->next << 9, 0x123A0032u);
    }
    if(!zf_stream_wait(bus, 0x20, 1500)) return zf_stream_failure(bus, stream);
    if(!zf_transport_read_page(false, data)) {
        bus->status = NAND_BUS_ERROR_TIMEOUT;
        return zf_stream_failure(bus, stream);
    }
    ++stream->next;
    --stream->remaining;
    --stream->chunk_remaining;
    /* Cleanup failure belongs to the last sector's status, never a new trailer. */
    if(!stream->remaining) return zf_bus_stream_end(bus, stream);
    if(!stream->chunk_remaining && !zf_stream_stop(bus, stream))
        return zf_stream_failure(bus, stream);
    return true;
}

uint32_t zf_bus_command(NandBus* bus, unsigned command, uint32_t argument, uint8_t data[528]) {
    bool ok = false;
    if((command == 3 || command == 5 || command == 0x57 || command == 0x25) &&
       !zf_transport_write_allowed(bus->config))
        return ZfProtocolError;
    switch(command) {
    case 0x21:
        if(bus->active) nand_bus_close(bus);
        zf_transport_begin();
        output(pin_mosi, false);
        output(pin_clk, false);
        output(pin_ss, false);
        output(pin_dbg, true);
        furi_hal_gpio_init(pin_miso, GpioModeInput, GpioPullUp, GpioSpeedLow);
        bus->active = true;
        bus->config = bus->status = 0;
        bus->emmc = false;
        reset_smc();
        furi_delay_ms(50);
        furi_hal_gpio_write(pin_ss, true);
        (void)read_reg(RegConfig);
        if(!zf_transport_ok()) {
            nand_bus_close(bus);
            bus->status = NAND_BUS_ERROR_TIMEOUT;
            return ZfProtocolError;
        }
        return 0;
    case 0x22:
        /* START_SMC also works before a flash session has been opened. */
        bus->active = true;
        nand_bus_close(bus);
        return 0;
    case 0x23:
        output(pin_dbg, argument & 1);
        return 0;
    case 0x01: {
        if(!bus->active) return 0;
        bus->config = 0;
        bus->emmc = false;
        uint32_t first = read_reg(RegConfig), second = read_reg(RegConfig);
        bool emmc = (first >> 28) == 0xc;
        uint32_t config = emmc ? 0xc0462002 : first;
        if(!zf_transport_match(first == second ? config : 0)) {
            bus->status = !zf_transport_ok() ? NAND_BUS_ERROR_TIMEOUT :
                          first != second    ? NAND_BUS_ERROR_CONFIG :
                                               first;
            uint32_t status = bus->status;
            nand_bus_close(bus);
            bus->status = status;
            return 0;
        }
        bus->status = 0;
        bus->emmc = emmc;
        bus->config = config;
        return bus->config;
    }
    case 0x24: {
        if(!bus->active || argument > 0xff) break;
        uint32_t value = read_reg(argument);
        memcpy(data, &value, 4);
        return zf_io_check(bus) ? 0 : ZfProtocolError;
    }
    case 0x25: {
        if(!bus->active || argument > 0xff) break;
        /* The eight-bit wire header carries only six register-address bits. */
        argument &= 0x3f;
        uint32_t value;
        memcpy(&value, data, 4);
        /* Raw register access must not bypass the undo journal's program/erase path. */
        if(!bus->emmc) {
            if(argument == RegCommand && value != 0 && value != 1 && value != 3) break;
            if(argument == RegConfig && (value & ~8u) != (bus->config & ~8u)) break;
        } else if(argument == MmcTransfer) {
            unsigned mmc_command = (value >> 24) & 0x3f;
            if(mmc_command != 0 && mmc_command != 7 && mmc_command != 8 && mmc_command != 9 &&
               mmc_command != 10 && mmc_command != 12 && mmc_command != 13 && mmc_command != 16 &&
               mmc_command != 17 && mmc_command != 18)
                break;
        }
        write_reg(argument, value);
        return zf_io_check(bus) ? 0 : ZfProtocolError;
    }
    case 0x02:
        if(!bus->emmc) ok = zf_raw_nand_read(bus, argument, data);
        break;
    case 0x03:
        if(!bus->emmc) ok = nand_bus_write_page(bus, argument, data);
        break;
    case 0x05:
        if(!bus->emmc) ok = nand_bus_erase_block(bus, argument);
        break;
    case 0x51:
        if(bus->active && bus->emmc) ok = emmc_init(bus);
        break;
    case 0x52:
    case 0x53:
        if(bus->active && bus->emmc) {
            emmc_execute(0, 0, 0xFFFF0000u, (command == 0x52 ? 10u : 9u) << 24 | 0x10000u);
            ok = emmc_wait(bus, 1, 100);
            for(uint8_t i = 0; ok && i < 16; i += 4) {
                uint32_t value = read_reg(0x10 + i);
                memcpy(data + i, &value, 4);
            }
        }
        break;
    case 0x54:
        if(bus->active && bus->emmc) {
            emmc_execute(0, 0, 0xFFFF0000u, 0x071A0000u);
            ok = emmc_wait(bus, 1, 100);
            if(ok) {
                emmc_execute(1, 512, 0, 0x083A0010u);
                ok = emmc_wait(bus, 0x21, 1500);
            }
            for(unsigned i = 0; ok && i < 512; i += 4) {
                uint32_t value = read_reg(MmcBuffer);
                memcpy(data + i, &value, 4);
            }
            if(ok) ok = emmc_deselect(bus);
        }
        break;
    case 0x55:
    case 0x57:
        /* Host range checks replace the local workflow's 48 MiB policy. */
        if(bus->active && bus->emmc && argument <= (UINT32_MAX >> 9))
            ok = command == 0x55 ? emmc_read(bus, argument, data) :
                                   emmc_write(bus, argument, data);
        break;
    default:
        break;
    }
    return ok && zf_io_check(bus) ? 0 : (bus->status ? bus->status : ZfProtocolError);
}
