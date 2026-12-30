#pragma once
#include <furi_hal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "uhf_uart.h"
#include "uhf_tag.h"
#include "uhf_buffer.h"
#include "uhf_module_settings.h"

#define FRAME_START                0xBB
#define FRAME_END                  0x7E
#define DEFAULT_BAUDRATE           BAUD_RATES[BAUD_RATES_COUNT - 1]
#define DEFAULT_TRANSMITTING_POWER 20 // dBm, replaced by the module's value once read
#define DEFAULT_WORKING_REGION     WR_US

typedef struct {
    char* hw_version;
    char* sw_version;
    char* manufacturer;
} M100ModuleInfo;

typedef enum {
    M100SuccessResponse,
    M100ValidationFail,
    M100NoTagResponse,
    M100MemoryOverrun,
    M100EmptyResponse,
    M100ChecksumFail,
    M100MemoryLocked, // Gen2 error 0x04: bank is locked
    M100AccessDenied, // module error 0x16: wrong access password
    M100LowPower, // Gen2 error 0x0B: the tag needs more power for this
} M100ResponseType;

typedef enum {
    WRITE_EPC = 1 << 0,
    WRITE_TID = 1 << 1,
    WRITE_USER = 1 << 2,
    WRITE_RFU = 1 << 3, // bank 00: kill + access passwords
} WriteMask;

typedef struct {
    M100ModuleInfo* info;
    WorkingRegion region;
    bool region_known; // the module confirmed it
    uint16_t transmitting_power; // dBm
    uint16_t write_mask;
    uint8_t query_q; // see m100_set_query_q
    uint32_t access_pwd; // the one to use on the current tag, 0 for none
    bool freq_hopping; // the user's choice
    uint8_t channel; // see m100_set_channel
    UHFUart* uart;
} M100Module;

M100ModuleInfo* m100_module_info_alloc();
void m100_module_info_free(M100ModuleInfo* module_info);

M100Module* m100_module_alloc();
void m100_module_free(M100Module* module);
uint16_t crc16_genibus(const uint8_t* data, size_t length);
uint8_t checksum(const uint8_t* data, size_t length);

// module info
char* m100_get_hardware_version(M100Module* module);
char* m100_get_software_version(M100Module* module);
char* m100_get_manufacturers(M100Module* module);

// module settings
void m100_set_baudrate(M100Module* module, uint32_t baudrate);
uint32_t m100_get_baudrate(M100Module* module);
bool m100_set_working_region(M100Module* module, WorkingRegion region);
/** Read the region from the module into module->region. */
bool m100_get_working_region(M100Module* module);
/** Set transmit power in dBm. */
bool m100_set_transmitting_power(M100Module* module, uint16_t power_dbm);
/** Read transmit power from the module into module->transmitting_power (dBm). */
bool m100_get_transmitting_power(M100Module* module);
bool m100_set_freq_hopping(M100Module* module, bool hopping);

#define M100_CHANNEL_HOPPING 0xFF
#define M100_CHANNEL_UNKNOWN 0xFE // the module may or may not have got the last change
/**
 * Stay on one channel, or go back to hopping with M100_CHANNEL_HOPPING. The module takes any
 * number, also one outside of the region's band, so it has to be below m100_channel_count.
 */
bool m100_set_channel(M100Module* module, uint8_t channel);
/** Number of channels in the module's region. 0 if the module didn't confirm that one, so that
 *  nothing is sent outside of its band. */
uint8_t m100_channel_count(const M100Module* module);

// Slot counts for m100_set_query_q: the module's own choice, good for finding many tags,
// and one for talking to a single selected tag
#define M100_QUERY_Q_INVENTORY 4
#define M100_QUERY_Q_SELECTED  1
#define M100_QUERY_Q_UNKNOWN   0xFF // the module may or may not have got the last change
// Longest write the module takes in one command
#define M100_WRITE_MAX_WORDS   32
/**
 * Set how many slots (2^q) a round has for tags to answer in. The module goes through all
 * of them before it gives up on a tag, so fewer slots make failed commands much quicker.
 * M100_QUERY_Q_SELECTED also makes only the selected tag answer, which reading and writing
 * need. Inventories need M100_QUERY_Q_INVENTORY.
 */
bool m100_set_query_q(M100Module* module, uint8_t q);

// gen2 cmds
M100ResponseType m100_single_poll(M100Module* module, UHFEpc* epc, int8_t* rssi);
M100ResponseType m100_set_select(M100Module* module, UHFTag* uhf_tag);
/** Whether selecting the first tag would select the other one, too. */
bool m100_select_matches(const UHFEpc* selected, const UHFEpc* other);
/** Read back the module's select mask (EPC filter) into mask. */
M100ResponseType m100_get_select_param(M100Module* module, UHFEpc* mask);
/**
 * Read words from any address of the selected tag's memory. The data is only valid until
 * the next command.
 */
M100ResponseType m100_read_words(
    M100Module* module,
    UHFTag* uhf_tag,
    BankType bank,
    uint16_t address,
    uint16_t word_count,
    const uint8_t** out,
    size_t* out_size);
/** Write one word of the selected tag's memory. */
M100ResponseType m100_write_word(
    M100Module* module,
    UHFTag* uhf_tag,
    BankType bank,
    uint16_t address,
    uint16_t value);
M100ResponseType m100_read_label_data_storage(
    M100Module* module,
    UHFTag* uhf_tag,
    BankType bank,
    uint16_t word_count);

/**
 * Write a bank of saved_tag onto the selected tag, from word source_address on and at
 * most M100_WRITE_MAX_WORDS at a time. The EPC bank is always written from the start.
 * word_limit caps how many words of the RFU bank are written (0 = all of it).
 */
M100ResponseType m100_write_label_data_storage(
    M100Module* module,
    UHFTag* saved_tag,
    UHFTag* selected_tag,
    BankType bank,
    uint16_t source_address,
    uint16_t word_limit);

// multi-read (inventory)
/** Start continuous polling; tags then arrive via m100_multi_poll_next. */
void m100_multi_poll_start(M100Module* module, uint16_t rounds);
/**
 * Wait up to timeout_ms for the next inventory frame.
 * Success: a tag was read into epc/rssi. NoTag: an empty round.
 * EmptyResponse: nothing arrived. Anything else: a frame to skip.
 */
M100ResponseType
    m100_multi_poll_next(M100Module* module, UHFEpc* epc, int8_t* rssi, uint32_t timeout_ms);
/** Stop continuous polling and drop any frames still in flight. */
bool m100_multi_poll_stop(M100Module* module);

/** Kill the selected tag for good. Its kill password must not be 0. */
M100ResponseType m100_kill(M100Module* module, UHFTag* uhf_tag, uint32_t kill_pwd);

void m100_enable_write_mask(M100Module* module, WriteMask mask);
void m100_disable_write_mask(M100Module* module, WriteMask mask);
bool m100_is_write_mask_enabled(M100Module* module, WriteMask mask);
