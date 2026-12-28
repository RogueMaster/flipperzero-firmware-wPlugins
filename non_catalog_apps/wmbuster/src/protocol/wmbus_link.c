#include "wmbus_link.h"
#include "wmbus_manuf.h"
#include "wmbus_medium.h"
#include <stdio.h>
#include <string.h>

/* Bytes of TPL address before AccessNo for a CI with a TPL header: 0 for
 * the short header, 8 for the long one; -1 for a CI without one. */
static int tpl_addr_len(uint8_t ci) {
    switch(ci) {
    case 0x7A: /* short header, response (meter -> other) */
    case 0x7B: /* short header, compact frame */
    case 0x5A: /* short, command */
        return 0;
    case 0x72: /* long header */
    case 0x73: /* long header, compact frame */
    case 0x53:
    case 0x8B:
        return 8;
    default:
        return -1;
    }
}

size_t wmbus_tpl_header_len(uint8_t ci, const uint8_t* p, size_t n) {
    int addr = tpl_addr_len(ci);
    if(addr < 0 || !p) return 0;
    size_t hdr = (size_t)addr + 4;
    if(n < hdr) return 0;
    /* Mode 7: one configuration field extension byte follows the CW. */
    if(((p[hdr - 1] & 0x1F)) == 7) hdr++;
    return n < hdr ? 0 : hdr;
}

/* CI codes that carry an encryption configuration word. We support the most
 * common short and long headers per OMS Vol.2. */
static void parse_encryption(const WmbusLinkFrame* f_in, WmbusLinkFrame* f_out) {
    f_out->enc_mode = 0;
    f_out->access_no = 0;
    f_out->has_tpl_status = false;
    f_out->tpl_status = 0;
    if(f_in->apdu_len < 4) return;
    const uint8_t* p = f_in->apdu;

    /* Short header: AccessNo(1) Status(1) Conf(2) ... */
    /* Long header : ID(4) M(2) Ver(1) Type(1) AccessNo(1) Status(1) Conf(2) ...
     * (EN 13757-7 §7.5.3; the TPL address is 8 bytes like the link one). */
    int addr = tpl_addr_len(f_in->ci);
    if(addr < 0) return;
    size_t off = (size_t)addr;
    if(f_in->apdu_len < off + 4) return;
    f_out->access_no = p[off];
    f_out->tpl_status = p[off + 1];
    f_out->has_tpl_status = true;
    uint16_t conf = (uint16_t)(p[off + 2] | (p[off + 3] << 8));
    f_out->tpl_cw = conf;
    f_out->tpl_long = (off == 8);
    f_out->tpl_hdr_len = (uint8_t)(off + 4);
    /* Encryption mode lives in bits 12..8 of the Configuration Word (per
     * OMS Vol.2 §7.2.5 + EN 13757-3 §6.4 — see also wmbusmeters
     * `meters_common_implementation.cc` which uses `(cw & 0x1F00) >> 8`).
     *
     * Earlier we used `(conf >> 12) & 0x07` which sliced the WRONG bits
     * and returned mode 2 (DES-CBC, deprecated) for every Techem v0x6A
     * frame in the wild. Real value is 5 (AES-CBC static IV) → those
     * frames now flow into the AES decrypt path correctly when a key
     * is on file. Verified against rtl_433-captured Techem traffic in
     * a residential building (CW = 0x2510 → mode 5).                  */
    f_out->enc_mode = (uint8_t)((conf >> 8) & 0x1F);

    /* Modes 5 and 7: CW bits 7..4 count the encrypted 16-byte blocks; any
     * bytes after them are sent in clear (wmbusmeters `parseTPLConfig`).
     * Mode 7 adds one configuration field extension byte after the CW;
     * its bits 5..4 select the key derivation. */
    if(f_out->enc_mode == 5 || f_out->enc_mode == 7)
        f_out->tpl_enc_blocks = (uint8_t)((conf >> 4) & 0x0F);
    if(f_out->enc_mode == 7) {
        if(f_in->apdu_len < off + 5) {
            f_out->tpl_hdr_len = 0;
            return;
        }
        f_out->tpl_kdf_sel = (uint8_t)((p[off + 4] >> 4) & 0x03);
        f_out->tpl_hdr_len = (uint8_t)(off + 5);
    }
}

/* AFL frame control bits (EN 13757-7 §7.4). */
#define AFL_FC_MF   0x4000u /* more fragments follow */
#define AFL_FC_MCLP 0x2000u /* message control present */
#define AFL_FC_MCRP 0x0800u /* message counter present */

/* Read the AFL that starts at `out->apdu` (right after CI 0x90) and move
 * `ci` / `apdu` on to the TPL behind it. The fields come in the order
 * FCL(2) [MCL(1)] [KI(2)] [MCR(4)] [MAC] [ML(2)]; only the counter is
 * kept, AFL.L gives where the TPL starts. A fragmented message, or an
 * AFL that does not fit, leaves the frame as CI 0x90 (not decoded). */
static void parse_afl(WmbusLinkFrame* out) {
    const uint8_t* p = out->apdu;
    size_t n = out->apdu_len;
    if(n < 3) return;
    size_t afl_len = p[0];
    if(afl_len < 2 || n < 1 + afl_len + 1) return;
    uint16_t fc = (uint16_t)(p[1] | (p[2] << 8));
    if(fc & AFL_FC_MF) return;
    size_t pos = 3;
    if(fc & AFL_FC_MCLP) pos += 1;
    if(fc & 0x0200u) pos += 2; /* KI */
    if(fc & AFL_FC_MCRP) {
        if(pos + 4 > 1 + afl_len) return;
        memcpy(out->afl_counter, &p[pos], 4);
        out->afl_has_counter = true;
    }
    out->has_afl = true;
    out->ci = p[1 + afl_len];
    out->apdu = &p[2 + afl_len];
    out->apdu_len = n - 2 - afl_len;
}

/* Manufacturers whose frames may carry a non-standard A field, from
 * wmbusmeters `diehl_manufacturers` (src/manufacturer_specificities.cc). */
#define M_DME 0x11A5u
#define M_EWT 0x16F4u
#define M_HYD 0x2324u
#define M_SAP 0x4C30u
#define M_SPL 0x4E0Cu

/* Port of wmbusmeters `detectDiehlFrameInterpretation` reduced to the
 * address transform it implies (`mustTransformDiehlAddress`). `fr` is the
 * whole frame, `len` >= 11. SAP_PRIOS_STD (SAP, CI 0xB0) is not
 * implemented upstream either and stays untransformed. */
static WmbusDiehlTransform diehl_transform(const uint8_t* fr, size_t len) {
    uint16_t m = (uint16_t)(fr[2] | (fr[3] << 8));
    if(m != M_DME && m != M_EWT && m != M_HYD && m != M_SAP && m != M_SPL) return WmbusDiehlNone;
    if(fr[1] != 0x44 && fr[1] != 0x46) return WmbusDiehlNone; /* SND_NR / SND_IR */
    uint8_t ci = fr[10];
    if(ci == 0x71) return WmbusDiehlSwap; /* alarm: REAL_DATA */
    if(ci == 0x7A) {
        /* Bit 12 of the configuration word (frame[13..14]) set: REAL_DATA. */
        return (len >= 15 && (fr[14] & 0x10)) ? WmbusDiehlSwap : WmbusDiehlNone;
    }
    if(ci >= 0xA0 && ci <= 0xA7) /* PRIOS */
        return (m == M_SAP) ? WmbusDiehlSapPrios : WmbusDiehlSwap;
    if(ci >= 0xB1 && ci <= 0xB3) return WmbusDiehlSwap; /* PRIOS_SCR */
    return WmbusDiehlNone;
}

bool wmbus_link_parse(const uint8_t* fr, size_t len, WmbusLinkFrame* out) {
    if(len < 10) return false;
    memset(out, 0, sizeof(*out));
    out->L = fr[0];
    out->C = fr[1];
    out->M = (uint16_t)(fr[2] | (fr[3] << 8));
    out->id = (uint32_t)(fr[4] | (fr[5] << 8) | (fr[6] << 16) | ((uint32_t)fr[7] << 24));
    out->version = fr[8];
    out->medium = fr[9];
    memcpy(out->a_raw, &fr[4], 6);

    if(len < 11) {
        out->ci = 0;
        out->apdu = NULL;
        out->apdu_len = 0;
        return true;
    }
    out->ci = fr[10];
    out->apdu = &fr[11];
    out->apdu_len = len - 11;

    out->diehl_transform = (uint8_t)diehl_transform(fr, len);
    if(out->diehl_transform == WmbusDiehlSwap) {
        out->version = fr[4];
        out->medium = fr[5];
        out->id = (uint32_t)(fr[6] | (fr[7] << 8) | (fr[8] << 16) | ((uint32_t)fr[9] << 24));
    } else if(out->diehl_transform == WmbusDiehlSapPrios) {
        out->version = 0x00;
        out->medium = 0x07;
    }

    if(out->ci >= 0x8C && out->ci <= 0x8F) {
        /* wmbusmeters `parseELL` (src/wmbus.cc): CC ACC, then M2 A2 for
         * 8E / 8F, then SN for 8D / 8F. */
        bool has_sn = out->ci & 1;
        size_t sn = (out->ci >= 0x8E) ? 10 : 2;
        out->ell_hdr_len = (uint8_t)(sn + (has_sn ? 4 : 0));
        if(out->apdu_len >= out->ell_hdr_len) {
            out->is_ell = true;
            out->ell_cc = out->apdu[0];
            out->ell_acc = out->apdu[1];
            if(has_sn) {
                memcpy(out->ell_sn, &out->apdu[sn], 4);
                out->ell_sec = (uint8_t)(out->ell_sn[3] >> 5);
                if(out->ell_sec == 1) out->enc_mode = WMBUS_ENC_ELL_CTR;
            }
        } else {
            out->ell_hdr_len = 0;
        }
        return true;
    }

    if(out->ci == 0x90) parse_afl(out);

    parse_encryption(out, out);
    return true;
}

void wmbus_link_enter_ell(WmbusLinkFrame* link, const uint8_t* inner, size_t len) {
    if(len == 0) return;
    uint8_t outer = link->enc_mode;
    link->ci = inner[0];
    link->apdu = inner + 1;
    link->apdu_len = len - 1;
    if(link->ci == 0x90) parse_afl(link);
    parse_encryption(link, link);
    if(link->enc_mode == 0) link->enc_mode = outer;
}

bool wmbus_link_tpl_addr(const WmbusLinkFrame* link, WmbusTplAddr* out) {
    if(!link->tpl_long || link->apdu_len < 8) return false;
    const uint8_t* p = link->apdu;
    out->id = (uint32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24));
    out->M = (uint16_t)(p[4] | (p[5] << 8));
    out->version = p[6];
    out->medium = p[7];
    return true;
}

void wmbus_tpl_status_str(uint8_t sts, char* out, size_t cap) {
    if(!out || cap == 0) return;
    out[0] = 0;
    if(sts == 0) {
        snprintf(out, cap, "OK");
        return;
    }
    static const char* const low2[4] = {NULL, "BUSY", "ERROR", "ALARM"};
    const char* words[5];
    size_t n = 0;
    if(low2[sts & 0x03]) words[n++] = low2[sts & 0x03];
    if(sts & 0x04) words[n++] = "POWER LOW";
    if(sts & 0x08) words[n++] = "PERM ERR";
    if(sts & 0x10) words[n++] = "TEMP ERR";
    char mfct[8];
    if(sts & 0xE0) {
        snprintf(mfct, sizeof(mfct), "MFCT %02X", sts & 0xE0);
        words[n++] = mfct;
    }
    size_t pos = 0;
    for(size_t i = 0; i < n && pos + 1 < cap; i++) {
        int w = snprintf(out + pos, cap - pos, "%s%s", i ? " " : "", words[i]);
        if(w < 0) break;
        pos += (size_t)w;
        if(pos >= cap) pos = cap - 1;
    }
}

size_t wmbus_tpl_status_parts(uint8_t sts, uint8_t parts[WMBUS_TPL_STATUS_PARTS]) {
    static const uint8_t masks[WMBUS_TPL_STATUS_PARTS] = {0x03, 0x04, 0x08, 0x10, 0xE0};
    size_t n = 0;
    for(size_t i = 0; i < WMBUS_TPL_STATUS_PARTS; i++)
        if(sts & masks[i]) parts[n++] = sts & masks[i];
    if(!n) parts[n++] = 0;
    return n;
}
