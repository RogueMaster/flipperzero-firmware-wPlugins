#include "../convert.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char** argv) {
    Capture c;
    BinFile out;
    capture_init(&c);
    char chunk[37];
    size_t n;
    while((n = fread(chunk, 1, sizeof(chunk), stdin))) {
        if(!capture_feed(&c, chunk, n)) return 2;
    }
    if(ferror(stdin) || !capture_finish(&c)) return 2;
    ConvertMode mode = argc < 2                     ? ModeAuto :
                       !strcmp(argv[1], "volpe")    ? ModeVolpe :
                       !strcmp(argv[1], "original") ? ModeOriginal :
                                                      ModeAuto;
    if(!convert_capture(&c, mode, &out)) return 3;
    fprintf(
        stderr,
        "%u %u %u %u %d\n",
        out.pulse_hz,
        out.duty_percent,
        out.cycles,
        out.baud,
        out.synthesized);
    fputs(out.file, stdout);
    return 0;
}
