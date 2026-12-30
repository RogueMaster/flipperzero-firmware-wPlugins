#include "uhf_worker.h"
#include "uhf_tag.h"
#include "uhf_tag_chip.h"

#define UHF_WORKER_MAX_BANK_WORDS     64
// RFU bank words holding the kill and access passwords
#define UHF_WORKER_RFU_PASSWORD_WORDS (2 * UHF_PASSWORD_BYTES / 2)
// Inventory: rounds per command, more than there is time for
#define UHF_WORKER_INVENTORY_ROUNDS   10000
#define UHF_WORKER_INVENTORY_FRAME_MS 30
#define UHF_WORKER_INVENTORY_VISIT_MS 80 // on one channel, unless new tags turn up

// The app powers the module up just before looking for it, and the module stays silent
// until it has booted. Keep asking for this long before giving up.
#define UHF_WORKER_VERIFY_TIMEOUT_MS 3000
#define UHF_WORKER_VERIFY_TRIES      3
#define UHF_WORKER_POWER_TRIES       3
#define UHF_WORKER_QUERY_TRIES       5

// Reading the other banks means pausing the inventory, and finding new tags matters
// more. So wait until no new tag has shown up for a while (unless the list is full),
// read in short windows, and always scan in between.
#define UHF_WORKER_BANKS_QUIET_MS    1000
#define UHF_WORKER_BANKS_WINDOW_MS   250 // a tag passing by quickly must not be missed
// The more tags there are, the longer it takes to hear from all of them
#define UHF_WORKER_BANKS_SCAN_MS     150
#define UHF_WORKER_BANKS_SCAN_TAG_MS 15
#define UHF_WORKER_BANKS_SCAN_MAX_MS 500
// Tries in a row, each at another transmit power, before a tag is left alone for a while,
// for longer each time
#define UHF_WORKER_BANKS_VISIT_TRIES 4
#define UHF_WORKER_BANKS_BACKOFF_MS  125
#define UHF_WORKER_BANKS_BACKOFF_MAX 2 // doublings: 0.5 s
// Not answering at some length: try shorter reads, which get through more easily. That
// can also just be a weak signal, so search again a few times before settling for less.
#define UHF_WORKER_BANKS_MAX_FAILS   (3 * COUNT_OF(uhf_worker_power_steps))
#define UHF_WORKER_BANKS_MAX_ROUNDS  2

// How far below the set transmit power to go, in dB. A tag next to the antenna gets every
// command on some channels at a certain power, and none on the others. Which ones depends on
// its position. So go through these and the region's channels until the tag answers, and
// stay there.
static const uint8_t uhf_worker_power_steps[] = {0, 2, 8, 4};
// Don't stay on a channel for longer than the rules for frequency hopping allow. One next to
// it works mostly just as well.
#define UHF_WORKER_CHANNEL_MS    400
#define UHF_WORKER_CHANNEL_TRIES 3

// Give up on a bank after the tag said no this often. A tag can also say no because its
// power is too low for writing, so try each level.
#define UHF_WORKER_WRITE_MAX_REFUSALS (2 * COUNT_OF(uhf_worker_power_steps))
// Look whether the write arrived after this many tries without an answer
#define UHF_WORKER_WRITE_CHECK_MISSES 16
// Tries at the same channel and power after a write worked there
#define UHF_WORKER_WRITE_RETRIES      2
// How long to look for other tags before writing, and how long to go on if it isn't clear
// which one is meant. Longer if there must not be any others. Reading the wrong one does no
// harm, so that doesn't take as long.
#define UHF_WORKER_WRITE_LOOK_MS      300
#define UHF_WORKER_WRITE_LOOK_MAX_MS  4000
#define UHF_WORKER_READ_LOOK_MAX_MS   1000
#define UHF_WORKER_ALONE_LOOK_MS      2000
#define UHF_WORKER_WRITE_LOOK_ANSWERS 3 // on one channel
// With several around, the closest one is written. It has to be heard this often, and stand
// out this much. A dB that it is stronger on average counts one, and each time as often that
// it is heard counts two. A tag right on the antenna was about 7 dB above others 15 cm away,
// and heard 3 times as often.
#define UHF_WORKER_WRITE_MIN_HEARD    8 // half of that for reading, or if time runs out
#define UHF_WORKER_WRITE_LEAD_MIN     2
#define UHF_WORKER_WRITE_SCORE        8
// Tries to read back what was written
#define UHF_WORKER_CHECK_TRIES        12

#define UHF_WORKER_KILL_TRIES     40
#define UHF_WORKER_KILL_TID_READS 8

// Stop using the access password on a tag that denied it this often
#define UHF_WORKER_MAX_DENIALS 4

// Kiloway LED tags
#define UHF_WORKER_LED_WORD       4
#define UHF_WORKER_LED_MAX_MISSES UHF_WORKER_BANKS_MAX_FAILS // each power level

// NMV2D temperature sensor
#define UHF_WORKER_SENSOR_CALIBRATION 0x1D // three words in the User bank
#define UHF_WORKER_SENSOR_WORD        8 // in the RFU bank
#define UHF_WORKER_SENSOR_CODE_MASK   0x0FFF
#define UHF_WORKER_SENSOR_WRITES      8
#define UHF_WORKER_SENSOR_READINGS    10
#define UHF_WORKER_SENSOR_TRIES       30

// TID first: it identifies the chip and is usually unique
static const BankType uhf_worker_banks[UHF_TAG_LIST_BANKS] = {TIDBank, UserBank, RFUBank};

static bool uhf_worker_stopping(UHFWorker* uhf_worker) {
    return uhf_worker->state == UHFWorkerStateStop;
}

// Wait for the module to answer; hw_version is its first reply.
static char* wait_for_module(UHFWorker* uhf_worker) {
    M100Module* module = uhf_worker->module;
    uint32_t start = furi_get_tick();
    while(furi_get_tick() - start < furi_ms_to_ticks(UHF_WORKER_VERIFY_TIMEOUT_MS)) {
        if(uhf_worker_stopping(uhf_worker)) return NULL;
        char* hw_version = m100_get_hardware_version(module);
        if(hw_version) return hw_version;
    }
    // A module that kept its power since the last time the app ran still uses the baud
    // rate chosen in the settings back then
    uint32_t baudrate = module->uart->baudrate;
    for(size_t i = 0; i < BAUD_RATES_COUNT; i++) {
        if(uhf_worker_stopping(uhf_worker)) break;
        if(BAUD_RATES[i] == baudrate) continue;
        uhf_uart_set_baudrate(module->uart, BAUD_RATES[i]);
        char* hw_version = m100_get_hardware_version(module);
        if(hw_version) return hw_version;
    }
    uhf_uart_set_baudrate(module->uart, baudrate);
    return NULL;
}

// Give the module the power and region it had last time. They are sent even if it seems to
// have them, because asking for the current ones may have failed.
static void apply_settings(UHFWorker* uhf_worker) {
    M100Module* module = uhf_worker->module;
    const UHFSettings* settings = &uhf_worker->settings;
    bool region_done = !settings->region, power_done = !settings->power;
    for(size_t i = 0; i < UHF_WORKER_POWER_TRIES; i++) {
        if(!region_done) region_done = m100_set_working_region(module, settings->region);
        if(!power_done) power_done = m100_set_transmitting_power(module, settings->power);
    }
}

// yrm100 module commands
UHFWorkerEvent verify_module_connected(UHFWorker* uhf_worker) {
    M100Module* module = uhf_worker->module;
    const UHFSettings* settings = &uhf_worker->settings;
    char* hw_version = wait_for_module(uhf_worker);
    char* sw_version = NULL;
    char* manufacturer = NULL;
    for(size_t i = 0; hw_version && i < UHF_WORKER_VERIFY_TRIES; i++) {
        if(!sw_version) sw_version = m100_get_software_version(module);
        if(!manufacturer) manufacturer = m100_get_manufacturers(module);
        if(sw_version && manufacturer) break;
    }
    // verify all data exists
    if(hw_version == NULL || sw_version == NULL || manufacturer == NULL) return UHFWorkerEventFail;
    // sync settings with the module; keep defaults if it doesn't answer
    for(size_t i = 0; i < UHF_WORKER_POWER_TRIES && !m100_get_transmitting_power(module); i++)
        ;
    for(size_t i = 0; i < UHF_WORKER_POWER_TRIES && !m100_get_working_region(module); i++)
        ;
    apply_settings(uhf_worker);
    // left over if the app was cut off in the middle of a read
    m100_set_query_q(module, M100_QUERY_Q_INVENTORY);
    // the worker goes back to this power whenever it is done
    uhf_worker->power = module->transmitting_power ? module->transmitting_power :
                        settings->power            ? settings->power :
                                                     DEFAULT_TRANSMITTING_POWER;
    return UHFWorkerEventSuccess;
}

// Set how far below the chosen transmit power to go; 0 goes back to it.
static void set_power_step(UHFWorker* uhf_worker, uint8_t step) {
    M100Module* module = uhf_worker->module;
    uint16_t lowest = MIN(uhf_worker->power, POWER_DBM[0]);
    uint16_t power = MAX(uhf_worker->power - uhf_worker_power_steps[step], lowest);
    for(size_t i = 0; module->transmitting_power != power && i < UHF_WORKER_POWER_TRIES; i++) {
        m100_set_transmitting_power(module, power);
    }
}

// Go to the channel and power in link. If the user turned hopping off, the channel stays.
static void set_link(UHFWorker* uhf_worker) {
    M100Module* module = uhf_worker->module;
    const UHFLink* link = &uhf_worker->link;
    set_power_step(uhf_worker, link->power_step);
    if(!module->freq_hopping || link->channel >= m100_channel_count(module)) return;
    for(size_t i = 0; module->channel != link->channel && i < UHF_WORKER_CHANNEL_TRIES; i++) {
        uhf_worker->link_since = furi_get_tick();
        m100_set_channel(module, link->channel);
    }
}

// A channel from another part of the band. Going on like this gets to all of them, for each power
// in change_link, too.
static uint8_t far_channel(const UHFWorker* uhf_worker, uint8_t channel) {
    const uint8_t channels = m100_channel_count(uhf_worker->module);
    return channels ? (channel + ((channels + 4) / 3 | 1)) % channels : 0;
}

// Move a link to the next channel if it is time to hop. Returns whether it was.
static bool hop_in_time(UHFWorker* uhf_worker, UHFLink* link) {
    const uint8_t channels = m100_channel_count(uhf_worker->module);
    if(channels < 2 || link->channel != uhf_worker->module->channel ||
       furi_get_tick() - uhf_worker->link_since < furi_ms_to_ticks(UHF_WORKER_CHANNEL_MS)) {
        return false;
    }
    if(link->channel == 0) uhf_worker->hop_down = false;
    if(link->channel + 1 >= channels) uhf_worker->hop_down = true;
    link->channel += uhf_worker->hop_down ? -1 : 1;
    return true;
}

// Try another channel and power. Each power gets to see channels from all over the band.
static void change_link(UHFWorker* uhf_worker) {
    UHFLink* link = &uhf_worker->link;
    link->power_step = (link->power_step + 1) % COUNT_OF(uhf_worker_power_steps);
    link->channel = far_channel(uhf_worker, link->channel);
    const uint8_t channels = m100_channel_count(uhf_worker->module);
    if(!link->power_step && channels) link->channel = (link->channel + 1) % channels;
    uhf_worker->link_good = false;
    set_link(uhf_worker);
}

// What to do when the tag didn't answer. Where it just did, that can happen once.
static void next_link(UHFWorker* uhf_worker) {
    if(uhf_worker->link_good) {
        uhf_worker->link_good = false;
    } else {
        change_link(uhf_worker);
    }
}

// The tag answered, so stay here, or on the next channel once it is time to hop.
static void keep_link(UHFWorker* uhf_worker) {
    uhf_worker->link_good = true;
    hop_in_time(uhf_worker, &uhf_worker->link);
    set_link(uhf_worker);
}

// Go where the tag may take a write
static void set_write_link(UHFWorker* uhf_worker) {
    if(hop_in_time(uhf_worker, &uhf_worker->write_link)) uhf_worker->write_retries = 0;
    uhf_worker->link = uhf_worker->write_link;
    uhf_worker->link_good = false;
    set_link(uhf_worker);
}

// Changing memory takes a lot more power than reading it. Close to the antenna, that leaves
// just a few channels, mostly at full power. So try that on all of them. Every third try goes
// to where the last write worked, or to a lower power for tags that need it.
static void change_write_link(UHFWorker* uhf_worker) {
    UHFLink* link = &uhf_worker->write_link;
    const uint8_t tries = ++uhf_worker->write_tries;
    uhf_worker->write_retries = 0;
    if(tries % 3) {
        uhf_worker->write_channel = far_channel(uhf_worker, uhf_worker->write_channel);
    } else if(tries % 2 && uhf_worker->has_write_home) {
        *link = uhf_worker->write_home;
        return;
    }
    const size_t lower = COUNT_OF(uhf_worker_power_steps) - 1;
    link->power_step = tries % 3 ? 0 : 1 + tries / 3 % lower;
    link->channel = uhf_worker->write_channel;
}

// What to do when the tag didn't take a write
static void next_write_link(UHFWorker* uhf_worker) {
    if(uhf_worker->write_retries) {
        uhf_worker->write_retries--;
    } else {
        change_write_link(uhf_worker);
    }
}

// The tag took a write here. The next one may still take more than one try.
static void keep_write_link(UHFWorker* uhf_worker) {
    uhf_worker->write_home = uhf_worker->write_link;
    uhf_worker->has_write_home = uhf_worker->link_good = true;
    uhf_worker->write_retries = UHF_WORKER_WRITE_RETRIES;
}

// Have only the selected tag answer. Without that any tag would, so this doesn't give up;
// it returns false when stopped.
static bool query_selected(UHFWorker* uhf_worker) {
    while(!uhf_worker_stopping(uhf_worker)) {
        if(m100_set_query_q(uhf_worker->module, M100_QUERY_Q_SELECTED)) return true;
    }
    return false;
}

// Get ready for talking to one selected tag. Undone by end_access.
static bool begin_access(UHFWorker* uhf_worker) {
    uhf_worker->module->access_pwd = uhf_worker->access_pwd;
    uhf_worker->denials = 0;
    uhf_worker->tried_new_pwd = false;
    return query_selected(uhf_worker);
}

// Go back to the settings for finding tags.
static void end_access(UHFWorker* uhf_worker) {
    M100Module* module = uhf_worker->module;
    for(size_t i = 0; module->query_q != M100_QUERY_Q_INVENTORY && i < UHF_WORKER_QUERY_TRIES;
        i++) {
        m100_set_query_q(module, M100_QUERY_Q_INVENTORY);
    }
    for(size_t i = 0; module->channel != M100_CHANNEL_HOPPING && i < UHF_WORKER_QUERY_TRIES; i++) {
        m100_set_channel(module, M100_CHANNEL_HOPPING);
    }
    set_power_step(uhf_worker, 0);
}

// The tag got the command and said no, as opposed to not getting through to it.
static bool tag_refused(M100ResponseType status) {
    return status == M100MemoryOverrun || status == M100MemoryLocked;
}

// Whether the tag denied the password. A wrong one closes even the banks that are open to
// everyone, so go on without it. A weak signal can look the same, hence the count.
static bool password_denied(UHFWorker* uhf_worker, M100ResponseType status, uint8_t* denials) {
    uint32_t* access_pwd = &uhf_worker->module->access_pwd;
    if(status == M100SuccessResponse && *access_pwd) *denials = 0;
    if(status != M100AccessDenied) return false;
    if(++*denials >= UHF_WORKER_MAX_DENIALS) *access_pwd = 0;
    return true;
}

// Get ready to read the tag's next bank, from where an earlier try left off.
static void start_bank(UHFTag* uhf_tag, UHFTagListReadState* read) {
    BankType bank = uhf_worker_banks[read->banks_done];
    read->low = uhf_tag_get_bank(uhf_tag, bank)->size / 2 + 1;
    read->high = UHF_WORKER_MAX_BANK_WORDS;
    read->fails = 0;
    read->unsure = false;
}

// Bank length to try next. Tags scanned together tend to be alike, so go straight for
// the length the last tag had, check that the bank ends there, and only then search.
static uint8_t next_bank_length(const UHFTagListReadState* read, uint8_t hint) {
    if(hint >= read->low && hint <= read->high) return hint;
    if(read->low == hint + 1) return read->low;
    return (read->low + read->high) / 2;
}

// Send one read command to the selected tag and update how far reading it has got.
// Successful reads only get longer, so the last one leaves the most data in the tag.
// Returns whether the tag answered.
static bool read_bank_step(UHFWorker* uhf_worker, UHFTag* uhf_tag, UHFTagListReadState* read) {
    if(!read->low) start_bank(uhf_tag, read);
    uint8_t* hint = &uhf_worker->bank_hints[read->banks_done];
    uint8_t length = next_bank_length(read, *hint);
    uhf_worker->link = read->link;
    set_link(uhf_worker);
    M100Module* module = uhf_worker->module;
    module->access_pwd = read->denials < UHF_WORKER_MAX_DENIALS ? uhf_worker->access_pwd : 0;
    M100ResponseType status =
        m100_read_label_data_storage(module, uhf_tag, uhf_worker_banks[read->banks_done], length);
    if(password_denied(uhf_worker, status, &read->denials)) return true;
    // some chips also say locked where the bank just ends, so only if nothing can be read
    if(status == M100MemoryLocked && length == 1 && !module->access_pwd) read->locked = true;
    bool answered = status == M100SuccessResponse || tag_refused(status);
    if(answered) {
        read->fails = 0;
        read->backoff = 0;
        keep_link(uhf_worker);
        read->link = uhf_worker->link;
        if(status == M100SuccessResponse) {
            read->low = length + 1;
            read->rounds = 0; // it does get through, so the rest is worth more tries
        } else {
            read->high = length - 1;
            read->unsure = false;
        }
    } else {
        read->fails++;
        next_link(uhf_worker);
        read->link = uhf_worker->link;
        if(read->fails % UHF_WORKER_BANKS_VISIT_TRIES == 0) {
            if(read->backoff < UHF_WORKER_BANKS_BACKOFF_MAX) read->backoff++;
            read->retry_at =
                furi_get_tick() + furi_ms_to_ticks(UHF_WORKER_BANKS_BACKOFF_MS << read->backoff);
        }
        if(read->fails >= UHF_WORKER_BANKS_MAX_FAILS) {
            read->high = length - 1;
            read->unsure = true;
            read->fails = 0;
        }
    }
    if(read->low <= read->high) return answered;

    if(read->unsure && ++read->rounds < UHF_WORKER_BANKS_MAX_ROUNDS) {
        start_bank(uhf_tag, read); // keep what was read and look for more
        return answered;
    }
    // A tag that just went silent is probably still silent for the next bank
    read->rounds = read->unsure && read->low == 1 ? UHF_WORKER_BANKS_MAX_ROUNDS - 1 : 0;
    if(read->unsure) {
        read->incomplete = true;
    } else {
        *hint = read->high;
    }
    if(++read->banks_done < UHF_TAG_LIST_BANKS) start_bank(uhf_tag, read);
    return answered;
}

// Select a tag, for as long as it takes. Returns false when stopped.
static bool select_tag(UHFWorker* uhf_worker, UHFTag* uhf_tag) {
    while(!uhf_worker_stopping(uhf_worker)) {
        if(m100_set_select(uhf_worker->module, uhf_tag) == M100SuccessResponse) return true;
    }
    return false;
}

// Select the tag already identified in uhf_tag, then read its other banks. A locked bank
// stays empty unless the access password opens it. all_read tells
// whether that was everything, as opposed to what got through on a weak signal.
static UHFWorkerEvent read_selected_banks(UHFWorker* uhf_worker, UHFTag* uhf_tag, bool* all_read) {
    if(!begin_access(uhf_worker) || !select_tag(uhf_worker, uhf_tag)) {
        return UHFWorkerEventAborted;
    }
    UHFTagListReadState read = {.link = uhf_worker->link};
    while(read.banks_done < UHF_TAG_LIST_BANKS && !uhf_worker_stopping(uhf_worker)) {
        read_bank_step(uhf_worker, uhf_tag, &read);
    }
    *all_read = !read.incomplete;
    uhf_tag->user_unread = read.incomplete;
    uhf_worker->tag_locked = read.locked;
    return read.banks_done < UHF_TAG_LIST_BANKS ? UHFWorkerEventAborted : UHFWorkerEventSuccess;
}

static UHFWorkerEvent read_target_card(UHFWorker* uhf_worker) {
    UHFTag* uhf_tag = uhf_tag_alloc();
    uhf_tag_set_epc_id(uhf_tag, &uhf_worker->target);
    uhf_tag_wrapper_set_tag(uhf_worker->uhf_tag_wrapper, uhf_tag);
    // only once, so that Retry really reads the tag again
    bool from_list = uhf_worker->target_from_list;
    uhf_worker->target_from_list = false;
    UHFTagListEntry entry;
    if(from_list && uhf_tag_list_find(uhf_worker->tag_list, &uhf_worker->target, &entry) &&
       uhf_tag_list_find_read_tag(uhf_worker->tag_list, &uhf_worker->target, uhf_tag)) {
        uhf_worker->tag_locked = entry.read.locked;
        return UHFWorkerEventSuccess;
    }
    bool all_read;
    UHFWorkerEvent event = read_selected_banks(uhf_worker, uhf_tag, &all_read);
    // no need for the multi-read to do it all over
    if(event == UHFWorkerEventSuccess && all_read) {
        uhf_tag_list_set_read_tag(uhf_worker->tag_list, uhf_tag, uhf_worker->tag_locked);
    }
    return event;
}

// Read other banks of listed tags for a short while. The inventory must be stopped.
static void read_banks_window(UHFWorker* uhf_worker) {
    UHFTagList* list = uhf_worker->tag_list;
    UHFTag* uhf_tag = uhf_tag_alloc();
    UHFTagListEntry entry;
    size_t selected = UHF_TAG_LIST_MAX;
    size_t index;
    uint32_t start = furi_get_tick();
    begin_access(uhf_worker);
    while(!uhf_worker_stopping(uhf_worker) &&
          furi_get_tick() - start < furi_ms_to_ticks(UHF_WORKER_BANKS_WINDOW_MS) &&
          uhf_tag_list_next_to_read(list, &index)) {
        if(index != selected) {
            uhf_tag_list_get_tag(list, index, uhf_tag);
            if(m100_set_select(uhf_worker->module, uhf_tag) != M100SuccessResponse) break;
            selected = index;
        }
        uhf_tag_list_get(list, index, &entry);
        bool answered = read_bank_step(uhf_worker, uhf_tag, &entry.read);
        if(entry.read.banks_done >= UHF_TAG_LIST_BANKS && entry.read.incomplete) {
            // The signal was too weak for all of it. Tags move, so go on trying, at the
            // pace that the backoff has reached.
            entry.read = (UHFTagListReadState){
                .link = entry.read.link,
                .backoff = entry.read.backoff,
                .retry_at = entry.read.retry_at,
            };
        }
        uhf_tag_list_set_banks(list, index, uhf_tag, &entry.read, answered);
    }
    end_access(uhf_worker);
    uhf_tag_free(uhf_tag);
}

// Whether to pause the inventory now. The ticks are when the last new tag was found
// and when the inventory was last (re)started.
static bool should_read_banks(UHFWorker* uhf_worker, uint32_t last_new, uint32_t scan_start) {
    if(!uhf_worker->settings.read_banks) return false;
    uint32_t now = furi_get_tick();
    size_t count = uhf_tag_list_get_count(uhf_worker->tag_list);
    size_t scan_ms = UHF_WORKER_BANKS_SCAN_MS + UHF_WORKER_BANKS_SCAN_TAG_MS * count;
    scan_ms = MIN(scan_ms, (size_t)UHF_WORKER_BANKS_SCAN_MAX_MS);
    if(now - scan_start < furi_ms_to_ticks(scan_ms)) return false;
    if(now - last_new < furi_ms_to_ticks(UHF_WORKER_BANKS_QUIET_MS) && count < UHF_TAG_LIST_MAX) {
        return false;
    }
    size_t index;
    return uhf_tag_list_next_to_read(uhf_worker->tag_list, &index);
}

// Continuous polling until stopped; each new EPC is added to the tag list.
// While no new tags turn up, the other banks of the listed ones are read.
static UHFWorkerEvent inventory(UHFWorker* uhf_worker) {
    M100Module* module = uhf_worker->module;
    uint32_t last_new = furi_get_tick();
    uint32_t scan_start = last_new;
    UHFLink link = uhf_worker->link;
    for(size_t visits = 0; !uhf_worker_stopping(uhf_worker); visits++) {
        if(should_read_banks(uhf_worker, last_new, scan_start)) {
            read_banks_window(uhf_worker);
            scan_start = furi_get_tick();
        }
        // Tags close by are heard more often below full power, those far away only at that
        link.power_step = visits % 2 ? 2 + visits / 2 % 2 : 0;
        link.channel = far_channel(uhf_worker, link.channel);
        uhf_worker->link = link;
        set_link(uhf_worker);
        m100_multi_poll_start(module, UHF_WORKER_INVENTORY_ROUNDS);
        const uint32_t start = furi_get_tick();
        uint32_t now = start;
        uint32_t stay_from = start; // or from when the last new tag turned up
        while(!uhf_worker_stopping(uhf_worker) &&
              now - stay_from < furi_ms_to_ticks(UHF_WORKER_INVENTORY_VISIT_MS) &&
              now - start < furi_ms_to_ticks(UHF_WORKER_CHANNEL_MS)) {
            UHFEpc epc;
            int8_t rssi = 0;
            M100ResponseType status =
                m100_multi_poll_next(module, &epc, &rssi, UHF_WORKER_INVENTORY_FRAME_MS);
            now = furi_get_tick();
            if(status != M100SuccessResponse) continue;
            if(uhf_tag_list_add(uhf_worker->tag_list, &epc, rssi, &link) == UHFTagListAdded) {
                last_new = stay_from = now;
                uhf_worker->callback(UHFWorkerEventCardDetected, uhf_worker->ctx);
            }
        }
        m100_multi_poll_stop(module);
    }
    end_access(uhf_worker);
    return UHFWorkerEventAborted;
}

typedef enum {
    WriteCheckSame, // the tag holds what was written
    WriteCheckDifferent,
    WriteCheckLocked, // it can't be read, so there is only the tag's word for it
    WriteCheckNoAnswer,
} WriteCheck;

// Compare memory of the tag that answers to the EPC in uhf_tag. The PC has bits that the
// tag sets itself (UMI and XI).
static WriteCheck check_words(
    UHFWorker* uhf_worker,
    UHFTag* uhf_tag,
    BankType bank,
    uint16_t address,
    const uint8_t* expected,
    size_t size) {
    for(size_t i = 0; i < UHF_WORKER_CHECK_TRIES && !uhf_worker_stopping(uhf_worker); i++) {
        const uint8_t* data;
        size_t data_size;
        M100ResponseType status = m100_read_words(
            uhf_worker->module, uhf_tag, bank, address, size / 2, &data, &data_size);
        if(status == M100SuccessResponse) {
            keep_link(uhf_worker);
            uint8_t ignored = bank == EPCBank ? 0x06 : 0;
            bool same = ((data[0] ^ expected[0]) & ~ignored) == 0 &&
                        memcmp(data + 1, expected + 1, size - 1) == 0;
            return same ? WriteCheckSame : WriteCheckDifferent;
        }
        if(status == M100MemoryOverrun) return WriteCheckDifferent;
        if(status == M100MemoryLocked) return WriteCheckLocked;
        next_link(uhf_worker);
    }
    return WriteCheckNoAnswer;
}

// Whether a tag around the one being written has this EPC.
static bool other_has_epc(const UHFWorker* uhf_worker, const UHFEpc* epc) {
    for(size_t i = 1; i < uhf_worker->near_count; i++) {
        if(uhf_epc_equal(&uhf_worker->near[i].epc, epc)) return true;
    }
    return false;
}

// Whether calling the tag with this EPC would call one of those around it, too.
static bool calls_other(const UHFWorker* uhf_worker, const UHFEpc* epc) {
    for(size_t i = 1; i < uhf_worker->near_count; i++) {
        if(m100_select_matches(epc, &uhf_worker->near[i].epc)) return true;
    }
    return false;
}

// Whether a tag has all of its new EPC. The PC has bits that the tag sets itself (UMI, XI).
static bool has_new_epc(const UHFEpc* epc, const UHFEpc* new) {
    return uhf_epc_equal(epc, new) && !((epc->pc ^ new->pc) & ~0x0600);
}

// Whether epc is what a tag has after only the first words of a new EPC got written.
static bool is_half_written(const UHFEpc* epc, const UHFEpc* old, const UHFEpc* new) {
    if(epc->size != old->size && epc->size != new->size) return false; // the PC goes first
    size_t i = 0;
    while(i < epc->size && i < new->size && !memcmp(epc->data + i, new->data + i, 2))
        i += 2;
    // what comes after the end of the old EPC could be anything
    size_t rest = MIN(epc->size, old->size);
    return i >= rest || !memcmp(epc->data + i, old->data + i, rest - i);
}

// A tag takes its new EPC word by word. If it loses power on the way it is left with a mix
// of both, and answers to neither. Look for a tag with such a mix that wasn't there before,
// and go on with that. One that still has its old EPC counts, too, and if there is nothing
// else, one that has all of the new EPC.
static bool find_half_written(UHFWorker* uhf_worker, UHFTag* uhf_tag_from, UHFTag* uhf_tag_des) {
    M100Module* module = uhf_worker->module;
    UHFEpc epc;
    bool found = false;
    bool finished = false;
    end_access(uhf_worker);
    size_t tries = UHF_WORKER_CHECK_TRIES * uhf_worker->near_count; // any of them may answer
    for(size_t i = 0; !found && i < tries && !uhf_worker_stopping(uhf_worker); i++) {
        change_link(uhf_worker);
        if(m100_single_poll(module, &epc, NULL) != M100SuccessResponse) continue;
        if(has_new_epc(&epc, &uhf_tag_from->epc)) {
            finished = true;
        } else {
            found = !calls_other(uhf_worker, &epc) &&
                    is_half_written(&epc, &uhf_tag_des->epc, &uhf_tag_from->epc);
        }
    }
    if(found) {
        uhf_tag_set_epc_id(uhf_tag_des, &epc);
    } else if(finished) {
        uhf_tag_set_epc_id(uhf_tag_des, &uhf_tag_from->epc);
        found = true;
    }
    if(query_selected(uhf_worker)) select_tag(uhf_worker, uhf_tag_des);
    return found;
}

// The new EPC only shows by calling the tag by it.
static WriteCheck
    check_epc(UHFWorker* uhf_worker, UHFTag* uhf_tag_from, UHFTag* uhf_tag_des, bool said_yes) {
    const UHFEpc* epc = uhf_tag_get_epc_id(uhf_tag_from);
    uint8_t expected[2 + UHF_EPC_MAX_BYTES] = {epc->pc >> 8, epc->pc & 0xFF};
    memcpy(expected + 2, epc->data, epc->size);
    // Most likely it still has the old one. That can be told right away, unless calling it by
    // that would call it with the new one, too.
    if(!said_yes && !m100_select_matches(&uhf_tag_des->epc, epc) &&
       check_words(uhf_worker, uhf_tag_des, EPCBank, 1, expected, 2) != WriteCheckNoAnswer) {
        return WriteCheckDifferent;
    }
    if(!select_tag(uhf_worker, uhf_tag_from)) return WriteCheckNoAnswer;
    WriteCheck check = check_words(uhf_worker, uhf_tag_from, EPCBank, 1, expected, 2 + epc->size);
    if(check == WriteCheckSame && (!said_yes || other_has_epc(uhf_worker, epc))) {
        // That may have been another tag, like the one that this will be a copy of. Without
        // the tag's word for it, that could also be one that wasn't heard before.
        if(find_half_written(uhf_worker, uhf_tag_from, uhf_tag_des) &&
           !has_new_epc(&uhf_tag_des->epc, epc)) {
            return WriteCheckDifferent;
        }
        return uhf_worker_stopping(uhf_worker) ? WriteCheckNoAnswer : WriteCheckSame;
    }
    if(check == WriteCheckSame || !select_tag(uhf_worker, uhf_tag_des)) return check;
    // does it still answer to the old one?
    if(check == WriteCheckNoAnswer &&
       check_words(uhf_worker, uhf_tag_des, EPCBank, 1, expected, 2) != WriteCheckNoAnswer) {
        check = WriteCheckDifferent;
    }
    return check;
}

// Whether a write includes this bank: if it is on in the settings, or was edited.
static bool writes_bank(UHFWorker* uhf_worker, const UHFTag* uhf_tag, WriteMask mask) {
    if(m100_is_write_mask_enabled(uhf_worker->module, mask)) return true;
    // Most tags have a locked TID, so trying to write that would mostly end in an error
    return mask != WRITE_TID && (uhf_tag->edited & mask);
}

// Read what a bank of the tag holds now. Returns whether that was all of it.
static bool read_old_bank(UHFWorker* uhf_worker, UHFTag* uhf_tag, BankType bank) {
    uint32_t* access_pwd = &uhf_worker->module->access_pwd;
    const uint32_t used_pwd = *access_pwd;
    size_t index = 0;
    while(uhf_worker_banks[index] != bank)
        index++;
    UHFTagListReadState read;
    do {
        read = (UHFTagListReadState){.banks_done = index, .link = uhf_worker->link};
        while(read.banks_done == index && !uhf_worker_stopping(uhf_worker)) {
            read_bank_step(uhf_worker, uhf_tag, &read);
        }
        // what stays in the User bank must be known, but reading protected passwords
        // doesn't have to work
    } while(bank == UserBank && read.incomplete && !uhf_worker_stopping(uhf_worker));
    *access_pwd = used_pwd;
    return !read.incomplete;
}

// Make a bank's new data fit what the tag has now. Returns false if it doesn't.
static bool fit_bank(UHFBank* data, const UHFBank* old, BankType bank, bool clear_rest) {
    // nothing of the old data stays behind the new
    while(clear_rest && data->size < old->size)
        data->data[data->size++] = 0;
    // no room for these words, but there is nothing in them (a UCODE 9 has no access password)
    while(data->size >= old->size + 2 && !data->data[data->size - 1] &&
          !data->data[data->size - 2]) {
        data->size -= 2;
    }
    // The access password can have a lock of its own, so for RFU ask the tag
    return data->size <= old->size || bank == RFUBank;
}

// Write a bank and make sure that it arrived. Returns false when stopped, or when the tag
// won't take it (then it is marked as refused).
static void write_bank(
    UHFWorker* uhf_worker,
    WriteMask mask,
    BankType bank,
    UHFTag* uhf_tag_from,
    UHFTag* uhf_tag_des) {
    const UHFBank* data = uhf_tag_get_bank(uhf_tag_from, bank);
    const uint8_t* new_pwd = uhf_tag_get_access_pwd(uhf_tag_from);
    size_t size = bank == EPCBank ? 2 : data->size; // the EPC goes in one piece
    uint16_t word_limit = 0;
    size_t refusals = 0;
    size_t misses = 0;
    size_t silent = 0; // misses in a row without a word from the tag
    bool said_locked = false; // at low power it may give another reason
    if(bank == RFUBank && size < 2 * UHF_PASSWORD_BYTES) {
        // cut off by a weak signal: half a password is worse than none
        size -= size % UHF_PASSWORD_BYTES;
        word_limit = size / 2;
    }
    const UHFLink read_link = uhf_worker->link;
    for(size_t start = 0; start < size;) {
        if(uhf_worker_stopping(uhf_worker)) return;
        set_write_link(uhf_worker);
        M100ResponseType status = m100_write_label_data_storage(
            uhf_worker->module, uhf_tag_from, uhf_tag_des, bank, start / 2, word_limit);
        // Our password is suddenly wrong: a try before may have changed it
        bool pwd_changed = bank == RFUBank && status == M100AccessDenied && misses;
        if(!pwd_changed && password_denied(uhf_worker, status, &uhf_worker->denials)) {
            uint32_t* access_pwd = &uhf_worker->module->access_pwd;
            if(!*access_pwd && new_pwd && !uhf_worker->tried_new_pwd) {
                // an earlier write may have got as far as changing the password
                *access_pwd = uhf_pwd_to_number(new_pwd);
                uhf_worker->tried_new_pwd = true;
                uhf_worker->denials = 0;
            }
            change_write_link(uhf_worker);
            continue;
        }
        said_locked |= status == M100MemoryLocked;
        bool said_no = tag_refused(status);
        bool said_yes = status == M100SuccessResponse;
        if(!said_no && !said_yes && !pwd_changed) {
            next_write_link(uhf_worker);
            // The write may have worked and just the answer got lost. Not if the tag still
            // answers, and says that it needs more power.
            silent = status == M100LowPower ? 0 : silent + 1;
            misses++;
            if(silent < UHF_WORKER_WRITE_CHECK_MISSES) continue;
            silent = 0;
            uhf_worker->link = read_link;
            set_link(uhf_worker);
        }
        if(said_yes) {
            keep_write_link(uhf_worker);
        }
        if(!said_no) {
            size_t part = MIN(size - start, (size_t)M100_WRITE_MAX_WORDS * 2);
            // a tag that is locked with a password now only listens to the new one
            uint32_t* access_pwd = &uhf_worker->module->access_pwd;
            const uint32_t old_pwd = *access_pwd;
            if(bank == RFUBank && old_pwd && new_pwd) *access_pwd = uhf_pwd_to_number(new_pwd);
            WriteCheck check =
                bank == EPCBank ?
                    check_epc(uhf_worker, uhf_tag_from, uhf_tag_des, said_yes) :
                    check_words(
                        uhf_worker, uhf_tag_des, bank, start / 2, data->data + start, part);
            if(check == WriteCheckSame || (check == WriteCheckLocked && said_yes)) {
                start += part;
                continue;
            }
            *access_pwd = old_pwd;
            if(check == WriteCheckNoAnswer) {
                misses += said_yes; // it may have been written, too
                if(bank == EPCBank && !uhf_worker_stopping(uhf_worker) &&
                   find_half_written(uhf_worker, uhf_tag_from, uhf_tag_des) &&
                   has_new_epc(&uhf_tag_des->epc, &uhf_tag_from->epc)) {
                    // Done. Writing it again could reach another tag that this EPC calls, too.
                    start += part;
                    continue;
                }
            }
            if(password_denied(uhf_worker, status, &uhf_worker->denials)) continue;
            // some tags claim success for a locked bank, and change nothing
            said_no = said_no || (check == WriteCheckDifferent && said_yes);
        }
        // locked, read-only or too short: trying forever won't change that
        if(!said_no) continue;
        change_write_link(uhf_worker);
        if(++refusals < UHF_WORKER_WRITE_MAX_REFUSALS) continue;
        if(bank == RFUBank && size > 2 * UHF_PASSWORD_BYTES) {
            // The target's RFU bank is shorter than the source's: keep just the passwords.
            // Some chips say that it is locked there; if it really is, they refuse these, too.
            word_limit = UHF_WORKER_RFU_PASSWORD_WORDS;
            size = 2 * UHF_PASSWORD_BYTES;
            refusals = 0;
            continue;
        }
        uhf_worker->refused |= mask;
        if(!said_locked && status == M100MemoryOverrun) uhf_worker->too_big |= mask;
        // makers lock the TID for good, so there is no point in asking for a password
        if(said_locked && bank != TIDBank && !uhf_worker->module->access_pwd) {
            uhf_worker->needs_pwd = true;
        }
        return;
    }
    if(size) uhf_worker->written |= mask;
}

// Make a bank of the tag the same as in data, which gets changed to fit the tag.
static void copy_bank(
    UHFWorker* uhf_worker,
    WriteMask mask,
    BankType bank,
    UHFTag* data,
    UHFTag* uhf_tag_des) {
    if(!writes_bank(uhf_worker, data, mask)) return;
    if(bank != EPCBank) {
        UHFBank* new = uhf_tag_get_bank(data, bank);
        const UHFBank* old = uhf_tag_get_bank(uhf_tag_des, bank);
        // An empty User bank is one without data, but passwords and TIDs that aren't there
        // were never read or entered
        bool clear_rest = bank == UserBank && !data->user_unread;
        if(!new->size && !clear_rest) return;
        UHFTagChip chip;
        if(clear_rest && uhf_tag_get_chip(uhf_tag_des, &chip) &&
           uhf_tag_chip_has_temperature(&chip)) {
            clear_rest = false; // that would erase the sensor's calibration
        }
        bool all_read = read_old_bank(uhf_worker, uhf_tag_des, bank);
        if(uhf_worker_stopping(uhf_worker)) return;
        // passwords that can't be read look like an empty bank
        if(all_read && (old->size || bank != RFUBank)) {
            if(!fit_bank(new, old, bank, clear_rest)) {
                uhf_worker->refused |= mask;
                uhf_worker->too_big |= mask;
                return;
            }
            if(new->size <= old->size && !memcmp(new->data, old->data, new->size)) {
                if(new->size) uhf_worker->written |= mask;
                return;
            }
        }
    }
    write_bank(uhf_worker, mask, bank, data, uhf_tag_des);
}

// Note a tag that answered. Returns NULL if there are too many.
static UHFNearTag* add_near_tag(UHFWorker* uhf_worker, const UHFEpc* epc) {
    for(size_t i = 0; i < uhf_worker->near_count; i++) {
        if(uhf_epc_equal(&uhf_worker->near[i].epc, epc)) return &uhf_worker->near[i];
    }
    if(uhf_worker->near_count == UHF_WORKER_NEAR_TAGS_MAX) return NULL;
    UHFNearTag* tag = &uhf_worker->near[uhf_worker->near_count++];
    *tag = (UHFNearTag){.epc = *epc};
    return tag;
}

static bool is_closer(const UHFNearTag* tag, const UHFNearTag* other) {
    const float lead =
        (float)tag->rssi_sum / tag->heard - (float)other->rssi_sum / other->heard; // dB
    const float times = (float)tag->heard / other->heard;
    return lead >= UHF_WORKER_WRITE_LEAD_MIN && lead + 2 * times >= UHF_WORKER_WRITE_SCORE;
}

static void put_first(UHFWorker* uhf_worker, size_t tag) {
    const UHFNearTag first = uhf_worker->near[tag];
    uhf_worker->near[tag] = uhf_worker->near[0];
    uhf_worker->near[0] = first;
}

// Put the tag first that is probably the closest: strong, and heard often.
static void pick_likely_tag(UHFWorker* uhf_worker) {
    size_t best = 0;
    int32_t best_score = INT32_MIN;
    for(size_t i = 0; i < uhf_worker->near_count; i++) {
        const UHFNearTag* tag = &uhf_worker->near[i];
        const int32_t score = tag->rssi_sum / tag->heard + tag->heard;
        if(score <= best_score) continue;
        best = i;
        best_score = score;
    }
    put_first(uhf_worker, best);
}

// Put the strongest tag first. Returns whether it is clearly the closest, so that it must be
// the one that the user means.
static bool pick_closest_tag(UHFWorker* uhf_worker, uint32_t min_heard) {
    UHFNearTag* near = uhf_worker->near;
    size_t best = 0;
    for(size_t i = 1; i < uhf_worker->near_count; i++) {
        if(!near[i].heard) continue;
        if(!near[best].heard ||
           near[i].rssi_sum * near[best].heard > near[best].rssi_sum * near[i].heard) {
            best = i;
        }
    }
    put_first(uhf_worker, best);
    const UHFNearTag closest = near[0];
    if(closest.heard < min_heard) return false;
    for(size_t i = 1; i < uhf_worker->near_count; i++) {
        // calling the closest one would call this one, too
        if(m100_select_matches(&closest.epc, &near[i].epc)) return false;
        if(near[i].heard && !is_closer(&closest, &near[i])) return false;
    }
    return true;
}

// Wait for a tag, and find out which one to write to: the only one, or unless it has to be
// alone, one that is much closer than the others. For reading, a good guess will do.
static UHFWorkerEvent find_near_tag(UHFWorker* uhf_worker, bool alone, UHFTag** uhf_tag) {
    const uint32_t look_ms = alone ? UHF_WORKER_ALONE_LOOK_MS : UHF_WORKER_WRITE_LOOK_MS;
    const bool reading = uhf_worker->state == UHFWorkerStateDetectSingle;
    const uint32_t look_max_ms = reading ? UHF_WORKER_READ_LOOK_MAX_MS :
                                           UHF_WORKER_WRITE_LOOK_MAX_MS;
    *uhf_tag = uhf_tag_alloc();
    uhf_worker->near_count = 0;
    uint32_t start = furi_get_tick();
    size_t answers = 0; // in a row
    bool too_many = false;
    bool found = false;
    set_link(uhf_worker);
    while(!found && !too_many && !uhf_worker_stopping(uhf_worker)) {
        UHFEpc epc;
        int8_t rssi;
        if(m100_single_poll(uhf_worker->module, &epc, &rssi) == M100SuccessResponse) {
            if(!uhf_worker->near_count) start = furi_get_tick();
            UHFNearTag* tag = add_near_tag(uhf_worker, &epc);
            if(tag) {
                tag->rssi_sum += rssi;
                tag->heard++;
                tag->link = uhf_worker->link;
            }
            too_many = (!tag && !reading) || (alone && uhf_worker->near_count > 1);
            answers++;
        } else {
            answers = 0;
        }
        // Each tag answers best on other channels, so don't stay for long
        if(answers % UHF_WORKER_WRITE_LOOK_ANSWERS == 0) change_link(uhf_worker);
        const uint32_t looked = furi_get_tick() - start;
        if(too_many || !uhf_worker->near_count || looked < furi_ms_to_ticks(look_ms)) continue;
        const bool last = looked >= furi_ms_to_ticks(look_max_ms);
        found =
            pick_closest_tag(uhf_worker, UHF_WORKER_WRITE_MIN_HEARD / (last || reading ? 2 : 1));
        if(found || !last) continue;
        // a weak signal, but there is nothing else around
        found = reading || uhf_worker->near_count == 1;
        if(reading) pick_likely_tag(uhf_worker);
        too_many = !found;
    }
    if(uhf_worker_stopping(uhf_worker)) return UHFWorkerEventAborted;
    if(!found) return UHFWorkerEventManyTags;
    uhf_tag_set_epc_id(*uhf_tag, &uhf_worker->near[0].epc);
    uhf_worker->link = uhf_worker->near[0].link;
    return UHFWorkerEventSuccess;
}

UHFWorkerEvent read_single_card(UHFWorker* uhf_worker) {
    UHFTag* uhf_tag;
    UHFWorkerEvent event = find_near_tag(uhf_worker, false, &uhf_tag);
    if(event != UHFWorkerEventSuccess) {
        uhf_tag_free(uhf_tag);
        return event;
    }
    uhf_tag_wrapper_set_tag(uhf_worker->uhf_tag_wrapper, uhf_tag);
    bool all_read;
    return read_selected_banks(uhf_worker, uhf_tag, &all_read);
}

UHFWorkerEvent write_single_card(UHFWorker* uhf_worker) {
    UHFTag* from = uhf_worker->uhf_tag_wrapper->uhf_tag;
    UHFTag* des;
    if(from == NULL) return UHFWorkerEventFail;
    uhf_worker->written = uhf_worker->refused = uhf_worker->too_big = 0;
    uhf_worker->needs_pwd = false;
    UHFWorkerEvent event = find_near_tag(uhf_worker, false, &des);
    if(event == UHFWorkerEventSuccess) {
        UHFTag* data = uhf_tag_alloc();
        *data = *from;
        if(begin_access(uhf_worker) && select_tag(uhf_worker, des)) {
            read_old_bank(uhf_worker, des, TIDBank); // tells the chip
            // A bank that the tag refuses is no reason not to write the rest. The EPC goes
            // last: until then the tag answers to its old one.
            copy_bank(uhf_worker, WRITE_USER, UserBank, data, des);
            copy_bank(uhf_worker, WRITE_TID, TIDBank, data, des);
            copy_bank(uhf_worker, WRITE_RFU, RFUBank, data, des);
            copy_bank(uhf_worker, WRITE_EPC, EPCBank, data, des);
        }
        event = uhf_worker_stopping(uhf_worker) ? UHFWorkerEventAborted :
                !uhf_worker->refused            ? UHFWorkerEventSuccess :
                uhf_worker->needs_pwd           ? UHFWorkerEventLocked :
                                                  UHFWorkerEventFail;
        uhf_tag_free(data);
        // a multi-read may still have the old data
        uhf_tag_list_set_unread(uhf_worker->tag_list, &des->epc);
        uhf_tag_list_set_unread(uhf_worker->tag_list, &from->epc);
    }
    if(des) uhf_tag_free(des);
    return event;
}

// Look for the current tag, and get ready to change it if it is the only one around.
static UHFWorkerEvent access_current_tag(UHFWorker* uhf_worker) {
    UHFTag* current = uhf_worker->uhf_tag_wrapper->uhf_tag;
    UHFTag* uhf_tag;
    UHFWorkerEvent event = find_near_tag(uhf_worker, true, &uhf_tag);
    if(event == UHFWorkerEventSuccess) {
        if(!uhf_epc_equal(&uhf_tag->epc, &current->epc)) {
            event = UHFWorkerEventFail;
        } else if(!begin_access(uhf_worker) || !select_tag(uhf_worker, current)) {
            event = UHFWorkerEventAborted;
        }
        set_link(uhf_worker);
    }
    if(uhf_tag) uhf_tag_free(uhf_tag);
    return event;
}

// Kill the current tag, if it is the only one around. A tag that gets a wrong password goes
// silent for a moment, a killed one for good.
static UHFWorkerEvent kill_tag(UHFWorker* uhf_worker) {
    UHFWorkerEvent event = access_current_tag(uhf_worker);
    if(event != UHFWorkerEventSuccess) return event;
    UHFTag* uhf_tag = uhf_worker->uhf_tag_wrapper->uhf_tag;
    M100Module* module = uhf_worker->module;
    module->access_pwd = 0; // a wrong one closes the TID
    // copies of a tag look like one, except for the TID
    const UHFBank* tid = &uhf_tag->tid;
    size_t silent = 0;
    for(size_t same = 0; tid->size && same < UHF_WORKER_KILL_TID_READS;) {
        WriteCheck check = check_words(uhf_worker, uhf_tag, TIDBank, 0, tid->data, tid->size);
        if(uhf_worker_stopping(uhf_worker)) return UHFWorkerEventAborted;
        if(check == WriteCheckSame) {
            same++;
        } else if(check != WriteCheckNoAnswer) {
            return UHFWorkerEventFail;
        } else if(++silent > UHF_WORKER_KILL_TID_READS) {
            return UHFWorkerEventNoAnswer;
        }
    }
    for(size_t i = 0; i < UHF_WORKER_KILL_TRIES && !uhf_worker_stopping(uhf_worker); i++) {
        set_write_link(uhf_worker);
        M100ResponseType status = m100_kill(module, uhf_tag, uhf_worker->kill_pwd);
        if(status == M100SuccessResponse) return UHFWorkerEventSuccess;
        if(tag_refused(status)) return UHFWorkerEventFail;
        next_write_link(uhf_worker);
    }
    // is it still there, or did the answer to the kill get lost?
    uint8_t pc[] = {uhf_tag->epc.pc >> 8, uhf_tag->epc.pc & 0xFF};
    WriteCheck check = check_words(uhf_worker, uhf_tag, EPCBank, 1, pc, sizeof(pc));
    if(uhf_worker_stopping(uhf_worker)) return UHFWorkerEventAborted;
    return check == WriteCheckNoAnswer ? UHFWorkerEventNoAnswer : UHFWorkerEventFail;
}

// Reading word 4 of the RFU bank lights the LED of some Kiloway tags, so keep doing that.
// The callback tells whenever the tag starts (Success) or stops (Fail) answering.
static UHFWorkerEvent flash_led(UHFWorker* uhf_worker) {
    if(!begin_access(uhf_worker) ||
       !select_tag(uhf_worker, uhf_worker->uhf_tag_wrapper->uhf_tag)) {
        return UHFWorkerEventAborted;
    }
    bool answering = false;
    size_t misses = 0;
    set_link(uhf_worker);
    while(!uhf_worker_stopping(uhf_worker)) {
        const uint8_t* data;
        size_t size;
        M100ResponseType status = m100_read_words(
            uhf_worker->module,
            uhf_worker->uhf_tag_wrapper->uhf_tag,
            RFUBank,
            UHF_WORKER_LED_WORD,
            1,
            &data,
            &size);
        password_denied(uhf_worker, status, &uhf_worker->denials);
        bool answered = status == M100SuccessResponse || tag_refused(status);
        misses = answered ? 0 : misses + 1;
        if(answered) {
            keep_link(uhf_worker);
        } else {
            next_link(uhf_worker);
        }
        if(answered != answering && (answered || misses >= UHF_WORKER_LED_MAX_MISSES)) {
            answering = answered;
            uhf_worker->callback(
                answering ? UHFWorkerEventSuccess : UHFWorkerEventFail, uhf_worker->ctx);
        }
    }
    return UHFWorkerEventAborted;
}

// Read words of the current tag, trying again a few times.
static bool read_words(
    UHFWorker* uhf_worker,
    BankType bank,
    uint16_t address,
    uint16_t* words,
    size_t count) {
    for(size_t i = 0; i < UHF_WORKER_SENSOR_TRIES && !uhf_worker_stopping(uhf_worker); i++) {
        const uint8_t* data;
        size_t size;
        M100ResponseType status = m100_read_words(
            uhf_worker->module,
            uhf_worker->uhf_tag_wrapper->uhf_tag,
            bank,
            address,
            count,
            &data,
            &size);
        password_denied(uhf_worker, status, &uhf_worker->denials);
        if(status != M100SuccessResponse || size < count * 2) {
            next_link(uhf_worker);
            continue;
        }
        keep_link(uhf_worker);
        for(size_t word = 0; word < count; word++) {
            words[word] = data[word * 2] << 8 | data[word * 2 + 1];
        }
        return true;
    }
    return false;
}

// Temperature of an NMV2D, following the maker's application note AN202101: read the
// calibration words, have the tag do some writes to set up its power supply, then average
// a number of sensor readings without the lowest and highest.
static UHFWorkerEvent read_temperature(UHFWorker* uhf_worker) {
    UHFWorkerEvent event = access_current_tag(uhf_worker);
    if(event != UHFWorkerEventSuccess) return event;
    uint16_t calibration[3];
    uint16_t first_word;
    if(!read_words(uhf_worker, UserBank, UHF_WORKER_SENSOR_CALIBRATION, calibration, 3) ||
       !read_words(uhf_worker, UserBank, 0, &first_word, 1)) {
        return UHFWorkerEventFail;
    }
    // The note writes zeros to User word 0. Writing back what it holds does the same job
    // without losing data.
    size_t writes = 0;
    for(size_t i = 0; writes < UHF_WORKER_SENSOR_WRITES && i < UHF_WORKER_SENSOR_TRIES; i++) {
        if(uhf_worker_stopping(uhf_worker)) return UHFWorkerEventAborted;
        bool written = m100_write_word(
                           uhf_worker->module,
                           uhf_worker->uhf_tag_wrapper->uhf_tag,
                           UserBank,
                           0,
                           first_word) == M100SuccessResponse;
        writes = written ? writes + 1 : 0; // they have to be in a row
        if(written) {
            keep_link(uhf_worker);
        } else {
            next_link(uhf_worker);
        }
    }
    if(writes < UHF_WORKER_SENSOR_WRITES) return UHFWorkerEventFail;

    uint32_t sum = 0;
    uint16_t lowest = UINT16_MAX, highest = 0;
    size_t readings = 0;
    for(size_t i = 0; readings < UHF_WORKER_SENSOR_READINGS && i < UHF_WORKER_SENSOR_TRIES; i++) {
        uint16_t code;
        if(!read_words(uhf_worker, RFUBank, UHF_WORKER_SENSOR_WORD, &code, 1)) break;
        code &= UHF_WORKER_SENSOR_CODE_MASK;
        if(!code) continue; // not a reading
        sum += code;
        lowest = MIN(lowest, code);
        highest = MAX(highest, code);
        readings++;
    }
    if(uhf_worker_stopping(uhf_worker)) return UHFWorkerEventAborted;
    if(readings < UHF_WORKER_SENSOR_READINGS) return UHFWorkerEventFail;
    uhf_worker->temperature = uhf_tag_chip_temperature(
        calibration[0],
        calibration[1],
        calibration[2],
        (float)(sum - lowest - highest) / (readings - 2));
    return UHFWorkerEventSuccess;
}

int32_t uhf_worker_task(void* ctx) {
    UHFWorker* uhf_worker = ctx;
    UHFWorkerEvent event;
    // left over if the module missed the command at the end of the last run
    if(uhf_worker->state != UHFWorkerStateVerify) end_access(uhf_worker);
    switch(uhf_worker->state) {
    case UHFWorkerStateVerify:
        event = verify_module_connected(uhf_worker);
        break;
    case UHFWorkerStateDetectSingle:
        event = read_single_card(uhf_worker);
        break;
    case UHFWorkerStateReadSelected:
        event = read_target_card(uhf_worker);
        break;
    case UHFWorkerStateDetectMultiple:
        event = inventory(uhf_worker);
        break;
    case UHFWorkerStateWriteSingle:
        event = write_single_card(uhf_worker);
        break;
    case UHFWorkerStateFlashLed:
        event = flash_led(uhf_worker);
        break;
    case UHFWorkerStateKillTag:
        event = kill_tag(uhf_worker);
        break;
    case UHFWorkerStateReadTemperature:
        event = read_temperature(uhf_worker);
        break;
    default:
        return 0;
    }
    end_access(uhf_worker);
    uhf_worker->callback(event, uhf_worker->ctx);
    return 0;
}

UHFWorker* uhf_worker_alloc() {
    UHFWorker* uhf_worker = (UHFWorker*)malloc(sizeof(UHFWorker));
    *uhf_worker = (UHFWorker){0};
    uhf_worker->thread =
        furi_thread_alloc_ex("UHFWorker", UHF_WORKER_STACK_SIZE, uhf_worker_task, uhf_worker);
    uhf_worker->module = m100_module_alloc();
    uhf_worker->tag_list = uhf_tag_list_alloc();
    uhf_worker->state = UHFWorkerStateNone;
    uhf_worker->power = uhf_worker->module->transmitting_power;
    // usual lengths: 96-bit TID, no User memory, just the two passwords in RFU
    uhf_worker->bank_hints[0] = 6;
    uhf_worker->bank_hints[1] = 0;
    uhf_worker->bank_hints[2] = UHF_WORKER_RFU_PASSWORD_WORDS;
    return uhf_worker;
}

void uhf_worker_change_state(UHFWorker* worker, UHFWorkerState state) {
    worker->state = state;
}

void uhf_worker_set_target(UHFWorker* worker, const UHFEpc* epc, bool from_list) {
    worker->target = *epc;
    worker->target_from_list = from_list;
}

void uhf_worker_start(
    UHFWorker* uhf_worker,
    UHFWorkerState state,
    UHFWorkerCallback callback,
    void* ctx) {
    uhf_worker->state = state;
    uhf_worker->callback = callback;
    uhf_worker->ctx = ctx;
    furi_thread_start(uhf_worker->thread);
}

void uhf_worker_stop(UHFWorker* uhf_worker) {
    furi_assert(uhf_worker);
    furi_assert(uhf_worker->thread);

    if(furi_thread_get_state(uhf_worker->thread) != FuriThreadStateStopped) {
        uhf_worker_change_state(uhf_worker, UHFWorkerStateStop);
        furi_thread_join(uhf_worker->thread);
    }
}

void uhf_worker_free(UHFWorker* uhf_worker) {
    furi_assert(uhf_worker);
    furi_thread_free(uhf_worker->thread);
    m100_module_free(uhf_worker->module);
    uhf_tag_list_free(uhf_worker->tag_list);
    free(uhf_worker);
}
