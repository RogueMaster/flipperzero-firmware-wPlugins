/* tv.uir okuyucusu. Flipper'a bagimli degildir: okuma bir geri cagirma
 * uzerinden yapilir, boylece ayni kod Mac'te de test edilir.
 * Bicim tools/db_uret.py ile birebir aynidir (little-endian). */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define UIR_PROTO_LEN 16
#define UIR_NAME_LEN  12
#define UIR_AD_YOK    0xFF

enum {
    UirTestPower = 1 << 0,
    UirTestMute = 1 << 1,
    UirTestVolUp = 1 << 2,
};

typedef struct __attribute__((packed)) {
    char magic[4];
    uint16_t version, n_proto, n_name, n_set, n_fam, reserved;
    uint32_t n_cmd, off_proto, off_name, off_set, off_fam, off_cmd;
    uint16_t n_hamset, pad;
    uint32_t n_ham, off_hamset, off_ham, off_veri;
    /* v4: marka indeksi */
    uint16_t n_marka, n_mkod;
    uint32_t off_marka, off_mkod;
    uint16_t harf[27]; /* harf[i]: 'A'+i ile baslayan ilk marka; harf[26] = n_marka */
    uint16_t pad2;
} UirHeader;

/* alfabetik marka kaydi; kodlari mkod[ilk .. ilk+sayi) (aile indeksi ya da 0x8000|ham set) */
typedef struct __attribute__((packed)) {
    char ad[24];
    uint16_t ilk, sayi, dosya, pad;
} UirMarka;

/* Flipper cozuculerinin cozemedigi ham sinyallerden, kaynak dosya basina set */
typedef struct __attribute__((packed)) {
    char ad[32];
    uint16_t ham_first, ham_count;
    uint16_t test[3]; /* power, mute, vol_up ham indeksleri; 0xFFFF = yok */
    uint16_t tara; /* bit i: test[i] taramaya girer (zamanlamasi tekil) */
    uint8_t kod; /* UirKod: protokolu bilinen aile (komut uretilebilir); 0 = yok */
    uint8_t pad;
    uint16_t adres;
} UirHamSet;

typedef struct __attribute__((packed)) {
    uint32_t veri_off; /* dosyada mutlak; uint16 sureler */
    uint16_t n;
    uint8_t ad, komut; /* komut: setin kod'u varsa anlamli */
    uint32_t frekans;
    float duty;
} UirHam;

typedef struct __attribute__((packed)) {
    char ad[32];
    uint16_t fam_first;
    uint8_t fam_count, pad;
    uint16_t files, pad2;
} UirSet;

typedef struct __attribute__((packed)) {
    uint8_t proto, test_mask;
    uint16_t set;
    uint32_t address, cmd_first;
    uint16_t cmd_count, files;
    uint32_t test_cmd[3]; /* power, mute, vol_up */
} UirFam;

typedef struct __attribute__((packed)) {
    uint32_t command;
    uint8_t ad, oy;
    uint16_t pad;
} UirCmd;

_Static_assert(sizeof(UirHeader) == 128, "UirHeader");
_Static_assert(sizeof(UirMarka) == 32, "UirMarka");
_Static_assert(sizeof(UirHamSet) == 48, "UirHamSet");
_Static_assert(sizeof(UirHam) == 16, "UirHam");
_Static_assert(sizeof(UirSet) == 40, "UirSet");
_Static_assert(sizeof(UirFam) == 28, "UirFam");
_Static_assert(sizeof(UirCmd) == 8, "UirCmd");

/* offset'ten len bayt okur; basariliysa true */
typedef bool (*UirOku)(void* ctx, uint32_t offset, void* buf, size_t len);

typedef struct {
    UirOku oku;
    void* ctx;
    UirHeader h;
    char (*proto)[UIR_PROTO_LEN];
    char (*ad)[UIR_NAME_LEN];
    UirFam* fam;
    UirHamSet* hamset;
} UirDb;

/* Basligi, protokol/ad tablolarini, aileleri ve ham setleri bellege alir.
 * Setler, komutlar, ham sinyaller ve markalar diskte kalir (gerektikce okunur). */
bool uir_db_ac(UirDb* db, UirOku oku, void* ctx);
void uir_db_kapat(UirDb* db);

/* Ailenin komutlarini out'a okur; en fazla max adet. Okunan sayi doner. */
uint16_t uir_db_komutlar(const UirDb* db, const UirFam* f, UirCmd* out, uint16_t max);

/* (protokol adi, adres) ile aile ara; yoksa -1 */
int uir_db_aile_bul(const UirDb* db, const char* proto, uint32_t address);

/* Ayni adresi paylasan birden cok aile varsa (vantilator/isitici) komutu da taniyani secer */
int uir_db_aile_komutla_bul(const UirDb* db, const char* proto, uint32_t address, uint32_t command);

const char* uir_db_ad(const UirDb* db, uint8_t ad);

bool uir_db_set(const UirDb* db, uint16_t idx, UirSet* out);
bool uir_db_marka(const UirDb* db, uint16_t idx, UirMarka* out);
/* markanin kodlarini out'a okur (en fazla max); okunan sayi */
uint16_t uir_db_marka_kodlari(const UirDb* db, const UirMarka* m, uint16_t* out, uint16_t max);

bool uir_db_ham(const UirDb* db, uint16_t idx, UirHam* out);
/* hamin surelerini (mikrosaniye) out'a okur; out en az h->n eleman */
bool uir_db_ham_sureler(const UirDb* db, const UirHam* h, uint32_t* out);

/* Iki ham kayit ayni kod mu (tools/db_uret.py benzer() ile ayni kural)? Ayni kodu kullanan
 * kumandalar taramada bir kez denenir, sonra kullaniciya listelenir. */
#define UIR_BENZER_MAX 160
bool uir_sure_benzer(const uint16_t* a, uint16_t na, const uint16_t* b, uint16_t nb);
/* hamin ilk UIR_BENZER_MAX suresini okur; *n = kaydin gercek uzunlugu */
bool uir_db_ham_bas(const UirDb* db, uint16_t ham_idx, uint16_t* out, uint16_t* n);
