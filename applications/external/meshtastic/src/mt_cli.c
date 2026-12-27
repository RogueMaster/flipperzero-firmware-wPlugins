// SPDX-License-Identifier: GPL-3.0-only
#include "mt_cli.h"
#include "mt_mem.h"
#include "mt_prof.h"
#include "mt_settings.h"

#include <cli/cli.h>
#include <stdlib.h>
#include <toolbox/args.h>

#define MT_CLI_COMMAND "mesh"

struct MtCli {
    MtModel* model;
    MtProto* proto;
    CliRegistry* registry;
    FuriMutex* running; // held while the command runs, so free can wait for it
};

static void mt_cli_usage(void) {
    printf("mesh send <text>            to everyone on the primary channel\r\n"
           "mesh ch <0-7> <text>        to everyone on that channel\r\n"
           "mesh dm <name|!id> <text>   to one node, by short name or id\r\n"
           "mesh nodes                  the nodes the radio knows\r\n"
#if MT_DEV
           "mesh prof [reset]           where the time goes, since the last reset\r\n"
           "mesh mem                    where the heap goes\r\n"
#endif
           "mesh baud <speed>           the serial line's speed, until the app closes\r\n");
}

#if MT_DEV
// A heap block's cost: the allocator's 8-byte header, rounded up to 8.
static uint32_t mt_cli_block(uint32_t bytes) {
    return (bytes + 8 + 7) & ~7UL;
}

static void mt_cli_mem(MtCli* cli) {
    printf("at start, as each part was allocated:\r\n");
    int32_t sum = 0;
    for(uint8_t i = 0; i < mt_mem.count; i++) {
        printf("  %-30s %6ld\r\n", mt_mem.part[i].name, mt_mem.part[i].bytes);
        sum += mt_mem.part[i].bytes;
    }
    printf("  %-30s %6ld\r\n", "(sum)", sum);

    uint32_t groups = 0, nodes_bytes = 0, msg_count = 0, msg_bytes = 0;
    mt_model_lock(cli->model);
    for(size_t i = 0; i < MT_MAX_NODES / MT_NODE_GROUP; i++) {
        if(cli->model->node_groups[i]) {
            groups++;
            nodes_bytes += mt_cli_block(sizeof(MtNode) * MT_NODE_GROUP);
        }
    }
    for(size_t i = 0; i < MT_MAX_MESSAGES; i++) {
        const MtMessage* msg = cli->model->messages[i];
        if(msg) {
            msg_count++;
            msg_bytes += mt_cli_block(sizeof(MtMessage) + strlen(msg->text) + 1);
        }
    }
    uint16_t node_count = cli->model->node_count;
    uint32_t emoji_used = 0, emoji_groups = 0;
    for(size_t g = 0; g < MT_EMOJI_GROUPS; g++) {
        const MtEmojiNames* group = cli->model->emoji_groups[g];
        if(!group) continue;
        emoji_groups++;
        for(size_t i = 0; i < MT_EMOJI_GROUP; i++) {
            if(group[i].num) emoji_used++;
        }
    }
    uint16_t emoji_dropped = cli->model->emoji_dropped;
    mt_model_unlock(cli->model);

    printf("now:\r\n");
    printf(
        "  %-30s %6lu  (%u nodes, %lu of %u groups of %u x %u B)\r\n",
        "node table",
        nodes_bytes,
        node_count,
        groups,
        MT_MAX_NODES / MT_NODE_GROUP,
        MT_NODE_GROUP,
        (unsigned)sizeof(MtNode));
    printf(
        "  %-30s %6lu  (%lu nodes, %lu blocks of %u, %u dropped for room)\r\n",
        "emoji names",
        emoji_groups * mt_cli_block(sizeof(MtEmojiNames) * MT_EMOJI_GROUP),
        emoji_used,
        emoji_groups,
        MT_EMOJI_GROUP,
        emoji_dropped);
    printf("  %-30s %6lu  (%lu of %u)\r\n", "messages", msg_bytes, msg_count, MT_MAX_MESSAGES);
    printf(
        "  %-30s %6lu  (of %lu)\r\n",
        "worker stack never used",
        mt_proto_worker_stack_free(cli->proto),
        mt_proto_worker_stack());
    if(mt_mem.app_thread) {
        printf(
            "  %-30s %6lu\r\n",
            "app stack never used",
            (uint32_t)furi_thread_get_stack_space(mt_mem.app_thread));
    }
    printf(
        "heap: %u free at start, %u now, %u at least since boot\r\n",
        (unsigned)mt_mem.start_free,
        (unsigned)memmgr_get_free_heap(),
        (unsigned)memmgr_get_minimum_free_heap());
}

#endif

static void mt_cli_send(MtCli* cli, uint32_t to, uint8_t channel, FuriString* text) {
    furi_string_trim(text);
    size_t len = furi_string_size(text);
    if(len == 0) {
        printf("Nothing to send\r\n");
        return;
    }
    if(len >= MT_MESSAGE_LEN) {
        printf("Too long: %u bytes, %u at most\r\n", (unsigned)len, MT_MESSAGE_LEN - 1);
        return;
    }
    mt_model_lock(cli->model);
    bool ready = cli->model->link == MtLinkReady;
    mt_model_unlock(cli->model);
    if(!ready) {
        printf("No radio yet\r\n");
        return;
    }
    if(mt_proto_send_text(cli->proto, to, channel, furi_string_get_cstr(text))) {
        printf("Sent\r\n");
    } else {
        printf("Busy: too many messages are waiting to go out\r\n");
    }
}

// A node by "!a1b2c3d4" or its short name (any case); 0 when there is none.
static uint32_t mt_cli_node(MtCli* cli, const char* who) {
    if(who[0] == '!') {
        char* end;
        uint32_t num = strtoul(who + 1, &end, 16);
        return *end == '\0' ? num : 0;
    }
    uint32_t num = 0;
    mt_model_lock(cli->model);
    for(uint16_t i = 0; i < cli->model->node_count; i++) {
        const MtNode* node = mt_model_node(cli->model, i);
        if(strcasecmp(node->short_name, who) == 0) {
            num = node->num;
            break;
        }
    }
    mt_model_unlock(cli->model);
    return num;
}

static void mt_cli_nodes(MtCli* cli, PipeSide* pipe) {
    // One at a time: the lock is not held while a line goes out over USB.
    for(uint16_t i = 0;; i++) {
        mt_model_lock(cli->model);
        bool more = i < cli->model->node_count;
        MtNode node = {0};
        if(more) node = *mt_model_node(cli->model, i);
        mt_model_unlock(cli->model);
        if(!more || cli_is_pipe_broken_or_is_etx_next_char(pipe)) break;
        printf("!%08lx  %-4s  %s\r\n", (unsigned long)node.num, node.short_name, node.long_name);
    }
}

#if MT_DEV
// Copy first: the counters keep moving while the lines go out.
static void mt_cli_prof(MtModel* model) {
    MtProf p;
    FURI_CRITICAL_ENTER();
    p = mt_prof;
    FURI_CRITICAL_EXIT();
    uint32_t ms = furi_get_tick() - p.since;
    if(ms == 0) ms = 1;
    uint64_t budget = (uint64_t)SystemCoreClock / 1000 * ms; // cycles in the window
    mt_model_lock(model);
    uint32_t rx_bytes = model->rx_bytes - p.rx_base, noise = model->noise_bytes,
             nodes = model->node_count;
    mt_model_unlock(model);
    printf(
        "%lu.%lus  %lu nodes  rx %lu B (%lu B/s)  noise %lu  dropped %lu  uart errors %lu  wakes %lu/s\r\n",
        ms / 1000,
        (ms % 1000) / 100,
        nodes,
        rx_bytes,
        (uint32_t)((uint64_t)rx_bytes * 1000 / ms),
        noise,
        p.rx_dropped,
        p.rx_errors,
        (uint32_t)((uint64_t)p.wakes * 1000 / ms));
    printf(
        "%-14s %8s %7s %8s %8s %6s\r\n", "section", "calls", "/s", "avg cyc", "max cyc", "%cpu");
    for(int i = 0; i < MtProfCount; i++) {
        const MtProfSlot* s = &p.slot[i];
        if(!s->calls) continue;
        uint32_t permille = (uint32_t)(s->cycles * 1000 / budget);
        printf(
            "%-14s %8lu %7lu %8lu %8lu %3lu.%lu\r\n",
            mt_prof_name(i),
            s->calls,
            (uint32_t)((uint64_t)s->calls * 1000 / ms),
            (uint32_t)(s->cycles / s->calls),
            s->max,
            permille / 10,
            permille % 10);
    }
}

#endif

static void mt_cli_execute(PipeSide* pipe, FuriString* args, void* context) {
    MtCli* cli = context;
    furi_mutex_acquire(cli->running, FuriWaitForever);
    FuriString* word = furi_string_alloc();
    if(!args_read_string_and_trim(args, word)) {
        mt_cli_usage();
    } else if(furi_string_equal(word, "send")) {
        mt_cli_send(cli, MT_BROADCAST, 0, args);
    } else if(furi_string_equal(word, "ch")) {
        int channel;
        if(args_read_int_and_trim(args, &channel) && channel >= 0 && channel < MT_MAX_CHANNELS) {
            mt_cli_send(cli, MT_BROADCAST, (uint8_t)channel, args);
        } else {
            mt_cli_usage();
        }
    } else if(furi_string_equal(word, "dm")) {
        if(args_read_string_and_trim(args, word)) {
            uint32_t to = mt_cli_node(cli, furi_string_get_cstr(word));
            if(to) {
                mt_cli_send(cli, to, 0, args);
            } else {
                printf("No node \"%s\" (see: mesh nodes)\r\n", furi_string_get_cstr(word));
            }
        } else {
            mt_cli_usage();
        }
    } else if(furi_string_equal(word, "nodes")) {
        mt_cli_nodes(cli, pipe);
    } else if(furi_string_equal(word, "baud")) {
        int baud = 0;
        bool known = false;
        if(args_read_int_and_trim(args, &baud)) {
            for(size_t i = 0; i < MT_BAUD_COUNT; i++) {
                if(mt_bauds[i] == (uint32_t)baud) known = true;
            }
        }
        if(known) {
            mt_proto_set_baud(cli->proto, (uint32_t)baud);
            printf("Now at %d baud (Settings: Baud keeps one)\r\n", baud);
        } else {
            printf("One of: 9600 19200 38400 57600 115200 230400\r\n");
        }
#if MT_DEV
    } else if(furi_string_equal(word, "mem")) {
        mt_cli_mem(cli);
    } else if(furi_string_equal(word, "prof")) {
        if(args_read_string_and_trim(args, word) && furi_string_equal(word, "reset")) {
            mt_prof_reset();
            mt_model_lock(cli->model);
            mt_prof.rx_base = cli->model->rx_bytes;
            mt_model_unlock(cli->model);
            printf("Reset\r\n");
        } else {
            mt_cli_prof(cli->model);
        }
#endif
    } else {
        mt_cli_usage();
    }
    furi_string_free(word);
    furi_mutex_release(cli->running);
}

MtCli* mt_cli_alloc(MtModel* model, MtProto* proto) {
    MtCli* cli = malloc(sizeof(MtCli));
    cli->model = model;
    cli->proto = proto;
    cli->running = furi_mutex_alloc(FuriMutexTypeNormal);
    cli->registry = furi_record_open(RECORD_CLI);
    // Parallel safe: it has to run while an app (this one) is open.
    cli_registry_add_command(
        cli->registry, MT_CLI_COMMAND, CliCommandFlagParallelSafe, mt_cli_execute, cli);
    return cli;
}

void mt_cli_free(MtCli* cli) {
    cli_registry_delete_command(cli->registry, MT_CLI_COMMAND);
    furi_record_close(RECORD_CLI);
    // A command that had started before it was deleted finishes first.
    furi_mutex_acquire(cli->running, FuriWaitForever);
    furi_mutex_release(cli->running);
    furi_mutex_free(cli->running);
    free(cli);
}
