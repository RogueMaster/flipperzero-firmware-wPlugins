/* Host-test stub with two damaged packs: es carries an unsupported version, en
 * a valid header whose idx stops short of the entries its count announces. */

#include "include/data/embedded_pack.h"

const uint8_t trivia_es_idx[] = {
    'T',
    'R',
    'V',
    'I',
    0x02,
    0x00,
    0x01,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
};
const size_t trivia_es_idx_len = sizeof(trivia_es_idx);
const char trivia_es_tsv[] = "0\t1\tQ\tA";
const size_t trivia_es_tsv_len = sizeof(trivia_es_tsv) - 1u;

const uint8_t trivia_en_idx[] = {
    'T',
    'R',
    'V',
    'I',
    0x01,
    0x00,
    0x02,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
    0x00,
};
const size_t trivia_en_idx_len = sizeof(trivia_en_idx);
const char trivia_en_tsv[] = "0\t1\tQ\tA";
const size_t trivia_en_tsv_len = sizeof(trivia_en_tsv) - 1u;
