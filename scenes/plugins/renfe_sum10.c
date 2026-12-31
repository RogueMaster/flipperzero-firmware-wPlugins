#include "common/card_plugin.h"

#include <bit_lib.h>
#include <nfc/protocols/mf_classic/mf_classic.h>
#include "renfe_stations.h"

#define TAG "Metroflip:Scene:RenfeSum10"
typedef struct {
    uint8_t block_data[16];
    uint32_t timestamp;
    int block_number;
} HistoryEntry;

// Forward declarations for helper functions
static bool renfe_sum10_is_history_entry(const uint8_t* block_data);
static uint32_t renfe_sum10_extract_timestamp(const uint8_t* block_data);
static void renfe_sum10_sort_history_entries(HistoryEntry* entries, int count);
static const char* renfe_sum10_transaction_type_name(uint8_t transaction_type);
static bool renfe_sum10_has_history_data(const MfClassicData* data);
static const char* renfe_sum10_get_station_name_dynamic(uint16_t station_code);
static bool renfe_sum10_is_travel_history_block(const uint8_t* block_data, int block_number);
static bool renfe_sum10_is_default_station_code(uint16_t station_code);
static bool renfe_sum10_is_valid_timestamp(const uint8_t* block_data);
static const char* renfe_sum10_get_origin_station(const MfClassicData* data);
static const char* renfe_sum10_detect_card_variant(const MfClassicData* data);
static char renfe_sum10_normalize_accent(uint8_t byte);

// Normalize accented characters to their non-accented equivalents
static char renfe_sum10_normalize_accent(uint8_t byte) {
    // Handle common Spanish accented characters
    switch(byte) {
        // Uppercase accented vowels
        case 0xC1: return 'A'; // Á
        case 0xC9: return 'E'; // É
        case 0xCD: return 'I'; // Í
        case 0xD3: return 'O'; // Ó
        case 0xDA: return 'U'; // Ú
        case 0xDC: return 'U'; // Ü
        case 0xD1: return 'N'; // Ñ
        
        // Lowercase accented vowels
        case 0xE1: return 'A'; // á
        case 0xE9: return 'E'; // é
        case 0xED: return 'I'; // í
        case 0xF3: return 'O'; // ó
        case 0xFA: return 'U'; // ú
        case 0xFC: return 'U'; // ü
        case 0xF1: return 'N'; // ñ
        
        // Latin-1 supplement characters (common in NFC cards)
        case 0x80: case 0x81: case 0x82: case 0x83: return 'A'; // Various A accents
        case 0x88: case 0x89: case 0x8A: case 0x8B: return 'E'; // Various E accents
        case 0x8C: case 0x8D: case 0x8E: case 0x8F: return 'I'; // Various I accents
        case 0x92: case 0x93: case 0x94: case 0x95: return 'O'; // Various O accents
        case 0x96: case 0x97: case 0x98: case 0x99: return 'U'; // Various U accents
        
        // Special separators that might indicate word boundaries
        case 0x20: return ' '; // Standard space
        case 0x09: return ' '; // Tab -> space
        case 0x0A: case 0x0D: return 0; // Line breaks = end
        
        // Default: if it's a printable ASCII, return as-is, otherwise convert to ?
        default:
            if(byte >= 0x20 && byte <= 0x7E) {
                return (char)byte;
            } else if(byte >= 0x41 && byte <= 0x5A) {
                return (char)byte; // A-Z
            } else if(byte >= 0x61 && byte <= 0x7A) {
                return (char)byte; // a-z 
            }
            return 0; // Invalid character
    }
}


// Check if a station code is problematic (appears in empty cards)
static bool renfe_sum10_is_default_station_code(uint16_t station_code) {
    // Codes that appear in new/empty cards - these should be filtered out
    return (station_code == 0x2000 || // La Fonteta (appears in empty cards)
            station_code == 0x0000 || // Null code
            station_code == 0xFFFF);  // Fill pattern
}

// Detect RENFE card variant (SUMA 10, MOBILIS 30, etc.)
static const char* renfe_sum10_detect_card_variant(const MfClassicData* data) {
    if(!data) {
        return "SUMA 10";
    }
    
    // Check Block 9 for cardholder name pattern (indicates MOBILIS 30)
    if(mf_classic_is_block_read(data, 9)) {
        const uint8_t* block9 = data->block[9].data;
        
        // Check if block 9 contains printable ASCII characters (name pattern)
        // MOBILIS 30 cards have cardholder names stored in Block 9
        int printable_chars = 0;
        for(size_t i = 0; i < 10; i++) {
            if(block9[i] >= 0x20 && block9[i] <= 0x7E) { // Printable ASCII
                printable_chars++;
            } else if(block9[i] == 0x00) {
                break; // End of string
            }
        }
        
        // If we have 3 or more printable characters, likely a name
        if(printable_chars >= 3) {
            return "MOBILIS 30";
        }
    }
    
    // Check Block 14 for MOBILIS 30 general patterns
    if(mf_classic_is_block_read(data, 14)) {
        const uint8_t* block14 = data->block[14].data;
        
        // Look for general MOBILIS patterns (not specific names)
        // Check for any readable text pattern in the block
        int text_chars = 0;
        for(size_t i = 0; i < 16; i++) {
            if(block14[i] >= 0x41 && block14[i] <= 0x5A) { // A-Z
                text_chars++;
            }
        }
        
        // If we have several uppercase letters, likely MOBILIS 30
        if(text_chars >= 4) {
            return "MOBILIS 30";
        }
    }
    
    // Check Block 9 for other variant signatures
    if(mf_classic_is_block_read(data, 9)) {
        const uint8_t* block9 = data->block[9].data;
        
        // Check for personal name patterns that might indicate special cards
        bool has_name_pattern = false;
        for(int i = 0; i < 10; i++) {
            if(block9[i] >= 0x41 && block9[i] <= 0x5A) { // A-Z
                has_name_pattern = true;
                break;
            }
        }
        
        if(has_name_pattern) {
            // Could be MOBILIS or other personalized card
            // For now, we'll keep it as MOBILIS 30 if Block 14 matches
            // or check for other specific patterns in the future
        }
    }
    
    // Default to SUMA 10 for regular cards
    return "SUMA 10";
}

// Check if timestamp indicates a real transaction (not initialization data)
static bool renfe_sum10_is_valid_timestamp(const uint8_t* block_data) {
    if(!block_data) return false;
    
    // Check if timestamp is all zeros (initialization pattern)
    if(block_data[2] == 0x00 && block_data[3] == 0x00 && block_data[4] == 0x00) {
        return false;
    }
    
    // Check if timestamp is all 0xFF (empty pattern)
    if(block_data[2] == 0xFF && block_data[3] == 0xFF && block_data[4] == 0xFF) {
        return false;
    }
    
    return true;
}

// Check if a block contains a valid history entry with stricter validation
static bool renfe_sum10_is_history_entry(const uint8_t* block_data) {
    // Check for null pointer
    if(!block_data) {
        return false;
    }
    
    // Extract station code for validation
    uint16_t station_code = (block_data[9] << 8) | block_data[10];
    
    // Filter out problematic station codes that appear in empty cards
    if(renfe_sum10_is_default_station_code(station_code)) {
        return false;
    }
    
    // Validate timestamp - must not be initialization data
    if(!renfe_sum10_is_valid_timestamp(block_data)) {
        return false;
    }
    
    // Primary pattern: second byte is 0x98 and first byte is not 0x00
    if(block_data[1] == 0x98 && block_data[0] != 0x00) {
        return true;
    }
    
    // Stricter validation: Only accept CONFIRMED transaction types from real cards
    uint8_t transaction_type = block_data[0];
    bool is_confirmed_transaction = (transaction_type == 0x13 || // ENTRY - confirmed
                                   transaction_type == 0x1A || // EXIT - confirmed  
                                   transaction_type == 0x1E || // TRANSFER - confirmed
                                   transaction_type == 0x16 || // VALIDATION - confirmed
                                   transaction_type == 0x33 || // TOP-UP - confirmed
                                   transaction_type == 0x3A);  // CHARGE - confirmed
    
    // Only accept if it's a confirmed transaction type AND has valid data
    if(is_confirmed_transaction && 
       (block_data[1] != 0xFF && block_data[2] != 0xFF) &&
       station_code != 0x0000) {
        return true;
    }
    
    return false;
}

// Get the origin station from the first top-up/recharge found in the card
static const char* renfe_sum10_get_origin_station(const MfClassicData* data) {
    if(!data) return "Unknown";
    
    // Check if this is a MOBILIS 30 card - these are always from Valencia
    const char* card_variant = renfe_sum10_detect_card_variant(data);
    if(strcmp(card_variant, "MOBILIS 30") == 0) {
        return "Valencia";
    }
    
    // History blocks where recharges are typically stored
    int history_blocks[] = {18, 22, 28, 29, 30, 44, 45, 46};
    int num_blocks = sizeof(history_blocks) / sizeof(history_blocks[0]);
    
    // Get max blocks for this card type
    int max_blocks = (data->type == MfClassicType1k) ? 64 : 256;
    
    uint32_t earliest_topup_timestamp = 0xFFFFFFFF;
    uint16_t origin_station_code = 0x0000;
    
    // First pass: Look specifically for top-up entries
    for(int i = 0; i < num_blocks; i++) {
        int block = history_blocks[i];
        
        if(block >= max_blocks) continue;
        if(!mf_classic_is_block_read(data, block)) continue;
        
        const uint8_t* block_data = data->block[block].data;
        
        // Check if this is a top-up entry (prioritize actual recharges)
        uint8_t transaction_type = block_data[0];
        if(transaction_type == 0x33 || transaction_type == 0x3A || 
           transaction_type == 0x31 || transaction_type == 0x32) {
            uint32_t timestamp = renfe_sum10_extract_timestamp(block_data);
            uint16_t station_code = (block_data[9] << 8) | block_data[10];
            
            // If this is the earliest recharge timestamp we've seen
            if(timestamp < earliest_topup_timestamp && timestamp > 0 && 
               station_code != 0x0000 && !renfe_sum10_is_default_station_code(station_code)) {
                earliest_topup_timestamp = timestamp;
                origin_station_code = station_code;
            }
        }
    }
    
    // If we found a recharge station, return it
    if(origin_station_code != 0x0000) {
        const char* station_name = renfe_sum10_get_station_name_dynamic(origin_station_code);
        if(strcmp(station_name, "Unknown") != 0) {
            return station_name;
        }
    }
    
    // Second pass: Look for the earliest valid travel entry as fallback
    uint32_t earliest_travel_timestamp = 0xFFFFFFFF;
    uint16_t earliest_travel_station = 0x0000;
    
    for(int i = 0; i < num_blocks; i++) {
        int block = history_blocks[i];
        
        if(block >= max_blocks) continue;
        if(!mf_classic_is_block_read(data, block)) continue;
        
        const uint8_t* block_data = data->block[block].data;
        
        if(renfe_sum10_is_history_entry(block_data)) {
            uint32_t timestamp = renfe_sum10_extract_timestamp(block_data);
            uint16_t station_code = (block_data[9] << 8) | block_data[10];
            
            if(timestamp < earliest_travel_timestamp && timestamp > 0 && 
               station_code != 0x0000 && !renfe_sum10_is_default_station_code(station_code)) {
                earliest_travel_timestamp = timestamp;
                earliest_travel_station = station_code;
            }
        }
    }
    
    // Return the earliest travel station if found
    if(earliest_travel_station != 0x0000) {
        const char* station_name = renfe_sum10_get_station_name_dynamic(earliest_travel_station);
        if(strcmp(station_name, "Unknown") != 0) {
            return station_name;
        }
    }
    
    return "Unknown";
}

// Extract timestamp from block data for sorting purposes
static uint32_t renfe_sum10_extract_timestamp(const uint8_t* block_data) {
    if(!block_data) return 0;
    
    // Extract timestamp from bytes 2-4 and combine into a single value for comparison
    uint32_t timestamp = ((uint32_t)block_data[2] << 16) | 
                        ((uint32_t)block_data[3] << 8) | 
                        (uint32_t)block_data[4];
    
    return timestamp;
}
// Sort history entries manually (newest first)
static void renfe_sum10_sort_history_entries(HistoryEntry* entries, int count) {
    if(!entries || count <= 1) return;

    for(int i = 0; i < count - 1; i++) {
        for(int j = 0; j < count - 1 - i; j++) {
            bool should_swap = false;

            if(entries[j].timestamp < entries[j + 1].timestamp) {
                should_swap = true;
            } else if(entries[j].timestamp == entries[j + 1].timestamp) {
                if(entries[j].block_number < entries[j + 1].block_number) {
                    should_swap = true;
                }
            }

            if(should_swap) {
                // Swap entries
                HistoryEntry temp = entries[j];
                entries[j] = entries[j + 1];
                entries[j + 1] = temp;
            }
        }
    }
}

// Station name lookup. The name is only valid until the next lookup
static const char* renfe_sum10_get_station_name_dynamic(uint16_t station_code) {
    // Handle special case
    if(station_code == 0x0000) {
        return "";
    }

    // Always use Valencia since these cards are Valencia-specific
    static char station_name[20];
    if(renfe_find_station("valencia", station_code, station_name, sizeof(station_name))) {
        return station_name;
    }

    return "Unknown";
}

// Extract zone code from Block 5 data
static uint16_t renfe_sum10_extract_zone_code(const uint8_t* block5_data) {
    if(!block5_data) {
        return 0x0000;
    }
    
    // Zone is stored in bytes 5-6 of Block 5 (big-endian)
    uint16_t zone_code = (block5_data[5] << 8) | block5_data[6];
    
    return zone_code;
}

// Extract zone code specifically for MOBILIS 30 cards from different blocks
static uint16_t renfe_sum10_extract_mobilis_zone_code(const MfClassicData* data) {
    if(!data) return 0x0000;
    
    // Check Block 12 for MOBILIS 30 zone information
    if(mf_classic_is_block_read(data, 12)) {
        const uint8_t* block12 = data->block[12].data;
        // Block 12: 81 F8 01 02 FF 2D 00 00 00 E0 8F 71 30 02 00 93
        // Byte 3 (02) might be zone indicator
        if(block12[3] >= 0x01 && block12[3] <= 0x06) {
            return (uint16_t)(0x8100 + (block12[3] * 0x10));  // Convert to zone format
        }
        
        // Check byte 11-12 for zone pattern: 30 02
        if(block12[11] == 0x30 && block12[12] == 0x02) {
            return 0x8200; // Zone 1 pattern
        }
    }
    
    // Check Block 10 for alternative zone information
    if(mf_classic_is_block_read(data, 10)) {
        const uint8_t* block10 = data->block[10].data;
        // Block 10: 00 00 00 00 00 00 58 00 00 00 81 C4 9B B9 25 3B
        // Byte 6 (58) could be zone related
        if(block10[6] >= 0x50 && block10[6] <= 0x5F) {
            return (uint16_t)(0x6000 + ((block10[6] - 0x50) * 0x200)); // Convert to zone A-F format
        }
    }
    
    // Check Block 1 for zone information (sometimes stored there in MOBILIS)
    if(mf_classic_is_block_read(data, 1)) {
        const uint8_t* block1 = data->block[1].data;
        // Block 1: 00 00 00 00 00 02 42 20 00 00 00 00 00 00 00 05
        // Byte 5 (02) might indicate zone
        if(block1[5] >= 0x01 && block1[5] <= 0x06) {
            return (uint16_t)(0x6C00 - (block1[5] - 1) * 0x200); // Zone A=6C00, B=6A00, etc.
        }
    }
    
    return 0x0000; // No zone found
}

// Get zone name from zone code (simplified for memory efficiency)
static const char* renfe_sum10_get_zone_name(uint16_t zone_code) {
    switch(zone_code & 0xFF00) {
        case 0x6C00: return "ABC";
        case 0x6200: case 0x6250: case 0x6270: return "B";
        case 0x6A00: case 0x6A10: case 0x6A50: return "C";
        case 0x6800: case 0x6810: case 0x6850: return "D";
        case 0x6600: case 0x6610: case 0x6650: return "E";
        case 0x6400: case 0x6410: case 0x6450: return "F";
        case 0x4C00: return "CD";
        
        // Zonas combinadas
        case 0x6D00: return "AB";
        case 0x6E00: return "AC";
        case 0x6F00: return "BC";
        case 0x7000: return "ABC";
        case 0x7100: return "ABCD";
        case 0x7200: return "ABCDE";
        case 0x7300: return "ABCDEF";
        
        // Subzonas A
        case 0x6C50: return "A1";
        case 0x6C80: return "A2";
        case 0x6C90: return "A3";
        case 0x6CA0: return "A4";
        case 0x6CB0: return "A5";
        case 0x6CC0: return "A6";
        
        // Subzonas B
        case 0x6280: return "B2";
        case 0x6290: return "B3";
        case 0x62A0: return "B4";
        case 0x62B0: return "B5";
        case 0x62C0: return "B6";
        
        // Subzonas C
        case 0x6A80: return "C2";
        case 0x6A90: return "C3";
        case 0x6AA0: return "C4";
        case 0x6AB0: return "C5";
        case 0x6AC0: return "C6";
        case 0x7260: return "C7";
        
        // Zonas numericas
        case 0x8100: case 0x8200: return "1";
        case 0x8110: case 0x8210: return "2";
        case 0x8120: case 0x8220: return "3";
        case 0x8130: return "4";
        case 0x8140: return "5";
        case 0x8150: return "6";
        case 0x6700: return "7";
        case 0x6900: return "8";
        case 0x6B00: return "9";  // Changed from 0x6A00 to avoid duplicate
        
        // Lineas de Metro
        case 0x9200: case 0xA100: case 0x0C00: return "L1";
        case 0x9210: case 0xA110: case 0x0C10: return "L2";
        case 0xA120: return "L3";
        case 0x6040: return "L4";
        case 0x6050: return "L6";
        case 0x6060: return "L8";
        case 0x6070: return "L9";
        
        // Euskotren
        case 0xA200: return "E1";
        case 0xA210: return "E2";
        case 0xA220: return "E3";
        
        // Zonas especiales
        case 0x9100: case 0x9300: return "Centro";
        case 0x9110: return "Periférico";
        case 0x9310: return "Norte";
        case 0x0B00: return "M1";
        case 0x0B10: return "M2";
        
        // RENFE Especiales
        case 0xF000: return "Cercanías Nacional";
        case 0xF100: return "AVE Nacional";
        case 0xF200: return "Media Distancia";
        case 0xF300: return "Larga Distancia";
        
        case 0xEC00: return "ABC";
        case 0x0000: return "N/A";
        default: return "Unknown";
    }
}

// Map a history entry transaction type byte to its display name
// 0x13=Entry, 0x1A=Exit, 0x1E=Transfer, 0x16=Validation, 0x33=Top-up, etc.
static const char* renfe_sum10_transaction_type_name(uint8_t transaction_type) {
    switch(transaction_type) {
        case 0x13: return "Entry";
        case 0x1A: return "Exit";
        case 0x1E: return "Transfer";
        case 0x16: return "Validation";
        case 0x17: return "Inspection";
        case 0x23: return "Discount";
        case 0x2A: return "Penalty";
        case 0x33: return "Top-up";
        case 0x3A: return "Charge";
        case 0x18: return "Check";
        case 0x2B: return "Special";
        default: return "Unknown";
    }
}

// Check if a specific block likely contains travel history (not configuration)
static bool renfe_sum10_is_travel_history_block(const uint8_t* block_data, int block_number) {
    if(!block_data) return false;
    
    // Blocks 4-5 are more likely to contain configuration than real travel history
    // Apply stricter validation for these blocks
    if(block_number <= 5) {
        // For configuration blocks, require confirmed transaction patterns
        uint8_t transaction_type = block_data[0];
        
        // Only accept very specific confirmed transaction types in config blocks
        bool is_definite_transaction = (transaction_type == 0x13 || // ENTRY
                                      transaction_type == 0x1A);   // EXIT
        
        // Must have valid timestamp AND confirmed transaction type
        return is_definite_transaction && 
               renfe_sum10_is_valid_timestamp(block_data) &&
               !renfe_sum10_is_default_station_code((block_data[9] << 8) | block_data[10]);
    }
    
    // For higher numbered blocks, use standard validation
    return renfe_sum10_is_history_entry(block_data);
}

// Simple check if we have enough data to show travel history
static bool renfe_sum10_has_history_data(const MfClassicData* data) {
    if(!data) {
        return false;
    }
    
    // Use the same block list as the parsing function
    int history_blocks[] = {18, 22, 28, 29, 30, 44, 45, 46};
    int num_blocks = sizeof(history_blocks) / sizeof(history_blocks[0]);
    
    int max_blocks = (data->type == MfClassicType1k) ? 64 : 256;
    int valid_entries_found = 0;
    
    for(int i = 0; i < num_blocks; i++) {
        int block = history_blocks[i];
        
        // Check if block number is within valid range for this card type
        if(block >= max_blocks) {
            continue;
        }
        
        // Check if block was actually read
        if(!mf_classic_is_block_read(data, block)) {
            continue;
        }
        
        const uint8_t* block_data = data->block[block].data;
        if(!block_data) {
            continue;
        }
        
        // Use block-specific validation
        if(renfe_sum10_is_travel_history_block(block_data, block)) {
            valid_entries_found++;
            
            // Require at least 1 valid entry, but be more strict about what counts as valid
            if(valid_entries_found >= 1) {
                return true;
            }
        }
    }
    
    return false;
}

// Display card view for RENFE Suma 10 cards
static bool renfe_sum10_show(View* view, const NfcDeviceData* device_data) {
    const MfClassicData* data = device_data;
    if(data->type == MfClassicTypeMini) return false;

    const char* card_variant = renfe_sum10_detect_card_variant(data);

    /* Card view setup */
    {
        char title[METROFLIP_CARD_VIEW_TITLE_LEN];
        snprintf(title, sizeof(title), "RENFE %.13s", card_variant);
        metroflip_card_view_set_title(view, title);
    }

    char val[METROFLIP_CARD_VIEW_VALUE_LEN];

    /* Page: Card Info */
    uint8_t p = metroflip_card_view_add_page(view, "Card Info");

    // Card type
    if(data->type == MfClassicType1k) {
        metroflip_card_view_add_field(view, p, "Type", "Mifare Classic 1K", false);
    } else if(data->type == MfClassicType4k) {
        metroflip_card_view_add_field(view, p, "Type", "Mifare Plus 2K", false);
    } else {
        metroflip_card_view_add_field(view, p, "Type", "Unknown", false);
    }

    // Variant
    if(strcmp(card_variant, "MOBILIS 30") == 0) {
        metroflip_card_view_add_field(view, p, "Variant", "Monthly Pass", false);
    } else {
        metroflip_card_view_add_field(view, p, "Variant", "Pay-per-trip", false);
    }

    // UID
    if(data->iso14443_3a_data && data->iso14443_3a_data->uid_len > 0) {
        const uint8_t* uid = data->iso14443_3a_data->uid;
        size_t uid_len = data->iso14443_3a_data->uid_len;
        size_t pos = 0;
        for(size_t i = 0; i < uid_len && pos < sizeof(val) - 3; i++) {
            if(i > 0 && pos < sizeof(val) - 4) val[pos++] = ' ';
            pos += snprintf(val + pos, sizeof(val) - pos, "%02X", uid[i]);
        }
        metroflip_card_view_add_field(view, p, "UID", val, false);
    } else if(mf_classic_is_block_read(data, 0)) {
        const uint8_t* block0 = data->block[0].data;
        if(block0 != NULL) {
            if(block0[0] == 0x88) {
                // 7-byte UID: Skip cascade tag (0x88), take next 3 bytes
                snprintf(
                    val,
                    sizeof(val),
                    "%02X %02X %02X XX XX XX XX",
                    block0[1],
                    block0[2],
                    block0[3]);
            } else {
                // 4-byte UID
                snprintf(
                    val, sizeof(val), "%02X %02X %02X %02X", block0[0], block0[1], block0[2], block0[3]);
            }
            metroflip_card_view_add_field(view, p, "UID", val, false);
        }
    }

    /* Page: Details */
    p = metroflip_card_view_add_page(view, "Details");

    // MOBILIS 30 holder name
    if(strcmp(card_variant, "MOBILIS 30") == 0) {
        if(mf_classic_is_block_read(data, 9)) {
            const uint8_t* block9 = data->block[9].data;
            char name_buffer[METROFLIP_CARD_VIEW_VALUE_LEN] = {0};
            bool has_valid_name = false;

            for(size_t i = 0; i < 6 && i < sizeof(name_buffer) - 1; i++) {
                char normalized_char = renfe_sum10_normalize_accent(block9[i]);

                if(normalized_char >= 'A' && normalized_char <= 'Z') {
                    name_buffer[i] = normalized_char;
                    has_valid_name = true;
                } else if(normalized_char >= 'a' && normalized_char <= 'z') {
                    name_buffer[i] = (i == 0) ? (normalized_char - 'a' + 'A') : normalized_char;
                    has_valid_name = true;
                } else if(normalized_char == 0) {
                    break;
                } else if(block9[i] >= 0x20 && block9[i] <= 0x7E) {
                    name_buffer[i] = (char)block9[i];
                    has_valid_name = true;
                } else {
                    break;
                }
            }

            if(has_valid_name) {
                // Try to extract surname from Block 14
                if(mf_classic_is_block_read(data, 14)) {
                    const uint8_t* block14 = data->block[14].data;
                    char surname_buffer[32] = {0}; // Increased buffer for both surnames
                    bool has_valid_surname = false;
                    size_t surname_pos = 0;
                    int words_found = 0;
                    bool in_word = false;
                    int consecutive_non_letters = 0;

                    for(size_t i = 0; i < 16 && surname_pos < sizeof(surname_buffer) - 2; i++) {
                        char normalized_char = renfe_sum10_normalize_accent(block14[i]);

                        if(normalized_char >= 'A' && normalized_char <= 'Z') {
                            consecutive_non_letters = 0;
                            if(!in_word && words_found > 0 && surname_pos > 0 && surname_buffer[surname_pos - 1] != ' ') {
                                surname_buffer[surname_pos++] = ' ';
                            }
                            surname_buffer[surname_pos++] = normalized_char;
                            has_valid_surname = true;
                            in_word = true;
                        } else if(normalized_char >= 'a' && normalized_char <= 'z') {
                            consecutive_non_letters = 0;
                            if(!in_word && words_found > 0 && surname_pos > 0 && surname_buffer[surname_pos - 1] != ' ') {
                                surname_buffer[surname_pos++] = ' ';
                            }
                            surname_buffer[surname_pos++] = normalized_char - 'a' + 'A';
                            has_valid_surname = true;
                            in_word = true;
                        } else if(normalized_char == ' ' && in_word) {
                            consecutive_non_letters = 0;
                            if(surname_pos > 0 && surname_buffer[surname_pos - 1] != ' ') {
                                surname_buffer[surname_pos++] = ' ';
                            }
                            words_found++;
                            in_word = false;
                        } else if((normalized_char == 0 ||
                                 (block14[i] != 0x20 && block14[i] < 0x20) ||
                                 (block14[i] > 0x7E && normalized_char == 0)) && in_word) {
                            if(surname_pos > 0 && surname_buffer[surname_pos - 1] != ' ') {
                                surname_buffer[surname_pos++] = ' ';
                            }
                            words_found++;
                            in_word = false;
                            consecutive_non_letters++;
                        } else if(normalized_char == 0 && !in_word) {
                            consecutive_non_letters++;
                            continue;
                        } else {
                            consecutive_non_letters++;
                            if(consecutive_non_letters >= 2 && words_found >= 1) break;
                            if(in_word) {
                                if(surname_pos > 0 && surname_buffer[surname_pos - 1] != ' ') {
                                    surname_buffer[surname_pos++] = ' ';
                                }
                                words_found++;
                                in_word = false;
                            }
                        }
                    }

                    if(in_word) words_found++;

                    // Cleanup trailing spaces
                    while(surname_pos > 0 &&
                          (surname_buffer[surname_pos - 1] == ' ' ||
                           surname_buffer[surname_pos - 1] == 'U' ||
                           surname_buffer[surname_pos - 1] == 'u')) {
                        surname_buffer[--surname_pos] = '\0';
                    }
                    if(surname_pos >= 3 && surname_buffer[surname_pos - 2] == ' ' &&
                       ((surname_buffer[surname_pos - 1] >= 'A' && surname_buffer[surname_pos - 1] <= 'Z') ||
                        (surname_buffer[surname_pos - 1] >= 'a' && surname_buffer[surname_pos - 1] <= 'z'))) {
                        surname_buffer[surname_pos - 2] = '\0';
                        surname_pos -= 2;
                    }
                    while(surname_pos > 0 && surname_buffer[surname_pos - 1] == ' ') {
                        surname_buffer[--surname_pos] = '\0';
                    }

                    if(has_valid_surname && surname_pos >= 3) {
                        // .15 precision keeps name+space+surname within the 32-char value
                        snprintf(val, sizeof(val), "%.15s %.15s", name_buffer, surname_buffer);
                    } else {
                        snprintf(val, sizeof(val), "%s", name_buffer);
                    }
                } else {
                    snprintf(val, sizeof(val), "%s", name_buffer);
                }
                metroflip_card_view_add_field(view, p, "Holder", val, false);
            }
        }
    }

    // Origin station
    const char* origin_station = renfe_sum10_get_origin_station(data);
    if(origin_station && strcmp(origin_station, "Unknown") != 0) {
        snprintf(val, sizeof(val), "%s", origin_station);
        metroflip_card_view_add_field(view, p, "Origin", val, false);
    } else {
        metroflip_card_view_add_field(view, p, "Origin", "Unknown", false);
    }

    /* Page: Zone & Trips */
    p = metroflip_card_view_add_page(view, "Zone & Trips");

    // Zone
    uint16_t zone_code = 0x0000;
    const char* zone_name = "N/A";

    if(strcmp(card_variant, "MOBILIS 30") == 0) {
        zone_code = renfe_sum10_extract_mobilis_zone_code(data);
        zone_name = renfe_sum10_get_zone_name(zone_code);
    } else {
        if(mf_classic_is_block_read(data, 5)) {
            const uint8_t* block5 = data->block[5].data;
            if(block5 != NULL) {
                zone_code = renfe_sum10_extract_zone_code(block5);
                zone_name = renfe_sum10_get_zone_name(zone_code);
            }
        }
    }
    snprintf(val, sizeof(val), "%s", zone_name ? zone_name : "N/A");
    metroflip_card_view_add_field(view, p, "Zone", val, false);

    // Trips
    if(mf_classic_is_block_read(data, 5)) {
        const uint8_t* block5 = data->block[5].data;
        if(block5 != NULL && (block5[0] == 0x01 || block5[0] == 0x03) && block5[1] == 0x00 && block5[2] == 0x00 && block5[3] == 0x00) {
            int viajes = (int)block5[4];
            snprintf(val, sizeof(val), "%d", viajes);
            metroflip_card_view_add_field(view, p, "Trips", val, true);
        } else {
            metroflip_card_view_add_field(view, p, "Trips", "N/A", false);
        }
    } else {
        metroflip_card_view_add_field(view, p, "Trips", "N/A", false);
    }

    // History status
    bool has_history = renfe_sum10_has_history_data(data);
    if(has_history) {
        metroflip_card_view_add_field(view, p, "History", "Available", false);
    } else {
        metroflip_card_view_add_field(view, p, "History", "Empty", false);
    }

    /* Page: Travel History (sorted newest first, one field per trip) */
    if(has_history) {
        // Define specific blocks that contain history
        int history_blocks[] = {18, 22, 28, 29, 30, 44, 45, 46};
        int num_blocks = sizeof(history_blocks) / sizeof(history_blocks[0]);
        int max_blocks = (data->type == MfClassicType1k) ? 64 : 256;

        HistoryEntry history_entries[sizeof(history_blocks) / sizeof(history_blocks[0])];
        int history_count = 0;

        // Collect all valid history entries with strict validation
        for(int i = 0; i < num_blocks; i++) {
            int block = history_blocks[i];

            // Check if block number is within valid range for this card type
            if(block >= max_blocks) {
                continue;
            }

            // Check if block was actually read
            if(!mf_classic_is_block_read(data, block)) {
                continue;
            }

            const uint8_t* block_data = data->block[block].data;
            if(!block_data) {
                continue;
            }

            // Use strict block-specific validation to avoid false positives
            if(renfe_sum10_is_travel_history_block(block_data, block)) {
                memcpy(history_entries[history_count].block_data, block_data, 16);
                history_entries[history_count].timestamp =
                    renfe_sum10_extract_timestamp(block_data);
                history_entries[history_count].block_number = block;
                history_count++;
            }
        }

        if(history_count > 0) {
            // Sort the history entries by timestamp (newest first)
            renfe_sum10_sort_history_entries(history_entries, history_count);

            char header[METROFLIP_CARD_VIEW_HEADER_LEN];
            // & 0xFF bounds the value so -Wformat-truncation knows it fits
            snprintf(header, sizeof(header), "History (%d trips)", history_count & 0xFF);
            p = metroflip_card_view_add_page(view, header);
            metroflip_card_view_add_field(view, p, "", "(Most recent first)", false);

            for(int i = 0; i < history_count; i++) {
                const uint8_t* entry_data = history_entries[i].block_data;

                // Interpret transaction type from first byte
                const char* type_name = renfe_sum10_transaction_type_name(entry_data[0]);

                // Extract station code (bytes 9-10) - read as big-endian
                uint16_t station_code = (entry_data[9] << 8) | entry_data[10];
                const char* station_name = renfe_sum10_get_station_name_dynamic(station_code);

                if(station_code != 0x0000 && strlen(station_name) > 0) {
                    if(strcmp(station_name, "Unknown") == 0) {
                        snprintf(
                            val, sizeof(val), "%s - Unknown (%04X)", type_name, station_code);
                    } else {
                        snprintf(val, sizeof(val), "%s - %s", type_name, station_name);
                    }
                } else {
                    snprintf(val, sizeof(val), "%s", type_name);
                }

                char label[METROFLIP_CARD_VIEW_LABEL_LEN];
                snprintf(label, sizeof(label), "Trip %d", i + 1);
                metroflip_card_view_add_field(view, p, label, val, false);
            }
        }
    }

    return true;
}

const CardPlugin card_plugin = {
    .title = "RENFE",
    .protocol = NfcProtocolMfClassic,
    .show = renfe_sum10_show,
};
