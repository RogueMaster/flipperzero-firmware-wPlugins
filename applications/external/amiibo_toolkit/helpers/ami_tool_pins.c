#include "../ami_tool_i.h"
#include <ctype.h>
#include <string.h>

#define AMI_TOOL_PINS_PATH          APP_DATA_PATH(AMI_TOOL_PINS_FILENAME)
#define AMI_TOOL_PINS_READ_BUFFER   64
/* Generous upper bound for the pin file; anything past this is ignored. */
#define AMI_TOOL_PINS_MAX_FILE_SIZE (AMI_TOOL_PINS_MAX * 32U)

bool ami_tool_pins_normalize_id(const char* input, char* output, size_t output_size) {
    if(!input || !output || output_size < (AMI_TOOL_PIN_ID_LEN + 1)) {
        return false;
    }

    size_t length = 0;
    for(; *input; input++) {
        char ch = *input;
        if(isspace((unsigned char)ch)) {
            continue;
        }
        if(!isxdigit((unsigned char)ch) || length >= AMI_TOOL_PIN_ID_LEN) {
            output[0] = '\0';
            return false;
        }
        output[length++] = (char)tolower((unsigned char)ch);
    }
    output[length] = '\0';
    return length == AMI_TOOL_PIN_ID_LEN;
}

static bool ami_tool_pins_read_file(AmiToolApp* app, FuriString* content) {
    furi_string_reset(content);
    if(!app || !app->storage) {
        return false;
    }

    File* file = storage_file_alloc(app->storage);
    if(!file) {
        return false;
    }

    bool ok = false;
    if(storage_file_open(file, AMI_TOOL_PINS_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint8_t buffer[AMI_TOOL_PINS_READ_BUFFER];
        size_t read = 0;
        while(furi_string_size(content) < AMI_TOOL_PINS_MAX_FILE_SIZE &&
              (read = storage_file_read(file, buffer, sizeof(buffer))) > 0) {
            for(size_t i = 0; i < read; i++) {
                furi_string_push_back(content, (char)buffer[i]);
            }
        }
        storage_file_close(file);
        ok = true;
    } else {
        /* A missing file simply means nothing has been pinned yet. */
        ok = (storage_file_get_error(file) == FSE_NOT_EXIST);
    }

    storage_file_free(file);
    return ok;
}

static bool ami_tool_pins_write_file(AmiToolApp* app, const FuriString* content) {
    if(!app || !app->storage) {
        return false;
    }

    File* file = storage_file_alloc(app->storage);
    if(!file) {
        return false;
    }

    bool ok = false;
    if(storage_file_open(file, AMI_TOOL_PINS_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        size_t size = furi_string_size(content);
        ok = (size == 0) ||
             (storage_file_write(file, furi_string_get_cstr(content), size) == size);
        storage_file_close(file);
    }

    storage_file_free(file);
    return ok;
}

/* Advances cursor to the next valid pinned ID, skipping malformed lines. */
static bool ami_tool_pins_next(const char** cursor, char* id, size_t id_size) {
    const char* position = *cursor;
    while(*position) {
        const char* end = strchr(position, '\n');
        size_t length = end ? (size_t)(end - position) : strlen(position);

        char line[AMI_TOOL_PIN_ID_LEN + 8];
        bool valid = false;
        if(length < sizeof(line)) {
            memcpy(line, position, length);
            line[length] = '\0';
            valid = ami_tool_pins_normalize_id(line, id, id_size);
        }

        position = end ? end + 1 : position + length;
        if(valid) {
            *cursor = position;
            return true;
        }
    }

    *cursor = position;
    return false;
}

bool ami_tool_pins_is_pinned(AmiToolApp* app, const char* id_hex) {
    char target[AMI_TOOL_PIN_ID_LEN + 1];
    if(!ami_tool_pins_normalize_id(id_hex, target, sizeof(target))) {
        return false;
    }

    FuriString* content = furi_string_alloc();
    bool found = false;
    if(ami_tool_pins_read_file(app, content)) {
        const char* cursor = furi_string_get_cstr(content);
        char id[AMI_TOOL_PIN_ID_LEN + 1];
        while(ami_tool_pins_next(&cursor, id, sizeof(id))) {
            if(strcmp(id, target) == 0) {
                found = true;
                break;
            }
        }
    }
    furi_string_free(content);
    return found;
}

AmiToolPinResult ami_tool_pins_toggle(AmiToolApp* app, const char* id_hex) {
    char target[AMI_TOOL_PIN_ID_LEN + 1];
    if(!ami_tool_pins_normalize_id(id_hex, target, sizeof(target))) {
        return AmiToolPinResultInvalidId;
    }

    FuriString* content = furi_string_alloc();
    FuriString* updated = furi_string_alloc();
    AmiToolPinResult result = AmiToolPinResultError;

    do {
        if(!ami_tool_pins_read_file(app, content)) {
            break;
        }

        bool found = false;
        size_t count = 0;
        const char* cursor = furi_string_get_cstr(content);
        char id[AMI_TOOL_PIN_ID_LEN + 1];
        while(ami_tool_pins_next(&cursor, id, sizeof(id))) {
            if(strcmp(id, target) == 0) {
                found = true;
                continue;
            }
            if(count >= AMI_TOOL_PINS_MAX) {
                continue;
            }
            furi_string_cat_printf(updated, "%s\n", id);
            count++;
        }

        if(!found) {
            if(count >= AMI_TOOL_PINS_MAX) {
                result = AmiToolPinResultFull;
                break;
            }
            furi_string_cat_printf(updated, "%s\n", target);
        }

        if(!ami_tool_pins_write_file(app, updated)) {
            break;
        }

        result = found ? AmiToolPinResultUnpinned : AmiToolPinResultPinned;
    } while(false);

    furi_string_free(updated);
    furi_string_free(content);
    return result;
}

bool ami_tool_pins_load(AmiToolApp* app, FuriString** ids, size_t max_ids, size_t* out_count) {
    if(out_count) {
        *out_count = 0;
    }
    if(!ids || max_ids == 0) {
        return false;
    }

    FuriString* content = furi_string_alloc();
    bool ok = ami_tool_pins_read_file(app, content);
    size_t count = 0;
    if(ok) {
        const char* cursor = furi_string_get_cstr(content);
        char id[AMI_TOOL_PIN_ID_LEN + 1];
        while(count < max_ids && ami_tool_pins_next(&cursor, id, sizeof(id))) {
            if(!ids[count]) {
                break;
            }
            furi_string_set_str(ids[count], id);
            count++;
        }
    }
    furi_string_free(content);

    if(out_count) {
        *out_count = count;
    }
    return ok;
}
