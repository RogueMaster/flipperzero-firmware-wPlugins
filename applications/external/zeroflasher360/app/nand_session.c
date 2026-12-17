/* SPDX-License-Identifier: GPL-2.0-only */
#include "nand_session.h"
#include "nand_sha256.h"
#include "nand_image.h"
#include <stdio.h>
#include <string.h>
static void put32(uint8_t* p, uint32_t n) {
    for(unsigned i = 0; i < 4; ++i)
        p[i] = (uint8_t)(n >> (i * 8));
}
static uint32_t get32(const uint8_t* p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
bool nand_session_source_valid(const char* path) {
    if(!path) return false;
    size_t n = 0;
    while(n < NAND_SESSION_PATH && path[n])
        ++n;
    if(n <= 5 || n == NAND_SESSION_PATH || strncmp(path, "/ext/", 5) || path[n - 1] == '/' ||
       strstr(path, "//") || strstr(path, "/../") || strstr(path, "/./"))
        return false;
    for(size_t i = 0; i < n; ++i)
        if((unsigned char)path[i] < 32 || (unsigned char)path[i] > 126) return false;
    if(!strcmp(path + n - 2, "/.") || (n >= 3 && !strcmp(path + n - 3, "/.."))) return false;
    if(n >= 5) {
        const char* end = path + n - 5;
        if(end[0] == '.' && (end[1] == 'p' || end[1] == 'P') && (end[2] == 'a' || end[2] == 'A') &&
           (end[3] == 'r' || end[3] == 'R') && (end[4] == 't' || end[4] == 'T'))
            return false;
    }
    return true;
}
static bool base_path(const char* source, char out[NAND_SESSION_STORE_PATH]) {
    if(!out) return false;
    memset(out, 0, NAND_SESSION_STORE_PATH);
    if(!nand_session_source_valid(source)) return false;
    NandSha256 sha;
    uint8_t hash[32];
    nand_sha256_init(&sha);
    nand_sha256_update(&sha, source, strlen(source));
    nand_sha256_final(&sha, hash);
    memcpy(out, NAND_SESSION_ROOT "/", sizeof(NAND_SESSION_ROOT));
    size_t base = sizeof(NAND_SESSION_ROOT);
    const char* name = strrchr(source, '/');
    name = name ? name + 1 : source;
    for(unsigned i = 0; i < 12 && name[i]; ++i) {
        char c = name[i];
        out[base++] = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                              c == '.' || c == '-' || c == '_' ?
                          c :
                          '_';
    }
    out[base++] = '-';
    static const char hex[] = "0123456789abcdef";
    for(unsigned i = 0; i < 32; ++i) {
        out[base + 2 * i] = hex[hash[i] >> 4];
        out[base + 2 * i + 1] = hex[hash[i] & 15];
    }
    return true;
}
bool nand_session_path(const char* source, unsigned slot, char out[NAND_SESSION_STORE_PATH]) {
    if(!out) return false;
    memset(out, 0, NAND_SESSION_STORE_PATH);
    if(slot > 1 || !base_path(source, out)) return false;
    size_t n = strlen(out);
    snprintf(out + n, NAND_SESSION_STORE_PATH - n, ".%u.zfs", slot);
    return true;
}
bool nand_session_key_path(const char* source, char out[NAND_SESSION_STORE_PATH]) {
    if(!base_path(source, out)) return false;
    memcpy(out + strlen(out), ".key.txt", sizeof(".key.txt"));
    return true;
}
bool nand_session_encode(const NandSession* session, uint8_t out[NAND_SESSION_RECORD]) {
    if(!out) return false;
    memset(out, 0, NAND_SESSION_RECORD);
    NandImageInfo image;
    if(!session || !session->generation || !nand_session_source_valid(session->source) ||
       !nand_image_detect(session->source_bytes, &image))
        return false;
    memcpy(out, "ZFSESS01", 8);
    put32(out + 8, 1);
    put32(out + 12, session->generation);
    put32(out + 16, session->source_bytes);
    memcpy(out + 20, session->source, strlen(session->source));
    memcpy(out + 276, session->sha256, 32);
    NandSha256 sha;
    nand_sha256_init(&sha);
    nand_sha256_update(&sha, out, 320);
    nand_sha256_final(&sha, out + 320);
    return true;
}
bool nand_session_decode(const uint8_t* data, size_t size, NandSession* session) {
    if(!session) return false;
    memset(session, 0, sizeof *session);
    if(!data || size != NAND_SESSION_RECORD || memcmp(data, "ZFSESS01", 8) ||
       get32(data + 8) != 1 || !memchr(data + 20, 0, NAND_SESSION_PATH))
        return false;
    NandSession parsed = {0};
    memcpy(parsed.source, data + 20, NAND_SESSION_PATH);
    parsed.generation = get32(data + 12);
    parsed.source_bytes = get32(data + 16);
    memcpy(parsed.sha256, data + 276, 32);
    uint8_t check[NAND_SESSION_RECORD];
    if(!nand_session_encode(&parsed, check) || memcmp(check, data, sizeof check)) return false;
    *session = parsed;
    return true;
}
