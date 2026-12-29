#include "uhf_editor.h"
#include "uhf_module.h"

// The top 5 bits of the PC are the EPC length in words
#define UHF_PC_LENGTH_SHIFT 11
#define UHF_PC_FLAGS_MASK   0x07FF

// Lengths to start with in an empty bank
#define UHF_EDITOR_ID_WORDS   6 // EPC and TID: 96 bits
#define UHF_EDITOR_DATA_WORDS 4 // User and RFU: 64 bits, room for both passwords

// Make the PC's length and the CRC match the EPC, as the tag itself does
static void uhf_editor_update_header(UHFTag* tag) {
    uint8_t data[2 + UHF_EPC_MAX_BYTES];
    tag->epc.pc = (tag->epc.size / 2) << UHF_PC_LENGTH_SHIFT | (tag->epc.pc & UHF_PC_FLAGS_MASK);
    data[0] = tag->epc.pc >> 8;
    data[1] = tag->epc.pc & 0xFF;
    memcpy(data + 2, tag->epc.data, tag->epc.size);
    tag->epc.crc = crc16_genibus(data, 2 + tag->epc.size);
}

void uhf_editor_make_blank(UHFTag* tag) {
    uhf_tag_reset(tag);
    tag->epc.size = 2 * UHF_EDITOR_ID_WORDS;
    tag->edited = WRITE_EPC;
    uhf_editor_update_header(tag);
}

static void uhf_editor_clear_rest(uint8_t* data, size_t size, size_t capacity) {
    memset(data + size, 0, capacity - size);
}

void uhf_editor_begin(UHFEditor* editor, const UHFTag* tag) {
    editor->tag = *tag;
    editor->filled = false;
    UHFTag* copy = &editor->tag;
    uhf_editor_clear_rest(copy->epc.data, copy->epc.size, UHF_EPC_MAX_BYTES);
    uhf_editor_clear_rest(copy->tid.data, copy->tid.size, UHF_BANK_MAX_BYTES);
    uhf_editor_clear_rest(copy->user.data, copy->user.size, UHF_BANK_MAX_BYTES);
    uhf_editor_clear_rest(copy->rfu.data, copy->rfu.size, UHF_BANK_MAX_BYTES);
}

static bool uhf_editor_bank_equal(const UHFBank* a, const UHFBank* b) {
    return a->size == b->size && memcmp(a->data, b->data, a->size) == 0;
}

uint8_t uhf_editor_get_changes(const UHFEditor* editor, const UHFTag* original) {
    const UHFTag* a = original;
    const UHFTag* b = &editor->tag;
    uint8_t changes = 0;
    if(!uhf_epc_equal(&a->epc, &b->epc) || a->epc.pc != b->epc.pc) changes |= WRITE_EPC;
    if(!uhf_editor_bank_equal(&a->tid, &b->tid)) changes |= WRITE_TID;
    if(!uhf_editor_bank_equal(&a->user, &b->user)) changes |= WRITE_USER;
    if(!uhf_editor_bank_equal(&a->rfu, &b->rfu)) changes |= WRITE_RFU;
    return changes;
}

uint8_t uhf_editor_min_words(BankType bank) {
    return bank == TIDBank ? 2 : 0; // a TID identifies the chip, which takes 32 bits
}

uint8_t uhf_editor_max_words(BankType bank) {
    return (bank == EPCBank ? UHF_EPC_MAX_BYTES : UHF_BANK_MAX_BYTES) / 2;
}

uint8_t uhf_editor_get_words(UHFEditor* editor, BankType bank) {
    return (bank == EPCBank ? editor->tag.epc.size : uhf_tag_get_bank(&editor->tag, bank)->size) /
           2;
}

void uhf_editor_set_words(UHFEditor* editor, BankType bank, uint8_t words) {
    words = MIN(words, uhf_editor_max_words(bank));
    if(bank == RFUBank && (words == 1 || words == 3)) {
        words += words > uhf_editor_get_words(editor, bank) ? 1 : -1;
    }
    if(bank == EPCBank) {
        editor->tag.epc.size = words * 2;
        uhf_editor_update_header(&editor->tag);
    } else {
        uhf_tag_get_bank(&editor->tag, bank)->size = words * 2;
    }
}

static bool uhf_editor_get_bank(UHFEditTarget target, BankType* bank) {
    switch(target) {
    case UHFEditEpc:
        *bank = EPCBank;
        return true;
    case UHFEditTid:
        *bank = TIDBank;
        return true;
    case UHFEditUser:
        *bank = UserBank;
        return true;
    case UHFEditRfu:
        *bank = RFUBank;
        return true;
    default:
        return false;
    }
}

void uhf_editor_fill_empty(UHFEditor* editor, UHFEditTarget target) {
    BankType bank;
    editor->target = target;
    editor->filled = uhf_editor_get_bank(target, &bank) && !uhf_editor_get_words(editor, bank);
    if(editor->filled) {
        bool id = bank == EPCBank || bank == TIDBank;
        uhf_editor_set_words(editor, bank, id ? UHF_EDITOR_ID_WORDS : UHF_EDITOR_DATA_WORDS);
    }
}

void uhf_editor_undo_fill(UHFEditor* editor) {
    BankType bank;
    if(editor->filled && uhf_editor_get_bank(editor->target, &bank)) {
        uhf_editor_set_words(editor, bank, 0);
    }
    editor->filled = false;
}

static void uhf_editor_put_word(uint8_t* bytes, uint16_t value) {
    bytes[0] = value >> 8;
    bytes[1] = value & 0xFF;
}

uint8_t uhf_editor_load_bytes(UHFEditor* editor, UHFEditTarget target) {
    UHFTag* tag = &editor->tag;
    const uint8_t* data = NULL;
    uint8_t size = 0;
    editor->target = target;
    switch(target) {
    case UHFEditPc:
        uhf_editor_put_word(editor->bytes, tag->epc.pc);
        return 2;
    case UHFEditTidNumber:
        uhf_editor_put_word(editor->bytes, editor->tid.value[editor->number_field]);
        return 2;
    case UHFEditEpc:
        data = tag->epc.data;
        size = tag->epc.size;
        break;
    case UHFEditTid:
        data = tag->tid.data;
        size = tag->tid.size;
        break;
    case UHFEditUser:
        data = tag->user.data;
        size = tag->user.size;
        break;
    case UHFEditRfu:
        data = tag->rfu.data;
        size = tag->rfu.size;
        break;
    case UHFEditKillPwd:
        data = tag->rfu.data + UHF_RFU_KILL_OFFSET;
        size = UHF_PASSWORD_BYTES;
        break;
    case UHFEditAccessPwd:
        data = tag->rfu.data + UHF_RFU_ACCESS_OFFSET;
        size = UHF_PASSWORD_BYTES;
        break;
    case UHFEditUsedPwd:
        data = editor->used_pwd;
        size = UHF_PASSWORD_BYTES;
        break;
    case UHFEditUsedKillPwd:
        data = editor->used_kill_pwd;
        size = UHF_PASSWORD_BYTES;
        break;
    case UHFEditTidSerial:
        data = editor->tid.serial;
        size = uhf_tid_serial_bytes(editor->tid.value[UHFTidSerialSize]);
        break;
    }
    memcpy(editor->bytes, data, size);
    return size;
}

uint8_t uhf_editor_get_pc_words(const UHFEditor* editor) {
    return editor->bytes[0] >> (UHF_PC_LENGTH_SHIFT - 8);
}

uint16_t uhf_editor_get_fixed_pc(const UHFEditor* editor) {
    uint16_t pc = editor->bytes[0] << 8 | editor->bytes[1];
    return (editor->tag.epc.size / 2) << UHF_PC_LENGTH_SHIFT | (pc & UHF_PC_FLAGS_MASK);
}

void uhf_editor_fix_pc(UHFEditor* editor) {
    uhf_editor_put_word(editor->bytes, uhf_editor_get_fixed_pc(editor));
}

bool uhf_editor_store_bytes(UHFEditor* editor) {
    UHFTag* tag = &editor->tag;
    const uint8_t* bytes = editor->bytes;
    uint16_t word = bytes[0] << 8 | bytes[1];
    switch(editor->target) {
    case UHFEditPc:
        tag->epc.pc = word;
        uhf_editor_set_words(editor, EPCBank, uhf_editor_get_pc_words(editor));
        break;
    case UHFEditEpc:
        memcpy(tag->epc.data, bytes, tag->epc.size);
        uhf_editor_update_header(tag);
        break;
    case UHFEditTid:
        memcpy(tag->tid.data, bytes, tag->tid.size);
        break;
    case UHFEditUser:
        memcpy(tag->user.data, bytes, tag->user.size);
        break;
    case UHFEditRfu:
        memcpy(tag->rfu.data, bytes, tag->rfu.size);
        break;
    case UHFEditKillPwd:
        memcpy(tag->rfu.data + UHF_RFU_KILL_OFFSET, bytes, UHF_PASSWORD_BYTES);
        tag->rfu.size = MAX(tag->rfu.size, (size_t)UHF_RFU_KILL_OFFSET + UHF_PASSWORD_BYTES);
        break;
    case UHFEditAccessPwd:
        memcpy(tag->rfu.data + UHF_RFU_ACCESS_OFFSET, bytes, UHF_PASSWORD_BYTES);
        tag->rfu.size = MAX(tag->rfu.size, (size_t)UHF_RFU_ACCESS_OFFSET + UHF_PASSWORD_BYTES);
        break;
    case UHFEditTidSerial:
        memcpy(
            editor->tid.serial, bytes, uhf_tid_serial_bytes(editor->tid.value[UHFTidSerialSize]));
        break;
    case UHFEditUsedPwd:
        memcpy(editor->used_pwd, bytes, UHF_PASSWORD_BYTES);
        break;
    case UHFEditUsedKillPwd:
        if(!uhf_pwd_to_number(bytes)) return false; // can't kill a tag
        memcpy(editor->used_kill_pwd, bytes, UHF_PASSWORD_BYTES);
        break;
    case UHFEditTidNumber:
        if(word > uhf_tid_field_max(editor->number_field)) return false;
        editor->tid.value[editor->number_field] = word;
        break;
    }
    editor->filled = false;
    return true;
}

void uhf_editor_begin_tid(UHFEditor* editor) {
    if(!uhf_tid_decode(&editor->tid, editor->tag.tid.data, editor->tag.tid.size)) {
        // nothing to start from: an extended TID with a 48-bit serial is what most chips have
        editor->tid.value[UHFTidXtid] = 1;
        editor->tid.value[UHFTidSerialSize] = 1;
    }
    editor->tid_before = editor->tid;
}

bool uhf_editor_tid_changed(const UHFEditor* editor) {
    return memcmp(&editor->tid, &editor->tid_before, sizeof(editor->tid)) != 0;
}

bool uhf_editor_store_tid(UHFEditor* editor) {
    if(!editor->tid.value[UHFTidMdid]) return false;
    // a TID can hold more than the fields show, so leave it alone unless one was changed
    if(!uhf_editor_tid_changed(editor)) return false;
    uint8_t tid[UHF_TID_MAX_BYTES];
    size_t size = uhf_tid_encode(&editor->tid, tid);
    uhf_tag_set_tid(&editor->tag, tid, size);
    return true;
}
