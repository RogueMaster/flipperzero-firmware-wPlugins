/* Host-test stub: a small valid embedded pack per language, so the unit tests
 * that link pack_reader.o exercise pack_open() and pack_get_by_id() without the
 * generated src/data/embedded_pack_*.c files. Nine questions each: the idx is
 * longer than any length a mutated size could coincide with, and the last tsv
 * line has no trailing newline, as in the real pack. */

#include "include/data/embedded_pack.h"

const uint8_t trivia_es_idx[] = {
    0x54, 0x52, 0x56, 0x49, 0x01, 0x00, 0x09, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x21, 0x00,
    0x00, 0x00, 0x49, 0x00, 0x00, 0x00, 0x75, 0x00, 0x00, 0x00, 0x99, 0x00, 0x00, 0x00, 0xB4, 0x00,
    0x00, 0x00, 0xDF, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x23, 0x01, 0x00, 0x00,
};
const size_t trivia_es_idx_len = sizeof(trivia_es_idx);
const char trivia_es_tsv[] = "0\t1\t¿Capital de España?\tMadrid\n"
                             "1\t2\t¿Cuántos días tiene un año?\t365\n"
                             "2\t3\t¿Quién pintó Las Meninas?\tVelázquez\n"
                             "3\t4\t¿Año del primer Mundial?\t1930\n"
                             "4\t5\t¿Qué es el H2O?\tAgua\n"
                             "5\t6\t¿Cuántos lados tiene un hexágono?\t6\n"
                             "6\t7\t¿Capital de Francia?\tParís\n"
                             "7\t1\t¿Idioma de Brasil?\tPortugués\n"
                             "8\t3\t¿Pintor de Guernica?\tPicasso";
const size_t trivia_es_tsv_len = sizeof(trivia_es_tsv) - 1u;

const uint8_t trivia_en_idx[] = {
    0x54, 0x52, 0x56, 0x49, 0x01, 0x00, 0x09, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1D, 0x00,
    0x00, 0x00, 0x3E, 0x00, 0x00, 0x00, 0x65, 0x00, 0x00, 0x00, 0x84, 0x00, 0x00, 0x00, 0x9B, 0x00,
    0x00, 0x00, 0xB5, 0x00, 0x00, 0x00, 0xD2, 0x00, 0x00, 0x00, 0xF5, 0x00, 0x00, 0x00,
};
const size_t trivia_en_idx_len = sizeof(trivia_en_idx);
const char trivia_en_tsv[] = "0\t1\tCapital of Spain?\tMadrid\n"
                             "1\t2\tHow many days in a year?\t365\n"
                             "2\t3\tWho painted Las Meninas?\tVelazquez\n"
                             "3\t4\tFirst World Cup year?\t1930\n"
                             "4\t5\tWhat is H2O?\tWater\n"
                             "5\t6\tSides of a hexagon?\t6\n"
                             "6\t7\tCapital of France?\tParis\n"
                             "7\t1\tLanguage of Brazil?\tPortuguese\n"
                             "8\t3\tPainter of Guernica?\tPicasso";
const size_t trivia_en_tsv_len = sizeof(trivia_en_tsv) - 1u;
