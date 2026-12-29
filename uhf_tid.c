#include "uhf_tid.h"
#include <string.h>

#define UHF_TID_CLASS 0xE2

typedef struct {
    const char* label;
    uint8_t reserved; // zero bits in front of the field
    uint8_t bits;
    uint8_t segment; // field that announces it, UHF_TID_ALWAYS for the short TID
} UHFTidFieldInfo;

#define UHF_TID_ALWAYS UHFTidFieldCount

static const UHFTidFieldInfo uhf_tid_fields[UHFTidFieldCount] = {
    [UHFTidXtid] = {"XTID", 0, 1, UHF_TID_ALWAYS},
    [UHFTidSecurity] = {"Security", 0, 1, UHF_TID_ALWAYS},
    [UHFTidFile] = {"File Open", 0, 1, UHF_TID_ALWAYS},
    [UHFTidMdid] = {"Maker", 0, 9, UHF_TID_ALWAYS},
    [UHFTidTmn] = {"Model", 0, 12, UHF_TID_ALWAYS},

    [UHFTidSerialSize] = {"Serial Size", 0, 3, UHFTidXtid},
    [UHFTidHasCommands] = {"Commands", 0, 1, UHFTidXtid},
    [UHFTidHasBlocks] = {"Blocks", 0, 1, UHFTidXtid},
    [UHFTidHasUser] = {"User Info", 0, 1, UHFTidXtid},
    [UHFTidHasLock] = {"Lock Bits", 0, 1, UHFTidXtid},

    [UHFTidCmdPermalock] = {"- Permalock", 3, 1, UHFTidHasCommands},
    [UHFTidCmdWrite] = {"- Blk Write", 0, 1, UHFTidHasCommands},
    [UHFTidCmdErase] = {"- Blk Erase", 0, 1, UHFTidHasCommands},
    [UHFTidCmdPjm] = {"- PJM", 0, 1, UHFTidHasCommands},
    [UHFTidCmdAutoUmi] = {"- Auto UMI", 0, 1, UHFTidHasCommands},
    [UHFTidCmdSeparateLocks] = {"- Sep. Locks", 0, 1, UHFTidHasCommands},
    [UHFTidCmdAccess] = {"- Access", 0, 1, UHFTidHasCommands},
    [UHFTidCmdRecom] = {"- Recom", 0, 1, UHFTidHasCommands},
    [UHFTidMaxEpc] = {"- Max EPC", 0, 5, UHFTidHasCommands},

    [UHFTidEraseUserFree] = {"- Erase User Unaligned", 5, 1, UHFTidHasBlocks},
    [UHFTidEraseUserOffset] = {"- Erase User Offset", 0, 8, UHFTidHasBlocks},
    [UHFTidEraseEpcFree] = {"- Erase EPC Unaligned", 0, 1, UHFTidHasBlocks},
    [UHFTidEraseEpcOffset] = {"- Erase EPC Offset", 0, 8, UHFTidHasBlocks},
    [UHFTidEraseVariable] = {"- Erase Any Size", 0, 1, UHFTidHasBlocks},
    [UHFTidEraseSize] = {"- Erase Size", 0, 8, UHFTidHasBlocks},
    [UHFTidWriteUserFree] = {"- Write User Unaligned", 5, 1, UHFTidHasBlocks},
    [UHFTidWriteUserOffset] = {"- Write User Offset", 0, 8, UHFTidHasBlocks},
    [UHFTidWriteEpcFree] = {"- Write EPC Unaligned", 0, 1, UHFTidHasBlocks},
    [UHFTidWriteEpcOffset] = {"- Write EPC Offset", 0, 8, UHFTidHasBlocks},
    [UHFTidWriteVariable] = {"- Write Any Size", 0, 1, UHFTidHasBlocks},
    [UHFTidWriteSize] = {"- Write Size", 0, 8, UHFTidHasBlocks},

    [UHFTidPermalockSize] = {"- Lock Block Words", 0, 16, UHFTidHasUser},
    [UHFTidUserSize] = {"- User Words", 0, 16, UHFTidHasUser},

    [UHFTidLockEpcPwd] = {"- EPC Password", 10, 1, UHFTidHasLock},
    [UHFTidLockEpcPerma] = {"- EPC Permalock", 0, 1, UHFTidHasLock},
    [UHFTidLockTidPwd] = {"- TID Password", 0, 1, UHFTidHasLock},
    [UHFTidLockTidPerma] = {"- TID Permalock", 0, 1, UHFTidHasLock},
    [UHFTidLockFilePwd] = {"- User Password", 0, 1, UHFTidHasLock},
    [UHFTidLockFilePerma] = {"- User Permalock", 0, 1, UHFTidHasLock},
};

// Header bits 8 to 1 are reserved, and bit 0 announces an extended header, which the
// standard doesn't define yet
#define UHF_TID_HEADER_RESERVED 9

const char* uhf_tid_field_label(UHFTidField field) {
    return uhf_tid_fields[field].label;
}

uint16_t uhf_tid_field_max(UHFTidField field) {
    return (uint16_t)((1UL << uhf_tid_fields[field].bits) - 1);
}

UHFTidField uhf_tid_field_segment(UHFTidField field) {
    return uhf_tid_fields[field].segment;
}

bool uhf_tid_field_present(const UHFTidSpec* spec, UHFTidField field) {
    uint8_t segment = uhf_tid_fields[field].segment;
    if(segment == UHF_TID_ALWAYS) return true;
    if(!spec->value[UHFTidXtid] || !spec->value[segment]) return false;
    // what describes a command must be zero when the commands segment says that there is
    // no such command
    if(!spec->value[UHFTidHasCommands]) return true;
    if(field == UHFTidPermalockSize) return spec->value[UHFTidCmdPermalock];
    if(field >= UHFTidEraseUserFree && field <= UHFTidEraseSize) {
        return spec->value[UHFTidCmdErase];
    }
    if(field >= UHFTidWriteUserFree && field <= UHFTidWriteSize) {
        return spec->value[UHFTidCmdWrite];
    }
    return true;
}

size_t uhf_tid_serial_bytes(uint16_t serial_size) {
    return serial_size ? 6 + 2 * (serial_size - 1) : 0;
}

static void uhf_tid_put(uint8_t* out, size_t* pos, uint32_t value, uint8_t bits) {
    while(bits--) {
        if((value >> bits) & 1) out[*pos / 8] |= 0x80 >> (*pos % 8);
        (*pos)++;
    }
}

static uint32_t uhf_tid_get(const uint8_t* tid, size_t size, size_t* pos, uint8_t bits) {
    uint32_t value = 0;
    while(bits--) {
        value <<= 1;
        if(*pos < size * 8) value |= (tid[*pos / 8] >> (7 - *pos % 8)) & 1;
        (*pos)++;
    }
    return value;
}

// Whether the field takes up space; unlike uhf_tid_field_present, also when it has to be 0
static bool uhf_tid_field_stored(const UHFTidSpec* spec, UHFTidField field) {
    uint8_t segment = uhf_tid_fields[field].segment;
    return segment == UHF_TID_ALWAYS || (spec->value[UHFTidXtid] && spec->value[segment]);
}

size_t uhf_tid_encode(const UHFTidSpec* spec, uint8_t* out) {
    size_t pos = 0;
    memset(out, 0, UHF_TID_MAX_BYTES);
    uhf_tid_put(out, &pos, UHF_TID_CLASS, 8);
    for(size_t field = 0; field < UHFTidFieldCount; field++) {
        if(!uhf_tid_field_stored(spec, field)) continue;
        uint16_t value = uhf_tid_field_present(spec, field) ? spec->value[field] : 0;
        uhf_tid_put(out, &pos, 0, uhf_tid_fields[field].reserved);
        uhf_tid_put(out, &pos, value & uhf_tid_field_max(field), uhf_tid_fields[field].bits);
        if(field == UHFTidHasLock) {
            uhf_tid_put(out, &pos, 0, UHF_TID_HEADER_RESERVED);
            size_t serial_bytes = uhf_tid_serial_bytes(spec->value[UHFTidSerialSize]);
            for(size_t i = 0; i < serial_bytes; i++) {
                uhf_tid_put(out, &pos, spec->serial[i], 8);
            }
        }
    }
    return pos / 8;
}

bool uhf_tid_decode(UHFTidSpec* spec, const uint8_t* tid, size_t size) {
    size_t pos = 0;
    memset(spec, 0, sizeof(UHFTidSpec));
    if(size < 4 || uhf_tid_get(tid, size, &pos, 8) != UHF_TID_CLASS) return false;
    for(size_t field = 0; field < UHFTidFieldCount; field++) {
        if(!uhf_tid_field_stored(spec, field)) continue;
        pos += uhf_tid_fields[field].reserved;
        spec->value[field] = uhf_tid_get(tid, size, &pos, uhf_tid_fields[field].bits);
        if(field == UHFTidHasLock) {
            pos += UHF_TID_HEADER_RESERVED;
            size_t serial_bytes = uhf_tid_serial_bytes(spec->value[UHFTidSerialSize]);
            for(size_t i = 0; i < serial_bytes; i++) {
                spec->serial[i] = uhf_tid_get(tid, size, &pos, 8);
            }
        }
    }
    return true;
}
