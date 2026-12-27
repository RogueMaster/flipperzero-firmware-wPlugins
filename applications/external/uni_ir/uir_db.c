#include "uir_db.h"

#include <stdlib.h>
#include <string.h>

static void* oku_tablo(UirDb* db, uint32_t off, size_t boy) {
    if(boy == 0) return NULL;
    void* p = malloc(boy);
    if(p && !db->oku(db->ctx, off, p, boy)) {
        free(p);
        p = NULL;
    }
    return p;
}

bool uir_db_ac(UirDb* db, UirOku oku, void* ctx) {
    memset(db, 0, sizeof(*db));
    db->oku = oku;
    db->ctx = ctx;
    if(!oku(ctx, 0, &db->h, sizeof(db->h))) return false;
    if(memcmp(db->h.magic, "UIR1", 4) != 0 || db->h.version != 4) return false;
    db->proto = oku_tablo(db, db->h.off_proto, (size_t)db->h.n_proto * UIR_PROTO_LEN);
    db->ad = oku_tablo(db, db->h.off_name, (size_t)db->h.n_name * UIR_NAME_LEN);
    db->fam = oku_tablo(db, db->h.off_fam, (size_t)db->h.n_fam * sizeof(UirFam));
    db->hamset = oku_tablo(db, db->h.off_hamset, (size_t)db->h.n_hamset * sizeof(UirHamSet));
    if(!db->proto || !db->ad || !db->fam || (db->h.n_hamset && !db->hamset)) {
        uir_db_kapat(db);
        return false;
    }
    for(uint16_t i = 0; i < db->h.n_proto; i++)
        db->proto[i][UIR_PROTO_LEN - 1] = 0;
    for(uint16_t i = 0; i < db->h.n_name; i++)
        db->ad[i][UIR_NAME_LEN - 1] = 0;
    for(uint16_t i = 0; i < db->h.n_hamset; i++)
        db->hamset[i].ad[31] = 0;
    return true;
}

void uir_db_kapat(UirDb* db) {
    free(db->proto);
    free(db->ad);
    free(db->fam);
    free(db->hamset);
    db->hamset = NULL;
    db->proto = NULL;
    db->ad = NULL;
    db->fam = NULL;
}

uint16_t uir_db_komutlar(const UirDb* db, const UirFam* f, UirCmd* out, uint16_t max) {
    uint16_t n = f->cmd_count < max ? f->cmd_count : max;
    if(f->cmd_first + n > db->h.n_cmd) return 0;
    uint32_t off = db->h.off_cmd + f->cmd_first * (uint32_t)sizeof(UirCmd);
    return db->oku(db->ctx, off, out, n * sizeof(UirCmd)) ? n : 0;
}

int uir_db_aile_bul(const UirDb* db, const char* proto, uint32_t address) {
    for(uint16_t i = 0; i < db->h.n_fam; i++) {
        const UirFam* f = &db->fam[i];
        if(f->address == address && f->proto < db->h.n_proto &&
           strcmp(db->proto[f->proto], proto) == 0)
            return i;
    }
    return -1;
}

int uir_db_aile_komutla_bul(const UirDb* db, const char* proto, uint32_t address, uint32_t command) {
    int ilk = uir_db_aile_bul(db, proto, address);
    for(int i = ilk; i >= 0 && i < db->h.n_fam; i++) {
        const UirFam* f = &db->fam[i];
        if(f->proto != db->fam[ilk].proto || f->address != address) continue;
        for(uint16_t j = 0; j < f->cmd_count; j++) {
            UirCmd c;
            if(!db->oku(
                   db->ctx,
                   db->h.off_cmd + (f->cmd_first + j) * (uint32_t)sizeof(c),
                   &c,
                   sizeof(c)))
                break;
            if(c.command == command) return i;
        }
    }
    return ilk;
}

const char* uir_db_ad(const UirDb* db, uint8_t ad) {
    return ad < db->h.n_name ? db->ad[ad] : NULL;
}

bool uir_db_ham(const UirDb* db, uint16_t idx, UirHam* out) {
    if(idx >= db->h.n_ham) return false;
    return db->oku(db->ctx, db->h.off_ham + idx * (uint32_t)sizeof(UirHam), out, sizeof(UirHam));
}

bool uir_db_ham_sureler(const UirDb* db, const UirHam* h, uint32_t* out) {
    /* uint16 olarak oku, sondan baslayarak uint32'ye genislet (ayni tampon) */
    uint16_t* u = (uint16_t*)out;
    if(!db->oku(db->ctx, h->veri_off, u, h->n * sizeof(uint16_t))) return false;
    for(int i = h->n - 1; i >= 0; i--)
        out[i] = u[i];
    return true;
}

bool uir_db_set(const UirDb* db, uint16_t idx, UirSet* out) {
    if(idx >= db->h.n_set ||
       !db->oku(db->ctx, db->h.off_set + idx * (uint32_t)sizeof(UirSet), out, sizeof(UirSet)))
        return false;
    out->ad[31] = 0;
    return true;
}

bool uir_db_marka(const UirDb* db, uint16_t idx, UirMarka* out) {
    if(idx >= db->h.n_marka ||
       !db->oku(db->ctx, db->h.off_marka + idx * (uint32_t)sizeof(UirMarka), out, sizeof(UirMarka)))
        return false;
    out->ad[23] = 0;
    return true;
}

uint16_t uir_db_marka_kodlari(const UirDb* db, const UirMarka* m, uint16_t* out, uint16_t max) {
    uint16_t n = m->sayi < max ? m->sayi : max;
    if(m->ilk + n > db->h.n_mkod) return 0;
    return db->oku(db->ctx, db->h.off_mkod + m->ilk * 2u, out, n * 2u) ? n : 0;
}

bool uir_sure_benzer(const uint16_t* a, uint16_t na, const uint16_t* b, uint16_t nb) {
    uint16_t n = na < nb ? na : nb;
    if(n > UIR_BENZER_MAX) n = UIR_BENZER_MAX;
    if(n < 16 || (na != nb && n < 24)) return false;
    for(uint16_t i = 0; i < n; i++) {
        if(a[i] > 5000 && b[i] > 5000) continue; /* cerceve arasi bosluk */
        uint16_t buyuk = a[i] > b[i] ? a[i] : b[i], kucuk = a[i] > b[i] ? b[i] : a[i];
        uint16_t pay = buyuk / 4 > 150 ? buyuk / 4 : 150;
        if(buyuk - kucuk > pay) return false;
    }
    return true;
}

bool uir_db_ham_bas(const UirDb* db, uint16_t ham_idx, uint16_t* out, uint16_t* n) {
    UirHam h;
    if(!uir_db_ham(db, ham_idx, &h)) return false;
    *n = h.n;
    uint16_t k = h.n < UIR_BENZER_MAX ? h.n : UIR_BENZER_MAX;
    return db->oku(db->ctx, h.veri_off, out, k * sizeof(uint16_t));
}
