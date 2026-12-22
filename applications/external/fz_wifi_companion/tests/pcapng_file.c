/* Offline harness for comparing the production C serializer with other tools.
 * It does not open hardware or publish files in the Flipper capture directory. */
#include "pcapng.h"
#include <stdio.h>
#include <string.h>

static bool save(void* context, const uint8_t* data, size_t length) {
    return fwrite(data, 1, length, context) == length;
}
static uint32_t u32(const uint8_t* p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
int main(int argc, char** argv) {
    if(argc != 3)
        return 2;
    FILE* source = fopen(argv[1], "rb");
    if(!source)
        return 3;
    FILE* output = fopen(argv[2], "wbx");
    if(!output) {
        fclose(source);
        return 3;
    }
    FwNg state = {0};
    uint8_t data[256];
    bool ok = fread(data, 1, 24, source) == 24 && fw_ng_chunk(&state, data, 24, save, output);
    while(ok) {
        size_t length = fread(data, 1, 16, source);
        if(!length)
            break;
        if(length != 16) {
            ok = false;
            break;
        }
        uint32_t remaining = u32(data + 8);
        size_t n = remaining < 240 ? remaining : 240;
        ok = fread(data + 16, 1, n, source) == n && fw_ng_chunk(&state, data, 16 + n, save, output);
        remaining -= (uint32_t)n;
        while(ok && remaining) {
            n = remaining < 256 ? remaining : 256;
            ok = fread(data, 1, n, source) == n && fw_ng_chunk(&state, data, n, save, output);
            remaining -= (uint32_t)n;
        }
    }
    const char metadata[] = "{\"audit\":true}";
    FwNgSummary summary;
    ok = ok && !ferror(source) &&
         fw_ng_summary_begin(&state, strlen(metadata), &summary, save, output) &&
         save(output, (const uint8_t*)metadata, strlen(metadata)) &&
         fw_ng_summary_end(&summary, save, output);
    if(fclose(source))
        ok = false;
    if(fclose(output))
        ok = false;
    return ok ? 0 : 1;
}
