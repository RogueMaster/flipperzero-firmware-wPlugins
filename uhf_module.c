#include "uhf_module.h"
#include "uhf_module_cmd.h"

#define M100_REPLY_TIMEOUT_MS      300U
#define M100_HEADER_SIZE           5U
#define M100_FRAME_OVERHEAD        (M100_HEADER_SIZE + 2U)
// header + access pwd/bank/addr/word count + crc/pc + bank data + checksum/end
#define M100_WRITE_CMD_MAX         (M100_HEADER_SIZE + 9U + 4U + UHF_BANK_MAX_BYTES + 2U)
// header + select params + mask + checksum/end
#define M100_SELECT_CMD_MAX        (M100_HEADER_SIZE + 7U + M100_SELECT_MASK_MAX_BYTES + 2U)
// Mask length is a single byte holding the bit count.
#define M100_SELECT_MASK_MAX_BYTES 31U
// Frame type byte
#define M100_TYPE_RESPONSE         0x01
#define M100_TYPE_NOTIFICATION     0x02
// Command byte of an error response
#define M100_CMD_ERROR             0xFF
// Error codes: the module's own, or an error reported by the tag. Those are Gen2 codes
// in the low nibble, with the failed operation (read, write, lock, kill) in the high one.
#define M100_ERROR_ACCESS_DENIED   0x16
#define M100_ERROR_GEN2_READ       0xA0
#define M100_ERROR_GEN2_KILL       0xD0
#define M100_GEN2_MEMORY_LOCKED    0x04
#define M100_GEN2_LOW_POWER        0x0B
// Power is exchanged in units of 0.01 dBm
#define M100_POWER_SCALE           100U
#define M100_STOP_RETRIES          3U

// Accumulate into a linear frame, using the same deadline for the header and payload.
static bool
    m100_receive_until(UHFUart* uart, size_t size, uint32_t start_tick, uint32_t timeout_ms) {
    Buffer* buffer = uart->buffer;
    const uint32_t timeout = furi_ms_to_ticks(timeout_ms);
    while(buffer->size < size) {
        uint32_t elapsed = furi_get_tick() - start_tick;
        if(elapsed >= timeout) return false;
        size_t received = furi_stream_buffer_receive(
            uart->rx_stream, buffer->data + buffer->size, size - buffer->size, timeout - elapsed);
        if(!received) return false;
        buffer->size += received;
    }
    return true;
}

// Receive one complete, checksummed frame into the UART buffer.
static M100ResponseType
    m100_receive_frame(UHFUart* uart, uint32_t start_tick, uint32_t timeout_ms) {
    Buffer* buffer = uart->buffer;
    for(;;) {
        uhf_buffer_reset(buffer);
        if(!m100_receive_until(uart, 1, start_tick, timeout_ms)) return M100EmptyResponse;
        uint8_t* data = buffer->data;
        if(data[0] != FRAME_START) continue;
        if(!m100_receive_until(uart, M100_HEADER_SIZE, start_tick, timeout_ms)) {
            return M100ValidationFail;
        }
        size_t length = M100_FRAME_OVERHEAD + ((size_t)data[3] << 8) + data[4];
        if(length > buffer->capacity ||
           !m100_receive_until(uart, length, start_tick, timeout_ms)) {
            return M100ValidationFail;
        }
        if(data[length - 1] != FRAME_END) return M100ValidationFail;
        if(checksum(data + 1, length - 3) != data[length - 2]) return M100ChecksumFail;
        return M100SuccessResponse;
    }
}

static M100ResponseType
    setup_and_send_rx(M100Module* module, const uint8_t* cmd, size_t cmd_length) {
    UHFUart* uart = module->uart;
    furi_stream_buffer_reset(uart->rx_stream);
    uhf_uart_send_wait(uart, cmd, cmd_length);
    uint32_t start_tick = furi_get_tick();
    for(;;) {
        M100ResponseType rp_type = m100_receive_frame(uart, start_tick, M100_REPLY_TIMEOUT_MS);
        if(rp_type != M100SuccessResponse) return rp_type;
        uint8_t* data = uart->buffer->data;
        size_t length = uart->buffer->size;
        if(data[1] != M100_TYPE_RESPONSE && data[1] != M100_TYPE_NOTIFICATION) continue;
        if(data[2] != cmd[2] && data[2] != M100_CMD_ERROR) continue;
        // A late identification reply can belong to the previous selector.
        if(data[2] == CMD_HW_VERSION.cmd[2] &&
           (length <= M100_FRAME_OVERHEAD || data[5] != cmd[5]))
            continue;
        return M100SuccessResponse;
    }
}

// Send a command whose reply is a single status byte, 0x00 on success.
static bool m100_send_simple(M100Module* module, const uint8_t* cmd, size_t cmd_length) {
    if(setup_and_send_rx(module, cmd, cmd_length) != M100SuccessResponse) return false;
    Buffer* buffer = module->uart->buffer;
    return buffer->data[2] == cmd[2] && buffer->size > M100_FRAME_OVERHEAD &&
           buffer->data[5] == 0x00;
}

// Classify an error response (command byte 0xFF) to a command for uhf_tag.
static M100ResponseType m100_error_response(Buffer* buffer, UHFTag* uhf_tag) {
    uint8_t code = buffer->size > M100_FRAME_OVERHEAD ? buffer->data[5] : 0;
    // after the code come the length, PC and EPC of the tag, if there was one: it can be
    // another tag that answered
    size_t epc_size = uhf_tag_get_epc_size(uhf_tag);
    if(buffer->size > M100_FRAME_OVERHEAD + 1U &&
       (buffer->data[6] != 2U + epc_size ||
        memcmp(buffer->data + 9, uhf_tag_get_epc(uhf_tag), epc_size) != 0)) {
        return M100ValidationFail;
    }
    if(code == M100_ERROR_ACCESS_DENIED) return M100AccessDenied;
    uint8_t operation = code & 0xF0;
    if(operation >= M100_ERROR_GEN2_READ && operation <= M100_ERROR_GEN2_KILL) {
        uint8_t gen2_code = code & 0x0F;
        if(gen2_code == M100_GEN2_MEMORY_LOCKED) return M100MemoryLocked;
        if(gen2_code == M100_GEN2_LOW_POWER) return M100LowPower;
        // overrun, or a tag that doesn't say why it refuses
        return M100MemoryOverrun;
    }
    // The rest (0x09, 0x10, 0x15...) mean no answer or a garbled one. These frames can
    // carry the tag's EPC too, so their length says nothing about the cause.
    return M100NoTagResponse;
}

// Parse a polling notification: RSSI, PC, EPC, CRC.
static M100ResponseType m100_parse_poll(Buffer* buffer, UHFEpc* epc, int8_t* rssi) {
    uint8_t* data = buffer->data;
    size_t frame_size = buffer->size;
    // error frame (e.g. 0x15 = no tag in field)
    if(data[2] == M100_CMD_ERROR) return M100NoTagResponse;
    // need at least RSSI + PC + CRC
    if(frame_size < M100_FRAME_OVERHEAD + 5U) return M100ValidationFail;
    // the PC word's top 5 bits are the EPC length in words
    size_t epc_len = (data[6] >> 3) * 2U;
    // header(5) + rssi(1) + pc(2) + epc + crc(2) + checksum/end(2)
    if(epc_len > UHF_EPC_MAX_BYTES || 8U + epc_len + 2U + 2U > frame_size) {
        return M100ValidationFail;
    }
    uint16_t pc = ((uint16_t)data[6] << 8) | data[7];
    uint16_t crc = ((uint16_t)data[8 + epc_len] << 8) | data[8 + epc_len + 1];
    if(crc16_genibus(data + 6, epc_len + 2) != crc) return M100ValidationFail;
    epc->pc = pc;
    epc->crc = crc;
    epc->size = epc_len;
    memcpy(epc->data, data + 8, epc_len);
    if(rssi) *rssi = (int8_t)data[5];
    return M100SuccessResponse;
}

M100ModuleInfo* m100_module_info_alloc() {
    M100ModuleInfo* info = malloc(sizeof(M100ModuleInfo));
    *info = (M100ModuleInfo){0};
    return info;
}

void m100_module_info_free(M100ModuleInfo* module_info) {
    if(module_info->hw_version != NULL) free(module_info->hw_version);
    if(module_info->sw_version != NULL) free(module_info->sw_version);
    if(module_info->manufacturer != NULL) free(module_info->manufacturer);
    free(module_info);
}

M100Module* m100_module_alloc() {
    M100Module* module = (M100Module*)malloc(sizeof(M100Module));
    *module = (M100Module){0};
    module->transmitting_power = DEFAULT_TRANSMITTING_POWER;
    module->region = DEFAULT_WORKING_REGION;
    module->freq_hopping = true;
    module->channel = M100_CHANNEL_HOPPING;
    module->info = m100_module_info_alloc();
    module->uart = uhf_uart_alloc();
    // everything but the TID, which most tags don't let anyone change
    module->write_mask = WRITE_EPC | WRITE_USER | WRITE_RFU;
    module->query_q = M100_QUERY_Q_INVENTORY;
    return module;
}

void m100_module_free(M100Module* module) {
    m100_module_info_free(module->info);
    uhf_uart_free(module->uart);
    free(module);
}

uint8_t checksum(const uint8_t* data, size_t length) {
    // CheckSum8 Modulo 256
    // Sum of Bytes % 256
    uint64_t sum_val = 0x00;
    for(size_t i = 0; i < length; i++) {
        sum_val += data[i];
    }
    return (uint8_t)(sum_val % 0x100);
}

uint16_t crc16_genibus(const uint8_t* data, size_t length) {
    uint16_t crc = 0xFFFF; // Initial value
    uint16_t polynomial = 0x1021; // CRC-16/GENIBUS polynomial

    for(size_t i = 0; i < length; i++) {
        crc ^= (data[i] << 8); // Move byte into MSB of 16bit CRC
        for(int j = 0; j < 8; j++) {
            if(crc & 0x8000) {
                crc = (crc << 1) ^ polynomial;
            } else {
                crc <<= 1;
            }
        }
    }

    return crc ^ 0xFFFF; // Post-inversion
}

static char* m100_get_info(M100Module* module, const Command* command, char** value) {
    if(setup_and_send_rx(module, command->cmd, command->length) != M100SuccessResponse) {
        return NULL;
    }
    Buffer* buffer = module->uart->buffer;
    if(buffer->data[1] != M100_TYPE_RESPONSE || buffer->data[2] != command->cmd[2] ||
       buffer->size <= M100_FRAME_OVERHEAD + 1U) {
        return NULL;
    }

    // The first payload byte is the selector. The text may omit a terminating NUL.
    size_t text_len = buffer->size - M100_FRAME_OVERHEAD - 1U;
    char* text = realloc(*value, text_len + 1U);
    if(!text) return NULL;
    memcpy(text, buffer->data + M100_HEADER_SIZE + 1U, text_len);
    text[text_len] = '\0';
    *value = text;
    return text[0] ? text : NULL;
}

char* m100_get_hardware_version(M100Module* module) {
    return m100_get_info(module, &CMD_HW_VERSION, &module->info->hw_version);
}

char* m100_get_software_version(M100Module* module) {
    return m100_get_info(module, &CMD_SW_VERSION, &module->info->sw_version);
}

char* m100_get_manufacturers(M100Module* module) {
    return m100_get_info(module, &CMD_MANUFACTURERS, &module->info->manufacturer);
}

bool m100_set_query_q(M100Module* module, uint8_t q) {
    uint8_t cmd[sizeof(CMD_SET_QUERY_PARAMETER_DATA)];
    size_t length = CMD_SET_QUERY_PARAMETER.length;
    memcpy(cmd, CMD_SET_QUERY_PARAMETER.cmd, length);
    // DR 8, Miller 1, pilot tone, session S0, target A; Q is in bits 6-3. An inventory asks
    // all tags, a command to one tag only those with the SL flag, which m100_set_select sets.
    cmd[5] = q == M100_QUERY_Q_SELECTED ? 0x1C : 0x10;
    cmd[6] = q << 3;
    cmd[length - 2] = checksum(cmd + 1, length - 3);
    // a lost reply doesn't tell whether the change was made
    module->query_q = M100_QUERY_Q_UNKNOWN;
    if(!m100_send_simple(module, cmd, length)) return false;
    module->query_q = q;
    return true;
}

M100ResponseType m100_single_poll(M100Module* module, UHFEpc* epc, int8_t* rssi) {
    M100ResponseType rp_type =
        setup_and_send_rx(module, CMD_SINGLE_POLLING.cmd, CMD_SINGLE_POLLING.length);
    if(rp_type != M100SuccessResponse) return rp_type;
    return m100_parse_poll(module->uart->buffer, epc, rssi);
}

bool m100_select_matches(const UHFEpc* selected, const UHFEpc* other) {
    size_t size = MIN(selected->size, M100_SELECT_MASK_MAX_BYTES);
    return other->size >= size && !memcmp(other->data, selected->data, size);
}

M100ResponseType m100_set_select(M100Module* module, UHFTag* uhf_tag) {
    uint8_t cmd[M100_SELECT_CMD_MAX];
    size_t mask_length_bytes = uhf_tag_get_epc_size(uhf_tag);
    if(mask_length_bytes > M100_SELECT_MASK_MAX_BYTES) {
        mask_length_bytes = M100_SELECT_MASK_MAX_BYTES;
    }
    // payload: sel param(1) + ptr(4) + mask len(1) + truncate(1) + mask
    size_t payload_len = 7 + mask_length_bytes;
    size_t cmd_length = M100_HEADER_SIZE + payload_len + 2;
    memcpy(cmd, CMD_SET_SELECT_PARAMETER.cmd, 12);
    cmd[3] = (payload_len >> 8) & 0xFF;
    cmd[4] = payload_len & 0xFF;
    // Set the SL flag of the tag with this EPC, and clear that of all others. Going by the
    // session flag instead, a tag that misses this command counts as selected.
    cmd[5] = 0x81; // target SL, action 0, mem bank EPC
    cmd[6] = 0x00; // ptr: EPC data begins at bit 0x20, after CRC and PC
    cmd[7] = 0x00;
    cmd[8] = 0x00;
    cmd[9] = 0x20;
    cmd[10] = mask_length_bytes * 8; // mask length in bits
    cmd[11] = 0x00; // no truncate
    memcpy(&cmd[12], uhf_tag_get_epc(uhf_tag), mask_length_bytes);
    cmd[cmd_length - 2] = checksum(cmd + 1, cmd_length - 3);
    cmd[cmd_length - 1] = FRAME_END;

    M100ResponseType rp_type = setup_and_send_rx(module, cmd, cmd_length);
    if(rp_type != M100SuccessResponse) return rp_type;

    uint8_t* data = uhf_buffer_get_data(module->uart->buffer);
    if(data[5] != 0x00) return M100ValidationFail; // error if not 0

    return M100SuccessResponse;
}

M100ResponseType m100_get_select_param(M100Module* module, UHFEpc* mask) {
    M100ResponseType rp_type =
        setup_and_send_rx(module, CMD_GET_SELECT_PARAMETER.cmd, CMD_GET_SELECT_PARAMETER.length);
    if(rp_type != M100SuccessResponse) return rp_type;
    Buffer* buffer = module->uart->buffer;
    uint8_t* data = buffer->data;
    if(data[2] == M100_CMD_ERROR) return M100ValidationFail;
    // sel param(1) ptr(4) mask len(1) truncate(1) mask(n)
    if(buffer->size < M100_FRAME_OVERHEAD + 7U) return M100ValidationFail;
    size_t mask_bytes = (data[10] + 7U) / 8U;
    if(mask_bytes > UHF_EPC_MAX_BYTES || M100_FRAME_OVERHEAD + 7U + mask_bytes > buffer->size) {
        return M100ValidationFail;
    }
    *mask = (UHFEpc){0};
    mask->size = mask_bytes;
    memcpy(mask->data, data + 12, mask_bytes);
    return M100SuccessResponse;
}

M100ResponseType m100_kill(M100Module* module, UHFTag* uhf_tag, uint32_t kill_pwd) {
    uint8_t cmd[sizeof(CMD_INACTIVATE_KILL_TAG_DATA)];
    size_t length = CMD_INACTIVATE_KILL_TAG.length;
    memcpy(cmd, CMD_INACTIVATE_KILL_TAG.cmd, length);
    cmd[5] = kill_pwd >> 24;
    cmd[6] = kill_pwd >> 16;
    cmd[7] = kill_pwd >> 8;
    cmd[8] = kill_pwd;
    cmd[length - 2] = checksum(cmd + 1, length - 3);
    M100ResponseType rp_type = setup_and_send_rx(module, cmd, length);
    if(rp_type != M100SuccessResponse) return rp_type;
    Buffer* buffer = module->uart->buffer;
    if(buffer->data[2] == M100_CMD_ERROR) return m100_error_response(buffer, uhf_tag);
    return M100SuccessResponse;
}

void m100_enable_write_mask(M100Module* module, WriteMask mask) {
    module->write_mask |= mask;
}

void m100_disable_write_mask(M100Module* module, WriteMask mask) {
    module->write_mask &= ~mask;
}

bool m100_is_write_mask_enabled(M100Module* module, WriteMask mask) {
    return (module->write_mask & mask) == mask;
}

// The part that reads and writes have in common: password, bank, first word, word count
static void m100_put_address(
    uint8_t* cmd,
    uint32_t access_pwd,
    BankType bank,
    uint16_t address,
    uint16_t word_count) {
    cmd[5] = access_pwd >> 24;
    cmd[6] = access_pwd >> 16;
    cmd[7] = access_pwd >> 8;
    cmd[8] = access_pwd;
    cmd[9] = bank;
    cmd[10] = address >> 8;
    cmd[11] = address & 0xFF;
    cmd[12] = word_count >> 8;
    cmd[13] = word_count & 0xFF;
}

M100ResponseType m100_read_words(
    M100Module* module,
    UHFTag* uhf_tag,
    BankType bank,
    uint16_t address,
    uint16_t word_count,
    const uint8_t** out,
    size_t* out_size) {
    uint8_t cmd[sizeof(CMD_READ_LABEL_DATA_STORAGE_AREA_DATA)];
    size_t cmd_length = CMD_READ_LABEL_DATA_STORAGE_AREA.length;
    memcpy(cmd, CMD_READ_LABEL_DATA_STORAGE_AREA.cmd, cmd_length);
    m100_put_address(cmd, module->access_pwd, bank, address, word_count);
    // calc checksum
    cmd[cmd_length - 2] = checksum(cmd + 1, cmd_length - 3);

    M100ResponseType rp_type = setup_and_send_rx(module, cmd, cmd_length);
    if(rp_type != M100SuccessResponse) return rp_type;

    Buffer* buffer = module->uart->buffer;
    uint8_t* data = uhf_buffer_get_data(buffer);
    if(data[2] == M100_CMD_ERROR) {
        return m100_error_response(buffer, uhf_tag);
    }

    uint16_t payload_len = ((uint16_t)data[3] << 8) | data[4];
    // payload: UL(1) + PC(2) + EPC + data
    size_t ptr_offset = M100_HEADER_SIZE + 3U + uhf_tag_get_epc_size(uhf_tag);
    size_t frame_size = uhf_buffer_get_size(buffer);
    if(payload_len < ptr_offset - M100_HEADER_SIZE || ptr_offset + 2 > frame_size) {
        return M100ValidationFail;
    }
    // the select mask also matches longer EPCs that start the same: make sure that the
    // right tag answered (UL is the length of PC + EPC)
    if(data[M100_HEADER_SIZE] != 2U + uhf_tag_get_epc_size(uhf_tag) ||
       memcmp(
           data + M100_HEADER_SIZE + 3U,
           uhf_tag_get_epc(uhf_tag),
           uhf_tag_get_epc_size(uhf_tag)) != 0) {
        return M100ValidationFail;
    }
    size_t bank_data_length = payload_len - (ptr_offset - M100_HEADER_SIZE);
    if(bank_data_length != word_count * 2U || bank_data_length > UHF_BANK_MAX_BYTES ||
       ptr_offset + bank_data_length + 2 > frame_size) {
        return M100ValidationFail;
    }

    *out = data + ptr_offset;
    *out_size = bank_data_length;
    return M100SuccessResponse;
}

M100ResponseType m100_read_label_data_storage(
    M100Module* module,
    UHFTag* uhf_tag,
    BankType bank,
    uint16_t word_count) {
    // the EPC bank is already known from polling
    if(bank == EPCBank) return M100SuccessResponse;
    const uint8_t* data;
    size_t size;
    M100ResponseType rp_type = m100_read_words(module, uhf_tag, bank, 0, word_count, &data, &size);
    if(rp_type != M100SuccessResponse) return rp_type;

    UHFBank* bank_data = uhf_tag_get_bank(uhf_tag, bank);
    memcpy(bank_data->data, data, size);
    bank_data->size = size;
    return M100SuccessResponse;
}

static M100ResponseType m100_write_words(
    M100Module* module,
    UHFTag* uhf_tag,
    BankType bank,
    uint16_t address,
    const uint8_t* data,
    size_t size) {
    uint8_t cmd[M100_WRITE_CMD_MAX] = {FRAME_START, 0x00, CMD_WRITE_LABEL_DATA_STORE.cmd[2]};
    size_t payload_len = 9 + size;
    size_t cmd_length = M100_FRAME_OVERHEAD + payload_len;
    cmd[3] = payload_len >> 8;
    cmd[4] = payload_len & 0xFF;
    m100_put_address(cmd, module->access_pwd, bank, address, size / 2);
    memcpy(cmd + 14, data, size);
    cmd[cmd_length - 2] = checksum(cmd + 1, cmd_length - 3);
    cmd[cmd_length - 1] = FRAME_END;
    M100ResponseType rp_type = setup_and_send_rx(module, cmd, cmd_length);
    if(rp_type != M100SuccessResponse) return rp_type;
    Buffer* buffer = module->uart->buffer;
    if(buffer->data[2] == M100_CMD_ERROR) return m100_error_response(buffer, uhf_tag);
    return M100SuccessResponse;
}

M100ResponseType m100_write_word(
    M100Module* module,
    UHFTag* uhf_tag,
    BankType bank,
    uint16_t address,
    uint16_t value) {
    const uint8_t data[] = {value >> 8, value & 0xFF};
    return m100_write_words(module, uhf_tag, bank, address, data, sizeof(data));
}

M100ResponseType m100_write_label_data_storage(
    M100Module* module,
    UHFTag* saved_tag,
    UHFTag* selected_tag,
    BankType bank,
    uint16_t source_address,
    uint16_t word_limit) {
    if(bank == EPCBank) {
        // CRC word, PC word, then EPC
        const UHFEpc* epc = &saved_tag->epc;
        uint16_t crc = uhf_tag_get_epc_crc(selected_tag);
        uint8_t data[4 + UHF_EPC_MAX_BYTES] = {crc >> 8, crc & 0xFF, epc->pc >> 8, epc->pc & 0xFF};
        memcpy(data + 4, epc->data, epc->size);
        return m100_write_words(module, selected_tag, bank, source_address, data, 4 + epc->size);
    }
    const UHFBank* data = uhf_tag_get_bank(saved_tag, bank);
    size_t end = data->size;
    if(bank == RFUBank && word_limit) end = MIN(end, word_limit * 2U);
    size_t start = MIN(source_address * 2U, end);
    size_t size = MIN(end - start, M100_WRITE_MAX_WORDS * 2U);
    return m100_write_words(module, selected_tag, bank, source_address, data->data + start, size);
}

void m100_multi_poll_start(M100Module* module, uint16_t rounds) {
    uint8_t cmd[sizeof(CMD_MULTIPLE_POLLING_DATA)];
    size_t length = CMD_MULTIPLE_POLLING.length;
    memcpy(cmd, CMD_MULTIPLE_POLLING.cmd, length);
    cmd[6] = (rounds >> 8) & 0xFF;
    cmd[7] = rounds & 0xFF;
    cmd[length - 2] = checksum(cmd + 1, length - 3);
    furi_stream_buffer_reset(module->uart->rx_stream);
    uhf_uart_send_wait(module->uart, cmd, length);
}

M100ResponseType
    m100_multi_poll_next(M100Module* module, UHFEpc* epc, int8_t* rssi, uint32_t timeout_ms) {
    M100ResponseType rp_type = m100_receive_frame(module->uart, furi_get_tick(), timeout_ms);
    if(rp_type != M100SuccessResponse) return rp_type;
    Buffer* buffer = module->uart->buffer;
    if(buffer->data[2] == M100_CMD_ERROR) return M100NoTagResponse;
    if(buffer->data[1] != M100_TYPE_NOTIFICATION || buffer->data[2] != CMD_SINGLE_POLLING.cmd[2]) {
        return M100ValidationFail;
    }
    return m100_parse_poll(buffer, epc, rssi);
}

bool m100_multi_poll_stop(M100Module* module) {
    UHFUart* uart = module->uart;
    bool stopped = false;
    for(size_t attempt = 0; attempt < M100_STOP_RETRIES && !stopped; attempt++) {
        furi_stream_buffer_reset(uart->rx_stream);
        uhf_uart_send_wait(uart, CMD_STOP_MULTIPLE_POLLING.cmd, CMD_STOP_MULTIPLE_POLLING.length);
        uint32_t start_tick = furi_get_tick();
        // tag notifications already in flight arrive before the stop reply
        for(;;) {
            M100ResponseType rp_type = m100_receive_frame(uart, start_tick, M100_REPLY_TIMEOUT_MS);
            if(rp_type == M100EmptyResponse) break;
            if(rp_type != M100SuccessResponse) continue;
            uint8_t* data = uart->buffer->data;
            if(data[1] == M100_TYPE_RESPONSE && data[2] == CMD_STOP_MULTIPLE_POLLING.cmd[2]) {
                stopped = true;
                break;
            }
        }
    }
    furi_stream_buffer_reset(uart->rx_stream);
    return stopped;
}

void m100_set_baudrate(M100Module* module, uint32_t baudrate) {
    size_t length = CMD_SET_COMMUNICATION_BAUD_RATE.length;
    uint8_t cmd[length];
    memcpy(cmd, CMD_SET_COMMUNICATION_BAUD_RATE.cmd, length);
    uint16_t br_mod = baudrate / 100; // module format
    cmd[6] = 0xFF & br_mod; // pow LSB
    cmd[5] = 0xFF & (br_mod >> 8); // pow MSB
    cmd[length - 2] = checksum(cmd + 1, length - 3);
    // the module switches rate before replying, so don't wait for a reply
    uhf_uart_send_wait(module->uart, cmd, length);
    uhf_uart_set_baudrate(module->uart, baudrate);
    module->uart->baudrate = baudrate;
}

uint32_t m100_get_baudrate(M100Module* module) {
    return module->uart->baudrate;
}

bool m100_set_working_region(M100Module* module, WorkingRegion region) {
    size_t length = CMD_SET_WORK_AREA.length;
    uint8_t cmd[length];
    memcpy(cmd, CMD_SET_WORK_AREA.cmd, length);
    cmd[5] = (uint8_t)region;
    module->region_known = false; // it may change even if the answer gets lost
    cmd[length - 2] = checksum(cmd + 1, length - 3);
    if(!m100_send_simple(module, cmd, length)) return false;
    module->region = region;
    module->region_known = true;
    return true;
}

bool m100_get_working_region(M100Module* module) {
    module->region_known = false;
    if(setup_and_send_rx(module, CMD_GET_WORK_AREA.cmd, CMD_GET_WORK_AREA.length) !=
       M100SuccessResponse) {
        return false;
    }
    Buffer* buffer = module->uart->buffer;
    if(buffer->data[2] != CMD_GET_WORK_AREA.cmd[2] || buffer->size <= M100_FRAME_OVERHEAD) {
        return false;
    }
    module->region = (WorkingRegion)buffer->data[5];
    module->region_known = true;
    return true;
}

bool m100_set_transmitting_power(M100Module* module, uint16_t power_dbm) {
    size_t length = CMD_SET_TRANSMITTING_POWER.length;
    uint8_t cmd[length];
    uint16_t power = power_dbm * M100_POWER_SCALE;
    memcpy(cmd, CMD_SET_TRANSMITTING_POWER.cmd, length);
    cmd[5] = (power >> 8) & 0xFF;
    cmd[6] = power & 0xFF;
    cmd[length - 2] = checksum(cmd + 1, length - 3);
    module->transmitting_power = 0; // unknown if the reply gets lost
    if(!m100_send_simple(module, cmd, length)) return false;
    module->transmitting_power = power_dbm;
    return true;
}

bool m100_get_transmitting_power(M100Module* module) {
    if(setup_and_send_rx(
           module, CMD_GET_TRANSMITTING_POWER.cmd, CMD_GET_TRANSMITTING_POWER.length) !=
       M100SuccessResponse) {
        return false;
    }
    Buffer* buffer = module->uart->buffer;
    if(buffer->data[2] != CMD_GET_TRANSMITTING_POWER.cmd[2] ||
       buffer->size < M100_FRAME_OVERHEAD + 2U) {
        return false;
    }
    uint16_t power = ((uint16_t)buffer->data[5] << 8) | buffer->data[6];
    module->transmitting_power = (power + M100_POWER_SCALE / 2) / M100_POWER_SCALE;
    return true;
}

static bool m100_send_hopping(M100Module* module, bool hopping) {
    size_t length = CMD_SET_FREQ_HOPPING.length;
    uint8_t cmd[length];
    memcpy(cmd, CMD_SET_FREQ_HOPPING.cmd, length);
    cmd[5] = hopping ? 0xFF : 0x00;
    cmd[length - 2] = checksum(cmd + 1, length - 3);
    return m100_send_simple(module, cmd, length);
}

bool m100_set_freq_hopping(M100Module* module, bool hopping) {
    if(!m100_send_hopping(module, hopping)) return false;
    module->freq_hopping = hopping;
    return true;
}

bool m100_set_channel(M100Module* module, uint8_t channel) {
    const bool hops = module->channel >= M100_CHANNEL_UNKNOWN;
    module->channel = M100_CHANNEL_UNKNOWN;
    if(channel == M100_CHANNEL_HOPPING) {
        if(!m100_send_hopping(module, true)) return false;
    } else {
        if(hops && !m100_send_hopping(module, false)) return false;
        uint8_t cmd[sizeof(CMD_SET_CHANNEL_DATA)];
        size_t length = CMD_SET_CHANNEL.length;
        memcpy(cmd, CMD_SET_CHANNEL.cmd, length);
        cmd[5] = channel;
        cmd[length - 2] = checksum(cmd + 1, length - 3);
        if(!m100_send_simple(module, cmd, length)) return false;
    }
    module->channel = channel;
    return true;
}

uint8_t m100_channel_count(const M100Module* module) {
    if(!module->region_known) return 0;
    switch(module->region) {
    case WR_CHINA_900: // 920.125 MHz and up, in steps of 0.25
    case WR_CHINA_800: // 840.125, 0.25
        return 20;
    case WR_US: // 902.25, 0.5
        return 50;
    case WR_EU: // 865.1, 0.2
        return 15;
    case WR_KOREA: // 917.1, 0.2
        return 32;
    default:
        return 0;
    }
}
