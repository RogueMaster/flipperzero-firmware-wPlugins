#pragma once
// A simulated YRM100 with simulated tags in front of it. Error codes, timing and quirks
// are the ones measured on a real module (firmware V2.3.5).

#include "../uhf_worker.h"

typedef struct {
    UHFTag tag; // its memory
    bool absent;
    uint32_t arrives_at; // not there before this tick
    int8_t rssi; // signal strength in dBm, 0 for -55
    uint8_t quiet; // percent of the inventory rounds that it doesn't answer
    // Transmit power at which commands get through. Inventories work at any power.
    uint8_t min_power, max_power;
    uint8_t first_channel, last_channel; // where it answers, both 0 for all
    uint8_t first_write_channel; // too little power for writes below that
    uint8_t garbled; // percent of the commands that end in error 0x09 or 0x10
    // Carried past the antenna: comes and goes, and the power it needs keeps changing
    uint32_t moving; // length of one pass in ms, 0 if it lies still
    uint8_t lost_write_replies; // the next writes work, but nobody hears about it
    bool tid_locked; // refuses writes to the TID
    bool tid_ignores_writes; // claims success and changes nothing
    bool epc_ignores_writes;
    bool kill_reply_lost;
    uint16_t min_write_power; // says no to writes below that
    uint16_t weak_below; // says that it needs more power for writes below that
    uint8_t dies_after; // words of the next EPC write, then it loses power for a moment
    bool user_ends_early; // claims success past word 32 and changes nothing
    bool short_reads; // answers with fewer words than asked for
    bool rfu_unreadable; // read protected
    bool rfu_end_locked; // says locked past the end of the RFU bank, like the UCODE 9
    bool locked; // writes, and reading the RFU bank, take its access password
    uint16_t sensor_code; // NMV2D: word 8 of the RFU bank; 0 if there is no sensor
    // what the module did to it
    size_t reads, writes, led_reads, kill_tries;
    uint32_t first_read_at;
} SimTag;

#define SIM_MAX_TAGS 40

typedef struct {
    // the module
    bool missing;
    uint32_t boots_at; // silent before this tick
    uint32_t baudrate;
    uint8_t region;
    uint16_t power;
    uint8_t query_q;
    bool hopping;
    bool hides_region; // no answer when asked for it
    uint8_t channel; // unless it hops
    uint8_t mask[UHF_EPC_MAX_BYTES];
    size_t mask_size;
    bool by_flag, only_flagged; // how the last select and query settings pick a tag
    bool polling;
    // the serial line: percent of the replies that get lost, or arrive with a wrong byte
    uint8_t lost, damaged;
    uint8_t strays; // percent of the reads that another tag than the selected one answers
    // what the tests look at
    uint16_t polled_at_power; // at the last inventory
    uint8_t polled_at_q;
    size_t bad_polls; // inventories at other than the normal power or slot count
    uint16_t expected_power;
    size_t commands;

    SimTag tags[SIM_MAX_TAGS];
    size_t tag_count;
} Sim;

extern Sim sim;

/** Called whenever time passes during a run, if set. Returning true stops the run. */
extern bool (*sim_watch)(UHFWorker* worker);

/** Start over with a module that has been on for a while, and no tags. */
void sim_reset(void);
/** Put a tag in range; its CRC is worked out. Returns it for further changes. */
SimTag* sim_add_tag(const char* epc, const char* tid, const char* user, const char* rfu);
size_t sim_hex(const char* hex, uint8_t* out);

UHFWorker* sim_worker(void);
void sim_worker_free(UHFWorker* worker);
/** Run a worker state until it is done, or stop it like the Back button after ms. */
UHFWorkerEvent sim_run(UHFWorker* worker, UHFWorkerState state, uint32_t ms);
/** How long the last run took. */
uint32_t sim_run_time(void);
uint32_t sim_random(uint32_t below);
