/*
 * Akilli IR Kumanda: evrensel kumandayi "kod ailesi" uzerinden calistirir.
 *
 *  Tara   : her ailenin test tusunu (Ses+, Mute ya da Power) sirayla gonderir.
 *           Duraklatip bir onceki/sonraki koda adim adim donulur; tutan kod
 *           secilince o ailenin (ve birlikte gectigi ailelerin) BUTUN tuslari
 *           tam kumanda olarak acilir.
 *  Tani   : calisan herhangi bir kumandanin tusuna basilir, sinyal cozulur,
 *           aile dogrudan bulunur.
 *  Marka  : alfabetik marka listesi; markanin kodlari arasinda tarama.
 *  Kumanda: tuslari gonder, /ext/infrared/<ad>.ir olarak kaydet (Flipper'in
 *           kendi Infrared uygulamasinda acilir), komut gezgini ile ailenin
 *           veritabaninda olmayan komutlarini elle dene ve ekle.
 *
 * Veritabani: files/tv.uir (tools/db_uret.py, Flipper-IRDB'den).
 */
#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/elements.h>
#include <gui/modules/menu.h>
#include <gui/modules/submenu.h>
#include <gui/modules/text_input.h>
#include <gui/modules/dialog_ex.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <flipper_format/flipper_format.h>
#include <infrared.h>
#include <infrared_worker.h>
#include <infrared_transmit.h>

#include "uir_db.h"
#include "uir_kod.h"
#include "uni_ir_icons.h"
#include "uir_dil.h"
#include "uir_proto.h"
#include "uir_ble.h"

#define DIL_YOL APP_DATA_PATH("dil")
#define KAT_YOL APP_DATA_PATH("kategori")

/* cihaz kategorileri: veritabani dosyasi, ad, ikon */
typedef enum {
    KatTv,
    KatSes,
    KatProj,
    KatUydu,
    KatIsi, /* vantilator, isitici, elektrikli somine: tarama hep elle */
    KatSayisi,
} Kat;
static const char* const kat_dosya[KatSayisi] = {
    APP_ASSETS_PATH("tv.uir"),
    APP_ASSETS_PATH("ses.uir"),
    APP_ASSETS_PATH("projeksiyon.uir"),
    APP_ASSETS_PATH("uydu.uir"),
    APP_ASSETS_PATH("isitici.uir"),
};
static const YaziId kat_ad[KatSayisi] = {Y_KAT_TV, Y_KAT_SES, Y_KAT_PROJ, Y_KAT_UYDU, Y_KAT_ISI};
static const Icon* kat_ikon(uint8_t k) {
    return k == KatSes  ? &I_kat_ses_14x14 :
           k == KatProj ? &I_kat_proj_14x14 :
           k == KatUydu ? &I_kat_uydu_14x14 :
           k == KatIsi  ? &I_kat_isi_14x14 :
                          &I_kat_tv_14x14;
}
uint8_t uir_dil = DilEn;

#define SENTEZ_MAX 256

#define KAYIT_DIZIN    EXT_PATH("infrared")
#define MAX_TUS        96
#define GECIKME_VARS   450
#define GECIKME_MIN    150
#define GECIKME_MAX    2000
#define MENU_KAYDET    1000
#define MENU_GEZGIN    1001
#define MENU_FAVORI    1002
#define MENU_FAV_CIKAR 1003
#define FAV_YOL        EXT_PATH("favorites.txt")
#define FAV_GECICI     EXT_PATH("favorites.uir.tmp")
#define FAV_AD_MAX     64
#define FAV_MAX        32

typedef enum {
    VMenu,
    VTara,
    VKumanda,
    VMarka,
    VBag,
    VFav,
    VFavSor,
    VFavIslem,
    VFavAd,
    VTani,
    VGezgin,
    VAd,
    VSecenek,
} ViewId;

/* kumandadan Geri: ana menu ya da ayni kodu kullanan kumandalarin listesi */
static uint32_t kumanda_geri = VMenu;

typedef enum {
    MenuTara,
    MenuTani,
    MenuSetler,
    MenuKat,
    MenuBag,
    MenuFav,
    MenuDil,
} MenuId;

/* uc deneme yuvasi; isitici/vantilatorde Mute ve Ses+ yerine Swing ve Timer (tools/db_uret.py TEST_ISI) */
static const char* test_ad(uint8_t test, bool isi) {
    if(isi && test) return Y(test == 1 ? Y_TEST_SALIN : Y_TEST_SAAT);
    return Y(test == 0 ? Y_TEST_POWER : test == 1 ? Y_TEST_MUTE : Y_TEST_SES);
}

typedef struct {
    bool ham; /* true: ham_idx'teki ham sinyal (veritabanindan) */
    uint16_t ham_idx;
    uint8_t kod; /* UirKod: >0 ise addr/cmd bu protokolde; ham degilse uir_kod_uret ile uretilir */
    InfraredProtocol proto;
    uint32_t addr;
    uint32_t cmd;
    char ad[UIR_NAME_LEN];
    /* .ir dosyasindan okunan ham tus (favoriler): sureler yigintta, tuslari_temizle birakir */
    uint32_t* veri;
    uint16_t veri_n;
    uint32_t frek;
    float duty;
} Tus;

#define LISTE_HAM 0x8000 /* tarama listesinde: ham set indeksi */

typedef struct {
    uint16_t pos; /* gonderilen sira, 0 tabanli; toplam = henuz yok */
    uint16_t toplam;
    bool calis;
    bool bitti;
    uint16_t gecikme;
    uint8_t test;
    char marka[24]; /* bos degilse markaya gore tarama */
    bool tv; /* TV kategorisi: ipuclarinda "TV" yazilir */
    bool isi; /* vantilator/isitici: uyari, tek tek gonderim */
    bool uyari;
    bool secim; /* deneme tusu secim ekrani */
    bool ham;
    char set_ad[32];
    char proto[UIR_PROTO_LEN];
    uint32_t addr;
    uint32_t cmd;
} TaraModel;

typedef struct {
    bool var;
    InfraredProtocol proto;
    uint32_t addr;
    uint32_t cmd;
    int fam;
    char set_ad[32];
} TaniModel;

typedef struct {
    uint8_t kod; /* >0: Flipper disi protokol (uir_kod), proto kullanilmaz */
    InfraredProtocol proto;
    uint32_t addr;
    uint32_t cmd;
    uint32_t maske;
    char bilinen[UIR_NAME_LEN];
    uint8_t eklenen;
} GezginModel;

typedef enum {
    TxGonder,
    TxDur,
} TxTur;

typedef struct {
    TxTur tur;
    InfraredMessage m;
    uint32_t* sure; /* doluysa ham gonderim; is bitince serbest birakilir */
    uint16_t n;
    uint32_t frek;
    float duty;
} TxIs;

typedef struct {
    Gui* gui;
    ViewDispatcher* vd;
    Menu* menu;
    Submenu* kumanda;
    View* v_marka;
    Submenu* secenek; /* ayni deneme kodunu kullanan kumandalar */
    char secenek_baslik[32];
    TextInput* ad_giris;
    View* v_tara;
    View* v_tani;
    View* v_gezgin;
    NotificationApp* notif;

    Storage* storage;
    File* db_dosya;
    FuriMutex* db_mtx;
    UirDb db;
    InfraredProtocol* proto_enum;

    FuriThread* tx;
    FuriMessageQueue* tx_q;
    FuriMutex* mtx;

    /* tarama (mtx ile) */
    uint16_t* liste;
    uint16_t liste_say;
    int32_t gonderilen;
    bool tara_calis;
    bool tara_secim;
    bool tara_uyari; /* KatIsi: tarama oncesi uyari ekrani */
    uint16_t gecikme;
    uint8_t test;

    /* kumanda */
    int16_t set_idx;
    int16_t hamset_idx; /* >=0 ise acik kumanda ham settir */
    int16_t gezgin_fam;
    Tus tus[MAX_TUS];
    uint16_t tus_say;
    char kayit_ad[24];

    InfraredWorker* rx;
    uint8_t kat;
    char kat_etiket[32];
    int16_t marka_idx; /* >=0: tarama bu markanin kodlariyla sinirli */
    char marka_ad[24];
    char baslik[32]; /* acik kumandanin set adi */

    /* telefon baglantisi (docs/PROTOCOL.md) */
    View* v_bag;
    UirBle* ble;
    FuriStreamBuffer* bag_akis;
    FuriThread* bag_is;
    volatile bool bag_calis;
    UirCozucu bag_coz;
    uint32_t* bag_ham;
    uint16_t bag_ham_top, bag_ham_say;
    File* bag_dosya;
    uint32_t bag_dosya_boy;
    InfraredWorker* bag_rx;
    uint32_t bag_sayac;

    /* favoriler (/ext/favorites.txt, Arsiv ile ortak) */
    Submenu* fav_menu;
    FuriString* fav_yol[FAV_MAX];
    uint8_t fav_say;
    uint8_t fav_sec; /* acik ya da cikarilmak istenen favori */
    DialogEx* fav_sor;
    char fav_soru[72];
    Submenu* fav_islem; /* uzun basinca: adlandir / cikar */
    TextInput* fav_ad_giris;
    char fav_ad[FAV_AD_MAX];
    bool kayit_favori; /* kaydettikten sonra favorilere de ekle */
    bool dosya_kumanda; /* acik kumanda bir .ir dosyasindan okundu */
    FuriString* kayit_yol;
    FuriString* bag_dosya_yol;
    bool bag_dosya_fav;
    /* telefon veritabani indirmesi (protokol v2) */
    uint32_t db_crc[KatSayisi];
    bool db_crc_var[KatSayisi];
    File* db_okuyucu;
    int8_t db_okuyucu_kat;
    bool db_bekletildi; /* telefon baglantisinda uygulamanin db tutamaci kapali */
} App;

typedef struct {
    uint8_t durum; /* UirBleDurum, 255 = acilamadi */
    char ad[24];
    char son[32];
    uint32_t sayac;
    /* onay durumu modelde: GUI, BT ve baglanti is parcaciklari ayni kilitle erisir */
    uint8_t onay; /* BagOnay */
    char cihaz[17];
} BagModel;

typedef enum {
    BagOnayYok, /* bu baglantida henuz kimlik gelmedi */
    BagOnaySoruluyor,
    BagOnayKabul, /* kullanici kabul etti, belirtec henuz verilmedi */
    BagOnayli,
    BagOnayRed,
} BagOnay;

#define MARKA_SATIR   4
#define MARKA_KOD_MAX 32

typedef struct {
    uint16_t toplam, pos, ust;
    char ad[MARKA_SATIR][24];
    uint8_t sayi[MARKA_SATIR];
} MarkaModel;

/* ---------- veritabani ---------- */

static bool db_oku(void* ctx, uint32_t off, void* buf, size_t len) {
    App* a = ctx; /* GUI ve TX is parcaciklari ayni dosyayi okur */
    furi_mutex_acquire(a->db_mtx, FuriWaitForever);
    bool ok = a->db_dosya && storage_file_seek(a->db_dosya, off, true) &&
              storage_file_read(a->db_dosya, buf, len) == len;
    furi_mutex_release(a->db_mtx);
    return ok;
}

static void db_kapat(App* a) {
    uir_db_kapat(&a->db);
    if(a->db_dosya) {
        storage_file_close(a->db_dosya);
        storage_file_free(a->db_dosya);
        a->db_dosya = NULL;
    }
    free(a->proto_enum);
    a->proto_enum = NULL;
    free(a->liste);
    a->liste = NULL;
    a->liste_say = 0;
}

/* a->kat kategorisinin veritabanini acar; tarama listesini de ayirir */
static bool db_ac(App* a) {
    a->db_dosya = storage_file_alloc(a->storage);
    if(!storage_file_open(a->db_dosya, kat_dosya[a->kat], FSAM_READ, FSOM_OPEN_EXISTING) ||
       !uir_db_ac(&a->db, db_oku, a)) {
        db_kapat(a);
        return false;
    }
    a->proto_enum = malloc(sizeof(InfraredProtocol) * a->db.h.n_proto);
    for(uint16_t i = 0; i < a->db.h.n_proto; i++)
        a->proto_enum[i] = infrared_get_protocol_by_name(a->db.proto[i]);
    a->liste = malloc(sizeof(uint16_t) * (a->db.h.n_fam + a->db.h.n_hamset));
    a->liste_say = 0;
    return true;
}

static bool fam_gecerli(App* a, const UirFam* f) {
    return f->proto < a->db.h.n_proto && infrared_is_protocol_valid(a->proto_enum[f->proto]);
}

/* ---------- gonderim ---------- */

static void tx_gonder_simdi(App* a, TxIs* is) {
    if(is->sure) {
        infrared_send_raw_ext(is->sure, is->n, true, is->frek, is->duty);
        free(is->sure);
        is->sure = NULL;
    } else {
        size_t tekrar = infrared_get_protocol_min_repeat_count(is->m.protocol);
        infrared_send(&is->m, tekrar < 1 ? 1 : (int)tekrar);
    }
    notification_message(a->notif, &sequence_blink_magenta_10);
}

static void tx_kuyruk_ham(App* a, uint16_t ham_idx);
static void tx_kuyruk(App* a, InfraredProtocol p, uint32_t addr, uint32_t cmd);

static void tx_kuyruk_kod(App* a, uint8_t kod, uint32_t addr, uint32_t cmd) {
    TxIs is = {.tur = TxGonder, .frek = uir_kod_frekans(kod), .duty = 0.33f};
    is.sure = malloc(sizeof(uint32_t) * SENTEZ_MAX);
    is.n = uir_kod_uret(kod, (uint16_t)addr, (uint16_t)cmd, is.sure, SENTEZ_MAX);
    if(!is.n || furi_message_queue_put(a->tx_q, &is, 0) != FuriStatusOk) free(is.sure);
}

static void tus_gonder(App* a, const Tus* t) {
    if(t->veri) {
        TxIs is = {.tur = TxGonder, .n = t->veri_n, .frek = t->frek, .duty = t->duty};
        is.sure = malloc(sizeof(uint32_t) * t->veri_n);
        memcpy(is.sure, t->veri, sizeof(uint32_t) * t->veri_n);
        if(furi_message_queue_put(a->tx_q, &is, 0) != FuriStatusOk) free(is.sure);
        return;
    }
    if(t->ham)
        tx_kuyruk_ham(a, t->ham_idx);
    else if(t->kod)
        tx_kuyruk_kod(a, t->kod, t->addr, t->cmd);
    else
        tx_kuyruk(a, t->proto, t->addr, t->cmd);
}

static void tx_kuyruk_ham(App* a, uint16_t ham_idx) {
    UirHam h;
    if(!uir_db_ham(&a->db, ham_idx, &h) || h.n == 0) return;
    TxIs is = {.tur = TxGonder, .n = h.n, .frek = h.frekans, .duty = h.duty};
    is.sure = malloc(sizeof(uint32_t) * h.n);
    if(!uir_db_ham_sureler(&a->db, &h, is.sure) ||
       furi_message_queue_put(a->tx_q, &is, 0) != FuriStatusOk)
        free(is.sure);
}

static void tx_kuyruk(App* a, InfraredProtocol p, uint32_t addr, uint32_t cmd) {
    TxIs is = {
        .tur = TxGonder, .m = {.protocol = p, .address = addr, .command = cmd, .repeat = false}};
    furi_message_queue_put(a->tx_q, &is, 0);
}

static uint8_t test_bit_sira(uint8_t test) {
    return test; /* 0 power, 1 mute, 2 vol_up: UirFam.test_cmd sirasi */
}

static void tara_model_guncelle(App* a) {
    /* mtx tutulurken cagrilir */
    int32_t g = a->gonderilen;
    uint16_t l = (g >= 0 && g < a->liste_say) ? a->liste[g] : 0xFFFF;
    const UirFam* f = (l != 0xFFFF && !(l & LISTE_HAM)) ? &a->db.fam[l] : NULL;
    const UirHamSet* hs = (l != 0xFFFF && (l & LISTE_HAM)) ? &a->db.hamset[l & ~LISTE_HAM] : NULL;
    with_view_model(
        a->v_tara,
        TaraModel * m,
        {
            m->pos = g < 0 ? 0 : (uint16_t)g;
            m->toplam = a->liste_say;
            m->calis = a->tara_calis;
            m->bitti = !a->tara_calis && a->liste_say && g == a->liste_say - 1;
            m->gecikme = a->gecikme;
            m->test = a->test;
            m->secim = a->tara_secim;
            m->tv = a->kat == KatTv;
            m->isi = a->kat == KatIsi;
            m->uyari = a->tara_uyari;
            strlcpy(m->marka, a->marka_idx >= 0 ? a->marka_ad : "", sizeof(m->marka));
            m->ham = hs != NULL;
            if(hs) {
                strlcpy(m->set_ad, hs->ad, sizeof(m->set_ad));
                strlcpy(m->proto, "HAM", sizeof(m->proto));
                m->addr = 0;
                m->cmd = 0;
            } else if(f) {
                UirSet st;
                strlcpy(
                    m->set_ad, uir_db_set(&a->db, f->set, &st) ? st.ad : "?", sizeof(m->set_ad));
                strlcpy(m->proto, a->db.proto[f->proto], sizeof(m->proto));
                m->addr = f->address;
                m->cmd = f->test_cmd[test_bit_sira(a->test)];
            } else {
                m->set_ad[0] = 0;
                m->proto[0] = 0;
            }
        },
        true);
}

/* sira g'deki ailenin test kodunu kuyruga koyar (mtx tutulurken) */
static void tara_gonder(App* a, int32_t g) {
    if(g < 0 || g >= a->liste_say) return;
    a->gonderilen = g;
    uint16_t l = a->liste[g];
    if(l & LISTE_HAM) {
        tx_kuyruk_ham(a, a->db.hamset[l & ~LISTE_HAM].test[a->test]);
    } else {
        const UirFam* f = &a->db.fam[l];
        tx_kuyruk(a, a->proto_enum[f->proto], f->address, f->test_cmd[test_bit_sira(a->test)]);
    }
    tara_model_guncelle(a);
}

static int32_t tx_dongu(void* ctx) {
    App* a = ctx;
    TxIs is;
    while(true) {
        furi_mutex_acquire(a->mtx, FuriWaitForever);
        uint32_t bekle = a->tara_calis ? a->gecikme : 250;
        furi_mutex_release(a->mtx);

        if(furi_message_queue_get(a->tx_q, &is, bekle) == FuriStatusOk) {
            if(is.tur == TxDur) break;
            tx_gonder_simdi(a, &is);
            continue;
        }
        furi_mutex_acquire(a->mtx, FuriWaitForever);
        if(a->tara_calis) {
            int32_t s = a->gonderilen + 1;
            if(s >= a->liste_say) {
                a->tara_calis = false;
                tara_model_guncelle(a);
                notification_message(a->notif, &sequence_double_vibro);
            } else {
                tara_gonder(a, s);
            }
        }
        furi_mutex_release(a->mtx);
    }
    return 0;
}

/* ---------- kumanda ---------- */

static void kumanda_submenu_cb(void* ctx, uint32_t idx);

static bool tus_var(App* a, const char* ad) {
    for(uint16_t i = 0; i < a->tus_say; i++)
        if(strcmp(a->tus[i].ad, ad) == 0) return true;
    return false;
}

static void tuslari_temizle(App* a) {
    for(uint16_t i = 0; i < a->tus_say; i++) {
        free(a->tus[i].veri);
        a->tus[i].veri = NULL;
    }
    a->tus_say = 0;
}

/* ---- favoriler: /ext/favorites.txt, satir basina bir yol (Arsiv uygulamasiyla ayni dosya) ---- */

static bool fav_satir_oku(File* f, FuriString* satir) {
    furi_string_reset(satir);
    char c;
    bool okundu = false;
    while(storage_file_read(f, &c, 1) == 1) {
        okundu = true;
        if(c == '\n') return true;
        if(c != '\r') furi_string_push_back(satir, c);
    }
    return okundu;
}

static bool fav_var(App* a, const char* yol) {
    File* f = storage_file_alloc(a->storage);
    FuriString* satir = furi_string_alloc();
    bool var = false;
    if(storage_file_open(f, FAV_YOL, FSAM_READ, FSOM_OPEN_EXISTING))
        while(!var && fav_satir_oku(f, satir))
            var = furi_string_equal_str(satir, yol);
    storage_file_close(f);
    storage_file_free(f);
    furi_string_free(satir);
    return var;
}

static bool fav_ekle(App* a, const char* yol) {
    if(fav_var(a, yol)) return true;
    File* f = storage_file_alloc(a->storage);
    bool ok = storage_file_open(f, FAV_YOL, FSAM_WRITE, FSOM_OPEN_APPEND) &&
              storage_file_write(f, yol, strlen(yol)) == strlen(yol) &&
              storage_file_write(f, "\n", 1) == 1;
    storage_file_close(f);
    storage_file_free(f);
    return ok;
}

/* Yolu favorilerden cikarir (yeni == NULL) ya da yenisiyle degistirir; diger satirlara (.sub, .nfc ...) dokunmaz.
 * Yeni liste once gecici dosyaya tam yazilir; yazma yarim kalirsa asil liste degismez. */
static bool fav_degistir(App* a, const char* yol, const char* yeni) {
    File* o = storage_file_alloc(a->storage);
    File* n = storage_file_alloc(a->storage);
    FuriString* satir = furi_string_alloc();
    bool bulundu = false;
    bool ok = storage_file_open(o, FAV_YOL, FSAM_READ, FSOM_OPEN_EXISTING) &&
              storage_file_open(n, FAV_GECICI, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    while(ok && fav_satir_oku(o, satir)) {
        if(furi_string_equal_str(satir, yol)) {
            if(!yeni || bulundu) {
                bulundu = true;
                continue;
            }
            bulundu = true;
            furi_string_set_str(satir, yeni);
        }
        furi_string_push_back(satir, '\n');
        size_t k = furi_string_size(satir);
        ok = storage_file_write(n, furi_string_get_cstr(satir), k) == k;
    }
    if(ok)
        ok = storage_file_eof(o) &&
             storage_file_get_error(o) == FSE_OK; /* okuma hatasi dosya sonu sanilmasin */
    storage_file_close(o);
    if(!storage_file_close(n)) ok = false;
    storage_file_free(o);
    storage_file_free(n);
    furi_string_free(satir);
    if(ok && bulundu) return storage_common_rename(a->storage, FAV_GECICI, FAV_YOL) == FSE_OK;
    storage_common_remove(a->storage, FAV_GECICI);
    return false;
}

static void kumanda_menu_kur(App* a) {
    submenu_reset(a->kumanda);
    UirSet st;
    if(!a->dosya_kumanda)
        strlcpy(
            a->baslik,
            a->hamset_idx >= 0 ? a->db.hamset[a->hamset_idx].ad :
            a->set_idx >= 0 && uir_db_set(&a->db, a->set_idx, &st) ? st.ad :
                                                                     Y(Y_BILINMEYEN),
            sizeof(a->baslik));
    submenu_set_header(a->kumanda, a->baslik);
    if(!a->dosya_kumanda) {
        submenu_add_item(a->kumanda, Y(Y_FAV_EKLE), MENU_FAVORI, kumanda_submenu_cb, a);
        submenu_add_item(a->kumanda, Y(Y_KAYDET), MENU_KAYDET, kumanda_submenu_cb, a);
        if(a->hamset_idx < 0 || a->db.hamset[a->hamset_idx].kod)
            submenu_add_item(a->kumanda, Y(Y_GEZGIN_MENU), MENU_GEZGIN, kumanda_submenu_cb, a);
    }
    for(uint16_t i = 0; i < a->tus_say; i++)
        submenu_add_item(a->kumanda, a->tus[i].ad, i, kumanda_submenu_cb, a);
    if(a->dosya_kumanda)
        submenu_add_item(a->kumanda, Y(Y_FAV_CIKAR), MENU_FAV_CIKAR, kumanda_submenu_cb, a);
}

/* setin butun ailelerinden adli tuslari toplar; ayni ad bir kez */
/* ham set: kaynak dosyanin adli ham tuslari */
static void kumanda_ac_ham(App* a, int16_t hs_idx) {
    const UirHamSet* hs = &a->db.hamset[hs_idx];
    a->dosya_kumanda = false;
    a->hamset_idx = hs_idx;
    a->set_idx = -1;
    a->gezgin_fam = -1;
    tuslari_temizle(a);
    for(uint16_t j = 0; j < hs->ham_count && a->tus_say < MAX_TUS; j++) {
        UirHam h;
        if(!uir_db_ham(&a->db, hs->ham_first + j, &h)) continue;
        const char* ad = uir_db_ad(&a->db, h.ad);
        if(!ad || tus_var(a, ad)) continue;
        Tus* t = &a->tus[a->tus_say++];
        memset(t, 0, sizeof(*t));
        t->ham = true;
        t->ham_idx = hs->ham_first + j;
        if(hs->kod) {
            t->kod = hs->kod;
            t->addr = hs->adres;
            t->cmd = h.komut;
        }
        strlcpy(t->ad, ad, sizeof(t->ad));
    }
    kumanda_menu_kur(a);
    view_dispatcher_switch_to_view(a->vd, VKumanda);
}

static void kumanda_ac(App* a, int16_t set_idx, int16_t gezgin_fam) {
    a->dosya_kumanda = false;
    a->hamset_idx = -1;
    a->set_idx = set_idx;
    tuslari_temizle(a);
    a->gezgin_fam = gezgin_fam;
    if(set_idx >= 0) {
        UirSet st;
        if(!uir_db_set(&a->db, set_idx, &st)) st.fam_count = 0;
        const UirSet* s = &st;
        if(a->gezgin_fam < 0) a->gezgin_fam = s->fam_first;
        for(uint16_t fi = s->fam_first; fi < s->fam_first + s->fam_count; fi++) {
            const UirFam* f = &a->db.fam[fi];
            if(!fam_gecerli(a, f)) continue;
            UirCmd* c = malloc(sizeof(UirCmd) * f->cmd_count);
            uint16_t n = uir_db_komutlar(&a->db, f, c, f->cmd_count);
            for(uint16_t j = 0; j < n && a->tus_say < MAX_TUS; j++) {
                const char* ad = uir_db_ad(&a->db, c[j].ad);
                if(!ad || tus_var(a, ad)) continue;
                Tus* t = &a->tus[a->tus_say++];
                memset(t, 0, sizeof(*t));
                t->proto = a->proto_enum[f->proto];
                t->addr = f->address;
                t->cmd = c[j].command;
                strlcpy(t->ad, ad, sizeof(t->ad));
            }
            free(c);
        }
    }
    kumanda_menu_kur(a);
    view_dispatcher_switch_to_view(a->vd, VKumanda);
}

static void kayit_ad_oner(App* a) {
    const char* s = a->hamset_idx >= 0 ? a->db.hamset[a->hamset_idx].ad + 2 /* "~ " */ :
                    a->set_idx >= 0    ? a->baslik :
                                         Y(Y_KUMANDA);
    size_t j = 0;
    for(size_t i = 0; s[i] && s[i] != '/' && j < 15; i++) {
        char c = s[i];
        if((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))
            a->kayit_ad[j++] = c;
    }
    a->kayit_ad[j] = 0;
    if(j == 0) strlcpy(a->kayit_ad, Y(Y_KUMANDA), sizeof(a->kayit_ad));
    strlcat(a->kayit_ad, Y(Y_BULUNAN), sizeof(a->kayit_ad));
}

static bool kumanda_kaydet(App* a, const char* ad) {
    storage_simply_mkdir(a->storage, KAYIT_DIZIN);
    FuriString* yol = furi_string_alloc_printf("%s/%s.ir", KAYIT_DIZIN, ad);
    for(int n = 2; storage_file_exists(a->storage, furi_string_get_cstr(yol)) && n < 100; n++)
        furi_string_printf(yol, "%s/%s_%d.ir", KAYIT_DIZIN, ad, n);

    FlipperFormat* ff = flipper_format_file_alloc(a->storage);
    bool ok = flipper_format_file_open_new(ff, furi_string_get_cstr(yol)) &&
              flipper_format_write_header_cstr(ff, "IR signals file", 1);
    for(uint16_t i = 0; ok && i < a->tus_say; i++) {
        const Tus* t = &a->tus[i];
        if(t->ham || t->kod) {
            UirHam h = {0};
            uint32_t* sure = NULL;
            if(t->ham) {
                ok = uir_db_ham(&a->db, t->ham_idx, &h);
                sure = ok ? malloc(sizeof(uint32_t) * h.n) : NULL;
                ok = ok && uir_db_ham_sureler(&a->db, &h, sure);
            } else {
                sure = malloc(sizeof(uint32_t) * SENTEZ_MAX);
                h.n = uir_kod_uret(t->kod, (uint16_t)t->addr, (uint16_t)t->cmd, sure, SENTEZ_MAX);
                h.frekans = uir_kod_frekans(t->kod);
                h.duty = 0.33f;
                ok = h.n > 0;
            }
            ok = ok && flipper_format_write_comment_cstr(ff, "") &&
                 flipper_format_write_string_cstr(ff, "name", t->ad) &&
                 flipper_format_write_string_cstr(ff, "type", "raw") &&
                 flipper_format_write_uint32(ff, "frequency", &h.frekans, 1) &&
                 flipper_format_write_float(ff, "duty_cycle", &h.duty, 1) &&
                 flipper_format_write_uint32(ff, "data", sure, h.n);
            free(sure);
            continue;
        }
        uint8_t addr[4], cmd[4];
        memcpy(addr, &t->addr, 4);
        memcpy(cmd, &t->cmd, 4);
        ok = flipper_format_write_comment_cstr(ff, "") &&
             flipper_format_write_string_cstr(ff, "name", t->ad) &&
             flipper_format_write_string_cstr(ff, "type", "parsed") &&
             flipper_format_write_string_cstr(
                 ff, "protocol", infrared_get_protocol_name(t->proto)) &&
             flipper_format_write_hex(ff, "address", addr, 4) &&
             flipper_format_write_hex(ff, "command", cmd, 4);
    }
    flipper_format_file_close(ff);
    flipper_format_free(ff);
    if(ok) {
        const char* y = furi_string_get_cstr(yol);
        const char* kisa = strrchr(y, '/');
        static char baslik[40];
        if(a->kayit_favori) ok = fav_ekle(a, y);
        snprintf(
            baslik,
            sizeof(baslik),
            Y(a->kayit_favori ? Y_FAV_EKLENDI : Y_KAYDEDILDI),
            kisa ? kisa + 1 : y);
        submenu_set_header(a->kumanda, baslik);
        furi_string_set(a->kayit_yol, yol);
    }
    furi_string_free(yol);
    return ok;
}

static void ad_giris_cb(void* ctx) {
    App* a = ctx;
    bool ok = kumanda_kaydet(a, a->kayit_ad);
    notification_message(a->notif, ok ? &sequence_success : &sequence_error);
    if(!ok) submenu_set_header(a->kumanda, Y(Y_KAYIT_HATA));
    view_dispatcher_switch_to_view(a->vd, VKumanda);
}

static void gezgin_ac(App* a);
static void fav_sor(App* a, uint8_t idx);
static void fav_islem_ac(App* a, uint8_t idx);

static void kumanda_submenu_cb(void* ctx, uint32_t idx) {
    App* a = ctx;
    if(idx == MENU_KAYDET || idx == MENU_FAVORI) {
        a->kayit_favori = idx == MENU_FAVORI;
        if(a->tus_say == 0) {
            notification_message(a->notif, &sequence_error);
            return;
        }
        kayit_ad_oner(a);
        text_input_set_header_text(a->ad_giris, Y(Y_DOSYA_ADI));
        text_input_set_result_callback(
            a->ad_giris, ad_giris_cb, a, a->kayit_ad, sizeof(a->kayit_ad), false);
        view_dispatcher_switch_to_view(a->vd, VAd);
    } else if(idx == MENU_FAV_CIKAR) {
        fav_sor(a, a->fav_sec);
    } else if(idx == MENU_GEZGIN) {
        if(a->hamset_idx >= 0 && !a->db.hamset[a->hamset_idx].kod) {
            notification_message(a->notif, &sequence_error); /* protokolu bilinmeyen ham set */
            return;
        }
        gezgin_ac(a);
    } else if(idx < a->tus_say) {
        tus_gonder(a, &a->tus[idx]);
    }
}

/* ---------- tarama ekrani ---------- */

/* secim ekraninda Yukari/Asagi sirasi: Ses+, Mute, Power (UirFam.test_cmd indeksleri) */
static const uint8_t test_sira[3] = {2, 1, 0};
static const Icon* test_ikon(uint8_t test, bool isi) {
    if(isi && test) return test == 1 ? &I_salin_10x10 : &I_saat_10x10;
    return test == 2 ? &I_ses_10x10 : test == 1 ? &I_mute_10x10 : &I_power_10x10;
}

/* menuden: once deneme tusu secilir */
static void tara_ac(App* a) {
    furi_mutex_acquire(a->mtx, FuriWaitForever);
    a->tara_calis = false;
    a->liste_say = 0;
    a->gonderilen = -1;
    a->tara_secim = true;
    a->tara_uyari = a->kat == KatIsi;
    tara_model_guncelle(a);
    furi_mutex_release(a->mtx);
    view_dispatcher_switch_to_view(a->vd, VTara);
}

/* k ile l ayni deneme kodunu mu gonderir? ref: k ham ise suresi (onceden okunmus) */
static bool
    kod_ayni(App* a, uint16_t k, const uint16_t* ref, uint16_t ref_n, uint16_t l, uint16_t* gecici) {
    if((k ^ l) & LISTE_HAM) return false;
    if(!(k & LISTE_HAM)) {
        const UirFam *x = &a->db.fam[k], *y = &a->db.fam[l];
        return (y->test_mask & (1 << a->test)) && x->proto == y->proto &&
               x->address == y->address && x->test_cmd[a->test] == y->test_cmd[a->test];
    }
    uint16_t h = a->db.hamset[l & ~LISTE_HAM].test[a->test], n;
    return h != 0xFFFF && uir_db_ham_bas(&a->db, h, gecici, &n) &&
           uir_sure_benzer(ref, ref_n, gecici, n);
}

/* k'nin deneme kodunu kullananlari kaynak listesinden out'a yazar; sayi doner */
static uint16_t
    kod_ayni_topla(App* a, uint16_t k, const uint16_t* kaynak, uint16_t say, uint16_t* out) {
    uint16_t* ref = malloc(sizeof(uint16_t) * UIR_BENZER_MAX * 2);
    uint16_t ref_n = 0, n = 0;
    if((k & LISTE_HAM) &&
       !uir_db_ham_bas(&a->db, a->db.hamset[k & ~LISTE_HAM].test[a->test], ref, &ref_n))
        say = 0;
    for(uint16_t i = 0; i < say; i++)
        if(kaynak[i] == k || kod_ayni(a, k, ref, ref_n, kaynak[i], ref + UIR_BENZER_MAX))
            out[n++] = kaynak[i];
    free(ref);
    return n;
}

/* mtx tutulurken; liste hazirsa taramayi baslatir. Isiticida kendiliginden ilerlemez: ilk kod
 * gonderilir, sonrakileri kullanici tek tek ister */
static void tara_yurut(App* a) {
    a->gonderilen = -1;
    a->tara_secim = false;
    a->tara_calis = a->kat != KatIsi;
    if(a->kat == KatIsi) tara_gonder(a, 0);
}

/* mtx tutulurken; liste bos kalirsa false */
static bool tara_baslat(App* a) {
    uint8_t bit = 1 << a->test;
    a->liste_say = 0;
    if(a->marka_idx >= 0) {
        UirMarka r;
        uint16_t kod[MARKA_KOD_MAX];
        uint16_t n = uir_db_marka(&a->db, a->marka_idx, &r) ?
                         uir_db_marka_kodlari(&a->db, &r, kod, MARKA_KOD_MAX) :
                         0;
        for(uint16_t j = 0; j < n; j++) {
            uint16_t k = kod[j];
            bool uygun = (k & LISTE_HAM) ?
                             a->db.hamset[k & ~LISTE_HAM].test[a->test] != 0xFFFF :
                             ((a->db.fam[k].test_mask & bit) && fam_gecerli(a, &a->db.fam[k]));
            if(!uygun) continue;
            if(a->kat == KatIsi) { /* ayni kod bir kez gitsin */
                uint16_t ayni[MARKA_KOD_MAX];
                if(kod_ayni_topla(a, k, a->liste, a->liste_say, ayni)) continue;
            }
            a->liste[a->liste_say++] = k;
        }
        if(!a->liste_say) return false;
        tara_yurut(a);
        return true;
    }
    /* cozulemeyen ham sinyaller en sonda; isiticida basta (en yaygin kodlar onlarda) */
    for(uint8_t tur = 0; tur < 2; tur++) {
        bool ham = (tur == 1) != (a->kat == KatIsi);
        for(uint16_t i = 0; ham && i < a->db.h.n_hamset; i++)
            if(a->db.hamset[i].tara & bit) a->liste[a->liste_say++] = LISTE_HAM | i;
        for(uint16_t i = 0; !ham && i < a->db.h.n_fam; i++) {
            const UirFam* f = &a->db.fam[i];
            if(!(f->test_mask & bit) || !fam_gecerli(a, f)) continue;
            bool var = false;
            for(uint16_t j = 0; a->kat == KatIsi && j < a->liste_say && !var; j++)
                var = kod_ayni(a, i, NULL, 0, a->liste[j], NULL);
            if(!var) a->liste[a->liste_say++] = i;
        }
    }
    if(!a->liste_say) return false;
    tara_yurut(a);
    return true;
}

static void tara_ciz(Canvas* c, void* model) {
    TaraModel* m = model;
    char s[48];
    canvas_clear(c);

    if(m->uyari) {
        canvas_set_font(c, FontPrimary);
        canvas_draw_str_aligned(c, 64, 2, AlignCenter, AlignTop, Y(Y_ISI_BASLIK));
        canvas_set_font(c, FontSecondary);
        elements_multiline_text_aligned(c, 64, 16, AlignCenter, AlignTop, Y(Y_ISI_UYARI));
        elements_button_center(c, Y(Y_ISI_TAMAM));
        return;
    }
    if(m->secim) {
        canvas_set_font(c, FontPrimary);
        canvas_draw_str(c, 0, 10, Y(Y_DENEME));
        canvas_set_font(c, FontSecondary);
        const char* kapali = m->tv ? Y(Y_TV_KAPALI) : Y(Y_CIHAZ_KAPALI);
        const char* acik = m->tv ? Y(Y_TV_ACIK) : Y(Y_CIHAZ_ACIK);
        /* isitici: Power da acikken denenir, dogru kod cihazi kapatir */
        const char* aciklama[3] = {m->isi ? acik : kapali, acik, acik};
        for(uint8_t i = 0; i < 3; i++) {
            uint8_t t = test_sira[i];
            int y = 14 + i * 12;
            if(t == m->test) {
                canvas_draw_rbox(c, 0, y, 128, 12, 2);
                canvas_set_color(c, ColorWhite);
            }
            canvas_draw_icon(c, 3, y + 1, test_ikon(t, m->isi));
            canvas_draw_str(c, 17, y + 10, test_ad(t, m->isi));
            canvas_draw_str_aligned(c, 124, y + 2, AlignRight, AlignTop, aciklama[t]);
            canvas_set_color(c, ColorBlack);
        }
        elements_button_center(c, Y(Y_BASLA));
        return;
    }

    canvas_draw_icon(c, 0, 0, test_ikon(m->test, m->isi));
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 14, 9, m->marka[0] ? m->marka : test_ad(m->test, m->isi));
    canvas_set_font(c, FontSecondary);
    snprintf(s, sizeof(s), "%u / %u", m->toplam ? m->pos + 1 : 0, m->toplam);
    canvas_draw_str_aligned(c, 127, 1, AlignRight, AlignTop, s);

    FuriString* ad = furi_string_alloc_set(m->set_ad[0] ? m->set_ad : "-");
    elements_string_fit_width(c, ad, 128);
    canvas_draw_str(c, 0, 21, furi_string_get_cstr(ad));
    furi_string_free(ad);
    if(m->ham)
        canvas_draw_str(c, 0, 30, Y(Y_HAM));
    else if(m->proto[0]) {
        snprintf(
            s,
            sizeof(s),
            Y(Y_ADRES_KOMUT),
            m->proto,
            (unsigned long)m->addr,
            (unsigned long)m->cmd);
        FuriString* p = furi_string_alloc_set(s);
        elements_string_fit_width(c, p, 128);
        canvas_draw_str(c, 0, 30, furi_string_get_cstr(p));
        furi_string_free(p);
    }
    elements_progress_bar(c, 0, 33, 128, m->toplam ? (float)(m->pos + 1) / m->toplam : 0);

    if(m->calis) {
        snprintf(s, sizeof(s), Y(Y_GONDERILIYOR), m->gecikme);
        canvas_draw_str_aligned(c, 64, 44, AlignCenter, AlignTop, s);
        elements_button_left(c, Y(Y_YAVAS));
        elements_button_center(c, Y(Y_DUR));
        elements_button_right(c, Y(Y_HIZLI));
    } else {
        canvas_draw_str_aligned(
            c,
            64,
            44,
            AlignCenter,
            AlignTop,
            m->bitti ? Y(Y_BITTI) : Y(m->isi ? Y_TEK_TEK : Y_DURAKLADI));
        elements_button_left(c, Y(Y_ONCEKI));
        elements_button_center(c, Y(Y_BU));
        elements_button_right(c, Y(Y_SONRAKI));
    }
}

static void kod_ac(App* a, uint16_t k) {
    if(k & LISTE_HAM)
        kumanda_ac_ham(a, (int16_t)(k & ~LISTE_HAM));
    else
        kumanda_ac(a, a->db.fam[k].set, (int16_t)k);
}

static void secenek_cb(void* ctx, uint32_t k) {
    kumanda_geri = VSecenek;
    kod_ac(ctx, (uint16_t)k);
}

/* tepki veren kodu birden cok kumanda kullaniyorsa hangisi oldugunu sorar, yoksa dogrudan acar */
static void secenek_ac(App* a, uint16_t k) {
    uint16_t top = a->db.h.n_fam + a->db.h.n_hamset, say = 0;
    uint16_t* kaynak = malloc(sizeof(uint16_t) * (top + MARKA_KOD_MAX) * 2);
    uint16_t* out = kaynak + top + MARKA_KOD_MAX;
    UirMarka r;
    if(a->marka_idx >= 0) {
        if(uir_db_marka(&a->db, a->marka_idx, &r))
            say = uir_db_marka_kodlari(&a->db, &r, kaynak, MARKA_KOD_MAX);
    } else {
        for(uint16_t i = 0; i < a->db.h.n_fam; i++)
            kaynak[say++] = i;
        for(uint16_t i = 0; i < a->db.h.n_hamset; i++)
            kaynak[say++] = LISTE_HAM | i;
    }
    uint16_t n = kod_ayni_topla(a, k, kaynak, say, out);
    if(n < 2) {
        kumanda_geri = VMenu;
        kod_ac(a, k);
    } else {
        submenu_reset(a->secenek);
        snprintf(a->secenek_baslik, sizeof(a->secenek_baslik), Y(Y_AYNI_KOD), n);
        submenu_set_header(a->secenek, a->secenek_baslik);
        for(uint16_t i = 0; i < n; i++) {
            UirSet st;
            const char* ad = (out[i] & LISTE_HAM) ? a->db.hamset[out[i] & ~LISTE_HAM].ad :
                             uir_db_set(&a->db, a->db.fam[out[i]].set, &st) ? st.ad :
                                                                              "?";
            submenu_add_item(
                a->secenek, strncmp(ad, "~ ", 2) ? ad : ad + 2, out[i], secenek_cb, a);
        }
        view_dispatcher_switch_to_view(a->vd, VSecenek);
    }
    free(kaynak);
}

static bool tara_giris(InputEvent* e, void* ctx) {
    App* a = ctx;
    bool kisa = e->type == InputTypeShort;
    bool tekrar = kisa || e->type == InputTypeRepeat;
    if(e->key == InputKeyBack) {
        if(!kisa) return true;
        furi_mutex_acquire(a->mtx, FuriWaitForever);
        a->tara_calis = false;
        furi_mutex_release(a->mtx);
        view_dispatcher_switch_to_view(a->vd, VMenu);
        return true;
    }
    furi_mutex_acquire(a->mtx, FuriWaitForever);
    int32_t ac = -1;
    if(a->tara_uyari) {
        if(e->key == InputKeyOk && kisa) a->tara_uyari = false;
    } else if(a->tara_secim) {
        uint8_t i = 0;
        while(test_sira[i] != a->test)
            i++;
        if(e->key == InputKeyUp && kisa) a->test = test_sira[(i + 2) % 3];
        if(e->key == InputKeyDown && kisa) a->test = test_sira[(i + 1) % 3];
        if(e->key == InputKeyOk && kisa && !tara_baslat(a))
            notification_message(a->notif, &sequence_error); /* bu markada bu tus yok */
    } else if(a->tara_calis) {
        if(e->key == InputKeyOk && kisa) {
            a->tara_calis = false;
        } else if((e->key == InputKeyLeft || e->key == InputKeyRight) && tekrar) {
            /* Sol: yavas (gecikme artar), Sag: hizli */
            int g = a->gecikme + (e->key == InputKeyLeft ? 50 : -50);
            if(g >= GECIKME_MIN && g <= GECIKME_MAX) a->gecikme = (uint16_t)g;
        }
    } else {
        if(e->key == InputKeyOk && kisa && a->gonderilen >= 0) {
            ac = a->liste[a->gonderilen];
        } else if(
            e->key == InputKeyDown && kisa && a->kat != KatIsi &&
            a->gonderilen < a->liste_say - 1) {
            a->tara_calis = true;
        } else if(e->key == InputKeyLeft && (a->kat == KatIsi ? kisa : tekrar)) {
            tara_gonder(a, a->gonderilen > 0 ? a->gonderilen - 1 : 0);
        } else if(e->key == InputKeyRight && (a->kat == KatIsi ? kisa : tekrar)) {
            tara_gonder(a, a->gonderilen + 1);
        } else if(e->key == InputKeyUp && kisa) {
            tara_gonder(a, a->gonderilen < 0 ? 0 : a->gonderilen);
        }
    }
    tara_model_guncelle(a);
    furi_mutex_release(a->mtx);
    if(ac >= 0) {
        notification_message(a->notif, &sequence_success);
        if(a->kat == KatIsi)
            secenek_ac(a, (uint16_t)ac);
        else
            kod_ac(a, (uint16_t)ac);
    }
    return true;
}

/* ---------- tani ekrani ---------- */

static void tani_rx_cb(void* ctx, InfraredWorkerSignal* sig) {
    App* a = ctx;
    if(!infrared_worker_signal_is_decoded(sig)) return;
    const InfraredMessage* m = infrared_worker_get_decoded_signal(sig);
    int fam = uir_db_aile_komutla_bul(
        &a->db, infrared_get_protocol_name(m->protocol), m->address, m->command);
    with_view_model(
        a->v_tani,
        TaniModel * t,
        {
            t->var = true;
            t->proto = m->protocol;
            t->addr = m->address;
            t->cmd = m->command;
            t->fam = fam;
            UirSet st;
            strlcpy(
                t->set_ad,
                fam >= 0 && uir_db_set(&a->db, a->db.fam[fam].set, &st) ? st.ad : "",
                sizeof(t->set_ad));
        },
        true);
    notification_message(a->notif, &sequence_single_vibro);
}

static void tani_baslat(App* a) {
    with_view_model(a->v_tani, TaniModel * t, { t->var = false; }, true);
    a->rx = infrared_worker_alloc();
    infrared_worker_rx_enable_signal_decoding(a->rx, true);
    infrared_worker_rx_enable_blink_on_receiving(a->rx, true);
    infrared_worker_rx_set_received_signal_callback(a->rx, tani_rx_cb, a);
    infrared_worker_rx_start(a->rx);
    view_dispatcher_switch_to_view(a->vd, VTani);
}

static void tani_durdur(App* a) {
    if(!a->rx) return;
    infrared_worker_rx_stop(a->rx);
    infrared_worker_free(a->rx);
    a->rx = NULL;
}

static void tani_ciz(Canvas* c, void* model) {
    TaniModel* t = model;
    char s[48];
    canvas_clear(c);
    canvas_draw_icon(c, 0, 0, &I_tani_14x14);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 18, 11, Y(Y_TANI));
    canvas_set_font(c, FontSecondary);
    if(!t->var) {
        elements_multiline_text_aligned(c, 64, 22, AlignCenter, AlignTop, Y(Y_TANI_ACIKLAMA));
        return;
    }
    snprintf(
        s,
        sizeof(s),
        Y(Y_ADRES_KOMUT),
        infrared_get_protocol_name(t->proto),
        (unsigned long)t->addr,
        (unsigned long)t->cmd);
    FuriString* p = furi_string_alloc_set(s);
    elements_string_fit_width(c, p, 128);
    canvas_draw_str(c, 0, 25, furi_string_get_cstr(p));
    furi_string_free(p);
    if(t->fam >= 0) {
        canvas_set_font(c, FontPrimary);
        canvas_draw_str(c, 0, 38, Y(Y_BULUNDU));
        canvas_set_font(c, FontSecondary);
        FuriString* ad = furi_string_alloc_set(t->set_ad);
        elements_string_fit_width(c, ad, 128);
        canvas_draw_str(c, 0, 48, furi_string_get_cstr(ad));
        furi_string_free(ad);
        elements_button_center(c, Y(Y_KUMANDA));
    } else {
        canvas_draw_str(c, 0, 38, Y(Y_YOK));
        elements_button_center(c, Y(Y_GEZGIN_BTN));
    }
}

static bool tani_giris(InputEvent* e, void* ctx) {
    App* a = ctx;
    if(e->type != InputTypeShort) return true;
    if(e->key == InputKeyBack) {
        tani_durdur(a);
        view_dispatcher_switch_to_view(a->vd, VMenu);
    } else if(e->key == InputKeyOk) {
        TaniModel t;
        with_view_model(a->v_tani, TaniModel * m, { t = *m; }, false);
        if(!t.var) return true;
        tani_durdur(a);
        if(t.fam >= 0) {
            kumanda_ac(a, a->db.fam[t.fam].set, (int16_t)t.fam);
        } else {
            /* veritabaninda olmayan aile: bos kumanda + gezgin bu adreste */
            a->set_idx = -1;
            a->hamset_idx = -1;
            tuslari_temizle(a);
            a->gezgin_fam = -1;
            kumanda_menu_kur(a);
            with_view_model(
                a->v_gezgin,
                GezginModel * g,
                {
                    g->kod = 0;
                    g->proto = t.proto;
                    g->addr = t.addr;
                    g->cmd = t.cmd;
                },
                false);
            gezgin_ac(a);
        }
    }
    return true;
}

/* ---------- komut gezgini ---------- */

static void gezgin_bilinen(App* a, GezginModel* g) {
    g->bilinen[0] = 0;
    for(uint16_t i = 0; i < a->tus_say; i++) {
        const Tus* t = &a->tus[i];
        bool ayni = g->kod ? (t->kod == g->kod) : (!t->ham && !t->kod && t->proto == g->proto);
        if(ayni && t->addr == g->addr && t->cmd == g->cmd) {
            strlcpy(g->bilinen, t->ad, sizeof(g->bilinen));
            return;
        }
    }
}

static void gezgin_ac(App* a) {
    with_view_model(
        a->v_gezgin,
        GezginModel * g,
        {
            if(a->hamset_idx >= 0 && a->db.hamset[a->hamset_idx].kod) {
                g->kod = a->db.hamset[a->hamset_idx].kod;
                g->addr = a->db.hamset[a->hamset_idx].adres;
                g->cmd = 0;
            } else if(a->gezgin_fam >= 0) {
                const UirFam* f = &a->db.fam[a->gezgin_fam];
                g->kod = 0;
                g->proto = a->proto_enum[f->proto];
                g->addr = f->address;
                g->cmd = 0;
            }
            uint8_t bit = g->kod ? uir_kod_komut_bit(g->kod) :
                                   infrared_get_protocol_command_length(g->proto);
            g->maske = bit >= 32 ? 0xFFFFFFFF : ((1UL << bit) - 1);
            g->cmd &= g->maske;
            g->eklenen = 0;
            gezgin_bilinen(a, g);
        },
        true);
    view_dispatcher_switch_to_view(a->vd, VGezgin);
}

static void gezgin_ciz(Canvas* c, void* model) {
    GezginModel* g = model;
    char s[48];
    canvas_clear(c);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 0, 10, Y(Y_GEZGIN));
    canvas_set_font(c, FontSecondary);
    snprintf(
        s,
        sizeof(s),
        Y(Y_ADRES),
        g->kod ? uir_kod_ad(g->kod) : infrared_get_protocol_name(g->proto),
        (unsigned long)g->addr);
    canvas_draw_str(c, 0, 22, s);
    canvas_set_font(c, FontPrimary); /* FontBigNumbers A-F icermez */
    snprintf(s, sizeof(s), "0x%02lX", (unsigned long)g->cmd);
    canvas_draw_str(c, 0, 40, s);
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 60, 34, g->bilinen[0] ? g->bilinen : Y(Y_ADSIZ));
    if(g->eklenen) {
        snprintf(s, sizeof(s), Y(Y_EKLENDI), g->eklenen);
        canvas_draw_str(c, 60, 44, s);
    }
    canvas_draw_str_aligned(c, 64, 44, AlignCenter, AlignTop, Y(Y_GEZGIN_IPUCU));
    elements_button_left(c, "-16");
    elements_button_center(c, Y(Y_GONDER));
    elements_button_right(c, "+16");
}

static bool gezgin_giris(InputEvent* e, void* ctx) {
    App* a = ctx;
    bool kisa = e->type == InputTypeShort;
    bool tekrar = kisa || e->type == InputTypeRepeat;
    if(e->key == InputKeyBack) {
        if(kisa) {
            kumanda_menu_kur(a);
            view_dispatcher_switch_to_view(a->vd, VKumanda);
        }
        return true;
    }
    GezginModel g;
    with_view_model(a->v_gezgin, GezginModel * m, { g = *m; }, false);
    int32_t d = 0;
    if(tekrar && e->key == InputKeyUp) d = 1;
    if(tekrar && e->key == InputKeyDown) d = -1;
    if(tekrar && e->key == InputKeyRight) d = 16;
    if(tekrar && e->key == InputKeyLeft) d = -16;
    if(d) {
        g.cmd = (g.cmd + (uint32_t)d) & g.maske;
        gezgin_bilinen(a, &g);
    } else if(e->key == InputKeyOk && kisa) {
        if(g.kod)
            tx_kuyruk_kod(a, g.kod, g.addr, g.cmd);
        else
            tx_kuyruk(a, g.proto, g.addr, g.cmd);
    } else if(e->key == InputKeyOk && e->type == InputTypeLong) {
        if(a->tus_say < MAX_TUS && !g.bilinen[0]) {
            Tus* t = &a->tus[a->tus_say++];
            memset(t, 0, sizeof(*t));
            t->kod = g.kod;
            t->proto = g.proto;
            t->addr = g.addr;
            t->cmd = g.cmd;
            snprintf(t->ad, sizeof(t->ad), Y(Y_OZEL), (unsigned long)(g.cmd & 0xFF));
            g.eklenen++;
            gezgin_bilinen(a, &g);
            notification_message(a->notif, &sequence_single_vibro);
        } else {
            notification_message(a->notif, &sequence_error);
        }
    }
    with_view_model(a->v_gezgin, GezginModel * m, { *m = g; }, true);
    return true;
}

/* ---------- menuler ---------- */

/* ---------- marka listesi (sanal: yalniz gorunen satirlar karttan okunur) ---------- */

static void marka_pencere(App* a, uint16_t pos) {
    uint16_t n = a->db.h.n_marka;
    with_view_model(
        a->v_marka,
        MarkaModel * m,
        {
            m->toplam = n;
            m->pos = pos;
            if(pos < m->ust) m->ust = pos;
            if(pos >= m->ust + MARKA_SATIR) m->ust = pos - MARKA_SATIR + 1;
            for(uint8_t i = 0; i < MARKA_SATIR; i++) {
                UirMarka r;
                if(m->ust + i < n && uir_db_marka(&a->db, m->ust + i, &r)) {
                    strlcpy(m->ad[i], r.ad, sizeof(m->ad[i]));
                    m->sayi[i] = r.sayi;
                } else {
                    m->ad[i][0] = 0;
                }
            }
        },
        true);
}

static void marka_ac(App* a) {
    with_view_model(a->v_marka, MarkaModel * m, { m->ust = 0; }, false);
    marka_pencere(a, 0);
    view_dispatcher_switch_to_view(a->vd, VMarka);
}

static void marka_ciz(Canvas* c, void* model) {
    MarkaModel* m = model;
    char s[8];
    canvas_clear(c);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 0, 10, Y(Y_MARKA_BASLIK));
    if(!m->toplam) return;
    /* gecerli harf: sag ustte, Sol/Sag ile atlanir */
    uint8_t sira = m->pos - m->ust;
    snprintf(s, sizeof(s), "<%c>", m->ad[sira][0] ? m->ad[sira][0] : '?');
    canvas_draw_str_aligned(c, 122, 1, AlignRight, AlignTop, s);
    canvas_set_font(c, FontSecondary);
    for(uint8_t i = 0; i < MARKA_SATIR && m->ad[i][0]; i++) {
        int y = 13 + i * 12;
        if(i == sira) {
            canvas_draw_rbox(c, 0, y, 123, 12, 2);
            canvas_set_color(c, ColorWhite);
        }
        canvas_draw_str(c, 3, y + 9, m->ad[i]);
        snprintf(s, sizeof(s), "%u", m->sayi[i]);
        canvas_draw_str_aligned(c, 119, y + 2, AlignRight, AlignTop, s);
        canvas_set_color(c, ColorBlack);
    }
    elements_scrollbar(c, m->pos, m->toplam);
}

static void marka_sec(App* a, uint16_t pos) {
    UirMarka r;
    uint16_t kod[MARKA_KOD_MAX];
    uint16_t n =
        uir_db_marka(&a->db, pos, &r) ? uir_db_marka_kodlari(&a->db, &r, kod, MARKA_KOD_MAX) : 0;
    if(!n) {
        notification_message(a->notif, &sequence_error);
        return;
    }
    if(n == 1) { /* tek kod: kumandayi dogrudan ac */
        if(kod[0] & LISTE_HAM)
            kumanda_ac_ham(a, (int16_t)(kod[0] & ~LISTE_HAM));
        else
            kumanda_ac(a, a->db.fam[kod[0]].set, (int16_t)kod[0]);
        return;
    }
    a->marka_idx = (int16_t)pos;
    strlcpy(a->marka_ad, r.ad, sizeof(a->marka_ad));
    tara_ac(a);
}

static bool marka_giris(InputEvent* e, void* ctx) {
    App* a = ctx;
    bool kisa = e->type == InputTypeShort;
    bool tekrar = kisa || e->type == InputTypeRepeat;
    if(e->key == InputKeyBack) {
        if(kisa) view_dispatcher_switch_to_view(a->vd, VMenu);
        return true;
    }
    uint16_t n = a->db.h.n_marka, pos;
    char harf;
    with_view_model(
        a->v_marka,
        MarkaModel * m,
        {
            pos = m->pos;
            harf = m->ad[m->pos - m->ust][0];
        },
        false);
    if(!n) return true;
    if(tekrar && e->key == InputKeyUp)
        pos = pos ? pos - 1 : n - 1;
    else if(tekrar && e->key == InputKeyDown)
        pos = pos + 1 < n ? pos + 1 : 0;
    else if(tekrar && e->key == InputKeyRight) {
        /* sonraki harfin ilk markasi */
        int h = (harf >= 'a' && harf <= 'z') ? harf - 'a' :
                (harf >= 'A' && harf <= 'Z') ? harf - 'A' :
                                               -1;
        for(int l = h + 1; l <= 26; l++)
            if(a->db.h.harf[l] > pos && a->db.h.harf[l] < n) {
                pos = a->db.h.harf[l];
                break;
            }
    } else if(tekrar && e->key == InputKeyLeft) {
        /* bulunulan harfin basi; zaten bastaysa onceki harfin basi */
        uint16_t hedef = 0;
        for(int l = 25; l >= 0; l--)
            if(a->db.h.harf[l] < pos) {
                hedef = a->db.h.harf[l];
                break;
            }
        pos = hedef;
    } else if(kisa && e->key == InputKeyOk) {
        marka_sec(a, pos);
        return true;
    }
    marka_pencere(a, pos);
    return true;
}

static void ayar_kaydet(App* a);
static void ana_menu_kur(App* a);
static void bag_ac(App* a);
static void fav_ac(App* a);

static void menu_cb(void* ctx, uint32_t idx) {
    App* a = ctx;
    kumanda_geri = VMenu;
    switch(idx) {
    case MenuTara:
        a->marka_idx = -1;
        tara_ac(a);
        break;
    case MenuTani:
        tani_baslat(a);
        break;
    case MenuDil:
        uir_dil = uir_dil == DilTr ? DilEn : DilTr;
        ayar_kaydet(a);
        ana_menu_kur(a);
        menu_set_selected_item(a->menu, MenuDil);
        break;
    case MenuKat: {
        furi_mutex_acquire(a->mtx, FuriWaitForever);
        a->tara_calis = false;
        db_kapat(a);
        uint8_t onceki = a->kat;
        a->kat = (a->kat + 1) % KatSayisi;
        if(!db_ac(a)) { /* dosya yoksa bir sonrakine gecme, eskisine don */
            notification_message(a->notif, &sequence_error);
            a->kat = onceki;
            db_ac(a);
        }
        a->set_idx = -1;
        a->hamset_idx = -1;
        a->gezgin_fam = -1;
        tuslari_temizle(a);
        a->gonderilen = -1;
        a->marka_idx = -1;
        furi_mutex_release(a->mtx);
        ayar_kaydet(a);
        ana_menu_kur(a);
        menu_set_selected_item(a->menu, MenuKat);
        break;
    }
    case MenuSetler:
        marka_ac(a);
        break;
    case MenuBag:
        bag_ac(a);
        break;
    case MenuFav:
        fav_ac(a);
        break;
    }
}

/* ---------- favoriler menusu ---------- */

/* .ir dosyasini okuyup kumanda olarak acar (protokollu ve ham tuslar) */
static bool dosya_kumanda_ac(App* a, const char* yol) {
    tuslari_temizle(a);
    FlipperFormat* ff = flipper_format_file_alloc(a->storage);
    FuriString* s = furi_string_alloc();
    uint32_t surum;
    bool ok = flipper_format_file_open_existing(ff, yol) &&
              flipper_format_read_header(ff, s, &surum);
    while(ok && a->tus_say < MAX_TUS && flipper_format_read_string(ff, "name", s)) {
        Tus* t = &a->tus[a->tus_say];
        memset(t, 0, sizeof(*t));
        strlcpy(t->ad, furi_string_get_cstr(s), sizeof(t->ad));
        if(!flipper_format_read_string(ff, "type", s)) break;
        if(furi_string_equal_str(s, "parsed")) {
            uint8_t adr[4] = {0}, kom[4] = {0};
            if(!flipper_format_read_string(ff, "protocol", s)) break;
            InfraredProtocol p = infrared_get_protocol_by_name(furi_string_get_cstr(s));
            if(!flipper_format_read_hex(ff, "address", adr, 4) ||
               !flipper_format_read_hex(ff, "command", kom, 4))
                break;
            if(!infrared_is_protocol_valid(p)) continue;
            t->proto = p;
            memcpy(&t->addr, adr, 4);
            memcpy(&t->cmd, kom, 4);
            a->tus_say++;
        } else if(furi_string_equal_str(s, "raw")) {
            uint32_t frek = 38000, n = 0;
            float duty = 0.33f;
            if(!flipper_format_read_uint32(ff, "frequency", &frek, 1) ||
               !flipper_format_read_float(ff, "duty_cycle", &duty, 1) ||
               !flipper_format_get_value_count(ff, "data", &n))
                break;
            if(n == 0 || n > 1024) continue;
            t->veri = malloc(sizeof(uint32_t) * n);
            if(!flipper_format_read_uint32(ff, "data", t->veri, n)) {
                free(t->veri);
                t->veri = NULL;
                break;
            }
            t->veri_n = (uint16_t)n;
            t->frek = frek;
            t->duty = duty;
            a->tus_say++;
        }
    }
    flipper_format_free(ff);
    furi_string_free(s);
    if(!a->tus_say) return false;
    const char* ad = strrchr(yol, '/');
    strlcpy(a->baslik, ad ? ad + 1 : yol, sizeof(a->baslik));
    char* nokta = strrchr(a->baslik, '.');
    if(nokta) *nokta = 0;
    a->dosya_kumanda = true;
    a->set_idx = -1;
    a->hamset_idx = -1;
    a->gezgin_fam = -1;
    kumanda_menu_kur(a);
    view_dispatcher_switch_to_view(a->vd, VKumanda);
    return true;
}

/* kisa basis: kumandayi ac, uzun basis: islem menusu */
static void fav_cb(void* ctx, InputType tur, uint32_t idx) {
    App* a = ctx;
    if(idx >= a->fav_say) return;
    if(tur == InputTypeLong) {
        fav_islem_ac(a, (uint8_t)idx);
    } else if(tur == InputTypeShort) {
        a->fav_sec = (uint8_t)idx;
        if(!dosya_kumanda_ac(a, furi_string_get_cstr(a->fav_yol[idx])))
            notification_message(a->notif, &sequence_error);
    }
}

/* favorites.txt icindeki .ir dosyalarini listeler */
static void fav_ac(App* a) {
    for(uint8_t i = 0; i < a->fav_say; i++)
        furi_string_free(a->fav_yol[i]);
    a->fav_say = 0;
    submenu_reset(a->fav_menu);
    submenu_set_header(a->fav_menu, Y(Y_FAV_MENU));
    File* f = storage_file_alloc(a->storage);
    FuriString* satir = furi_string_alloc();
    if(storage_file_open(f, FAV_YOL, FSAM_READ, FSOM_OPEN_EXISTING)) {
        while(a->fav_say < FAV_MAX && fav_satir_oku(f, satir)) {
            if(!furi_string_end_with_str(satir, ".ir") ||
               !storage_file_exists(a->storage, furi_string_get_cstr(satir)))
                continue;
            a->fav_yol[a->fav_say] = furi_string_alloc_set(satir);
            const char* y = furi_string_get_cstr(satir);
            const char* ad = strrchr(y, '/');
            FuriString* etiket = furi_string_alloc_set_str(ad ? ad + 1 : y);
            furi_string_left(etiket, furi_string_size(etiket) - 3);
            submenu_add_item_ex(a->fav_menu, furi_string_get_cstr(etiket), a->fav_say, fav_cb, a);
            furi_string_free(etiket);
            a->fav_say++;
        }
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_string_free(satir);
    if(!a->fav_say) submenu_set_header(a->fav_menu, Y(Y_FAV_YOK));
    view_dispatcher_switch_to_view(a->vd, VFav);
}

/* yoldaki dosya adi, uzantisiz */
static void fav_kisa_ad(App* a, uint8_t idx, char* ad, size_t n) {
    const char* y = furi_string_get_cstr(a->fav_yol[idx]);
    const char* son = strrchr(y, '/');
    strlcpy(ad, son ? son + 1 : y, n);
    char* nokta = strrchr(ad, '.');
    if(nokta && !strcmp(nokta, ".ir")) *nokta = 0;
}

typedef enum {
    FavAdTamam,
    FavAdVar,
    FavAdHata,
} FavAdSonuc;

/* .ir dosyasinin adini degistirir ve favori satirini gunceller; satir yazilamazsa dosya eski adina doner */
static FavAdSonuc fav_adlandir(App* a, uint8_t idx, char* ad) {
    size_t k = strlen(ad);
    while(k && (ad[k - 1] == ' ' || ad[k - 1] == '.'))
        ad[--k] = 0; /* FAT sondaki bosluk/noktayi atar */
    if(!k) return FavAdHata;
    const char* eski = furi_string_get_cstr(a->fav_yol[idx]);
    const char* son = strrchr(eski, '/');
    if(!son) return FavAdHata;
    FuriString* yeni = furi_string_alloc_set_str(eski);
    furi_string_left(yeni, son - eski + 1);
    furi_string_cat_printf(yeni, "%s.ir", ad);
    const char* y = furi_string_get_cstr(yeni);
    FavAdSonuc r = FavAdHata;
    if(!strcmp(eski, y)) {
        r = FavAdTamam;
    } else if(!strcasecmp(eski, y)) {
        /* yalniz buyuk/kucuk harf: FAT'ta ayni dosyadir, ara adla iki adimda */
        FuriString* ara = furi_string_alloc_printf("%s.tmp", eski);
        const char* g = furi_string_get_cstr(ara);
        if(!storage_common_exists(a->storage, g) &&
           storage_common_rename(a->storage, eski, g) == FSE_OK) {
            if(storage_common_rename(a->storage, g, y) != FSE_OK)
                storage_common_rename(a->storage, g, eski);
            else if(fav_degistir(a, eski, y))
                r = FavAdTamam;
            /* satir yazilamasa da yol FAT'ta gecerli kalir */
        }
        furi_string_free(ara);
    } else if(storage_common_exists(a->storage, y)) {
        r = FavAdVar;
    } else if(storage_common_rename(a->storage, eski, y) == FSE_OK) {
        if(fav_degistir(a, eski, y))
            r = FavAdTamam;
        else
            storage_common_rename(a->storage, y, eski);
    }
    furi_string_free(yeni);
    return r;
}

static void fav_ad_cb(void* ctx) {
    App* a = ctx;
    if(a->fav_sec >= a->fav_say) return;
    FavAdSonuc r = fav_adlandir(a, a->fav_sec, a->fav_ad);
    notification_message(a->notif, r == FavAdTamam ? &sequence_success : &sequence_error);
    if(r != FavAdTamam) {
        text_input_set_header_text(
            a->fav_ad_giris, Y(r == FavAdVar ? Y_FAV_AD_VAR : Y_FAV_AD_HATA));
        return; /* giris ekraninda kal */
    }
    uint8_t sec = a->fav_sec;
    fav_ac(a);
    if(sec < a->fav_say) submenu_set_selected_item(a->fav_menu, sec);
}

static void fav_islem_cb(void* ctx, uint32_t idx) {
    App* a = ctx;
    if(a->fav_sec >= a->fav_say) return;
    if(idx == 1) {
        fav_sor(a, a->fav_sec);
        return;
    }
    fav_kisa_ad(a, a->fav_sec, a->fav_ad, sizeof(a->fav_ad));
    text_input_set_header_text(a->fav_ad_giris, Y(Y_FAV_YENI_AD));
    text_input_set_result_callback(
        a->fav_ad_giris, fav_ad_cb, a, a->fav_ad, sizeof(a->fav_ad), false);
    view_dispatcher_switch_to_view(a->vd, VFavAd);
}

static void fav_islem_ac(App* a, uint8_t idx) {
    a->fav_sec = idx;
    fav_kisa_ad(a, idx, a->fav_ad, sizeof(a->fav_ad));
    submenu_reset(a->fav_islem);
    submenu_set_header(a->fav_islem, a->fav_ad);
    submenu_add_item(a->fav_islem, Y(Y_FAV_ADLA), 0, fav_islem_cb, a);
    submenu_add_item(a->fav_islem, Y(Y_FAV_KALDIR), 1, fav_islem_cb, a);
    view_dispatcher_switch_to_view(a->vd, VFavIslem);
}

static void fav_sor(App* a, uint8_t idx) {
    if(idx >= a->fav_say) return;
    a->fav_sec = idx;
    fav_kisa_ad(a, idx, a->fav_ad, sizeof(a->fav_ad));
    char kisa[24];
    strlcpy(kisa, a->fav_ad, sizeof(kisa));
    snprintf(a->fav_soru, sizeof(a->fav_soru), "%s\n%s", kisa, Y(Y_FAV_NOT));
    dialog_ex_set_header(a->fav_sor, Y(Y_FAV_SORU), 64, 2, AlignCenter, AlignTop);
    dialog_ex_set_text(a->fav_sor, a->fav_soru, 64, 30, AlignCenter, AlignCenter);
    dialog_ex_set_left_button_text(a->fav_sor, Y(Y_FAV_VAZGEC));
    dialog_ex_set_right_button_text(a->fav_sor, Y(Y_FAV_EVET));
    view_dispatcher_switch_to_view(a->vd, VFavSor);
}

static void fav_sor_cb(DialogExResult r, void* ctx) {
    App* a = ctx;
    if(r == DialogExResultRight && a->fav_sec < a->fav_say) {
        bool ok = fav_degistir(a, furi_string_get_cstr(a->fav_yol[a->fav_sec]), NULL);
        notification_message(a->notif, ok ? &sequence_success : &sequence_error);
        uint8_t sec = a->fav_sec;
        fav_ac(a);
        if(a->fav_say)
            submenu_set_selected_item(a->fav_menu, sec < a->fav_say ? sec : a->fav_say - 1);
    } else if(r == DialogExResultLeft) {
        view_dispatcher_switch_to_view(a->vd, VFav);
    }
}

/* ---------- telefon baglantisi ---------- */

static void bag_model(App* a, const char* son) {
    with_view_model(
        a->v_bag,
        BagModel * m,
        {
            if(son) strlcpy(m->son, son, sizeof(m->son));
            m->sayac = a->bag_sayac;
        },
        true);
}

static void bag_yanit(App* a, uint8_t tur, uint8_t id, const uint8_t* yuk, uint16_t n) {
    uint8_t buf[UIR_PROTO_CERCEVE_MAX];
    size_t k = uir_cerceve_kodla(tur, id, yuk, n, buf);
    if(k) uir_ble_gonder(a->ble, buf, (uint16_t)k);
}

static void bag_sonuc(App* a, const UirCerceve* f, uint8_t durum) {
    uint8_t y[2] = {f->tur, durum};
    bag_yanit(a, UirMsgResult, f->id, y, 2);
}

static void bag_rx_cb(void* ctx, InfraredWorkerSignal* sig) {
    App* a = ctx;
    uint8_t y[64];
    uint16_t n;
    if(infrared_worker_signal_is_decoded(sig)) {
        const InfraredMessage* m = infrared_worker_get_decoded_signal(sig);
        const char* pr = infrared_get_protocol_name(m->protocol);
        uint8_t l = (uint8_t)strlen(pr);
        y[0] = 1;
        y[1] = l;
        memcpy(y + 2, pr, l);
        uir_yaz_u32(y + 2 + l, m->address);
        uir_yaz_u32(y + 6 + l, m->command);
        n = (uint16_t)(10 + l);
    } else {
        const uint32_t* t;
        size_t say;
        infrared_worker_get_raw_signal(sig, &t, &say);
        y[0] = 0;
        uir_yaz_u16(y + 1, (uint16_t)say);
        n = 3;
    }
    bag_yanit(a, UirMsgIrEvent, 0, y, n);
}

static void bag_dinle(App* a, bool ac) {
    if(ac && !a->bag_rx) {
        a->bag_rx = infrared_worker_alloc();
        infrared_worker_rx_enable_signal_decoding(a->bag_rx, true);
        infrared_worker_rx_enable_blink_on_receiving(a->bag_rx, true);
        infrared_worker_rx_set_received_signal_callback(a->bag_rx, bag_rx_cb, a);
        infrared_worker_rx_start(a->bag_rx);
    } else if(!ac && a->bag_rx) {
        infrared_worker_rx_stop(a->bag_rx);
        infrared_worker_free(a->bag_rx);
        a->bag_rx = NULL;
    }
}

static void bag_dosya_kapat(App* a) {
    if(!a->bag_dosya) return;
    storage_file_close(a->bag_dosya);
    storage_file_free(a->bag_dosya);
    a->bag_dosya = NULL;
}

static uint8_t bag_dosya_ac(App* a, const UirCerceve* f) {
    if(f->uzunluk < 1 || f->yuk[0] + 1 > f->uzunluk) return UirDurumBozukArguman;
    char ad[33];
    uint8_t j = 0;
    for(uint8_t i = 0; i < f->yuk[0] && j < 32; i++) {
        char c = (char)f->yuk[1 + i];
        if((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
           c == '_' || c == '-')
            ad[j++] = c;
    }
    ad[j] = 0;
    if(!j) return UirDurumBozukArguman;
    bag_dosya_kapat(a);
    storage_simply_mkdir(a->storage, KAYIT_DIZIN);
    FuriString* yol = furi_string_alloc_printf("%s/%s.ir", KAYIT_DIZIN, ad);
    for(int n = 2; storage_file_exists(a->storage, furi_string_get_cstr(yol)) && n < 100; n++)
        furi_string_printf(yol, "%s/%s_%d.ir", KAYIT_DIZIN, ad, n);
    a->bag_dosya = storage_file_alloc(a->storage);
    bool ok =
        storage_file_open(a->bag_dosya, furi_string_get_cstr(yol), FSAM_WRITE, FSOM_CREATE_NEW);
    if(!ok) {
        furi_string_free(yol);
        storage_file_free(a->bag_dosya);
        a->bag_dosya = NULL;
        return UirDurumGirisCikis;
    }
    a->bag_dosya_boy = 0;
    furi_string_set(a->bag_dosya_yol, yol);
    furi_string_free(yol);
    a->bag_dosya_fav = f->uzunluk > 1 + f->yuk[0] && (f->yuk[1 + f->yuk[0]] & 1);
    return UirDurumTamam;
}

/* protokol v2: veritabani bilgisi (boyut, crc32, bicim) */
static void bag_db_okuyucu_kapat(App* a) {
    if(a->db_okuyucu) {
        storage_file_close(a->db_okuyucu);
        storage_file_free(a->db_okuyucu);
        a->db_okuyucu = NULL;
    }
    a->db_okuyucu_kat = -1;
}

static void bag_db_bilgi(App* a, const UirCerceve* f) {
    bag_model(a, "DB info");
    /* ayni dosyanin ikinci kez acilmasi sonsuza dek bekletir: once okuyucuyu kapat */
    bag_db_okuyucu_kapat(a);
    uint8_t y[1 + KatSayisi * 11];
    uint8_t n = 0;
    y[n++] = KatSayisi;
    uint8_t* buf = malloc(1024);
    for(uint8_t k = 0; k < KatSayisi; k++) {
        File* fl = storage_file_alloc(a->storage);
        uint32_t boy = 0;
        uint16_t surum = 0;
        if(storage_file_open(fl, kat_dosya[k], FSAM_READ, FSOM_OPEN_EXISTING)) {
            boy = (uint32_t)storage_file_size(fl);
            if(storage_file_read(fl, buf, 6) == 6) surum = uir_u16(buf + 4);
            if(!a->db_crc_var[k]) {
                storage_file_seek(fl, 0, true);
                uint32_t crc = 0;
                size_t r;
                while((r = storage_file_read(fl, buf, 1024)) > 0)
                    crc = uir_crc32(crc, buf, r);
                a->db_crc[k] = crc;
                a->db_crc_var[k] = true;
            }
        }
        storage_file_close(fl);
        storage_file_free(fl);
        y[n++] = k;
        uir_yaz_u32(y + n, boy);
        n += 4;
        uir_yaz_u32(y + n, a->db_crc[k]);
        n += 4;
        uir_yaz_u16(y + n, surum);
        n += 2;
    }
    free(buf);
    bag_yanit(a, UirMsgDbInfoResp, f->id, y, n);
}

/* protokol v2: veritabanindan bir parca; false = okunamadi */
static bool bag_db_oku(App* a, const UirCerceve* f) {
    uint8_t k = f->yuk[0];
    uint32_t ofs = uir_u32(f->yuk + 1);
    uint16_t istek = uir_u16(f->yuk + 5);
    if(istek > UIR_PROTO_YUK_MAX - 4) istek = UIR_PROTO_YUK_MAX - 4;
    if(a->db_okuyucu_kat != k) {
        bag_db_okuyucu_kapat(a);
        a->db_okuyucu = storage_file_alloc(a->storage);
        a->db_okuyucu_kat = k;
        if(!storage_file_open(a->db_okuyucu, kat_dosya[k], FSAM_READ, FSOM_OPEN_EXISTING)) {
            storage_file_free(a->db_okuyucu);
            a->db_okuyucu = NULL;
            a->db_okuyucu_kat = -1;
            return false;
        }
    }
    uint8_t* y = malloc(UIR_PROTO_YUK_MAX);
    uir_yaz_u32(y, ofs);
    size_t r = 0;
    if(storage_file_seek(a->db_okuyucu, ofs, true))
        r = storage_file_read(a->db_okuyucu, y + 4, istek);
    bag_yanit(a, UirMsgDbData, f->id, y, (uint16_t)(4 + r));
    free(y);
    a->bag_sayac++;
    if(ofs == 0 || (ofs / 16384) != ((ofs + r) / 16384)) bag_model(a, "DB read");
    return true;
}

/* onayli cihazlar: art arda {belirtec[16], ad[16]} kayitlari, en yeni basta */
#define CIHAZ_YOL   APP_DATA_PATH("cihazlar")
#define CIHAZ_MAX   8
#define CIHAZ_KAYIT (UIR_BELIRTEC_BOY + 16)

static uint8_t bag_cihaz_oku(App* a, uint8_t* tampon) {
    File* fl = storage_file_alloc(a->storage);
    size_t n = 0;
    if(storage_file_open(fl, CIHAZ_YOL, FSAM_READ, FSOM_OPEN_EXISTING))
        n = storage_file_read(fl, tampon, CIHAZ_KAYIT * CIHAZ_MAX);
    storage_file_close(fl);
    storage_file_free(fl);
    return n / CIHAZ_KAYIT;
}

static bool bag_cihaz_tanidik(App* a, const uint8_t* belirtec) {
    uint8_t* t = malloc(CIHAZ_KAYIT * CIHAZ_MAX);
    uint8_t n = bag_cihaz_oku(a, t);
    bool var = false;
    for(uint8_t i = 0; i < n; i++) {
        uint8_t fark = 0;
        for(uint8_t j = 0; j < UIR_BELIRTEC_BOY; j++)
            fark |= t[i * CIHAZ_KAYIT + j] ^ belirtec[j];
        if(!fark) var = true;
    }
    free(t);
    return var;
}

/* yeni belirtec uretip kaydeder; en eski kayit CIHAZ_MAX'tan sonra dusurulur */
static bool bag_cihaz_ekle(App* a, const char* ad, uint8_t* belirtec) {
    uint8_t* t = malloc(CIHAZ_KAYIT * (CIHAZ_MAX + 1));
    memset(t, 0, CIHAZ_KAYIT);
    furi_hal_random_fill_buf(belirtec, UIR_BELIRTEC_BOY);
    memcpy(t, belirtec, UIR_BELIRTEC_BOY);
    strlcpy((char*)t + UIR_BELIRTEC_BOY, ad, 16);
    uint8_t n = bag_cihaz_oku(a, t + CIHAZ_KAYIT) + 1;
    if(n > CIHAZ_MAX) n = CIHAZ_MAX;
    File* fl = storage_file_alloc(a->storage);
    bool ok = storage_file_open(fl, CIHAZ_YOL, FSAM_WRITE, FSOM_CREATE_ALWAYS) &&
              storage_file_write(fl, t, (size_t)n * CIHAZ_KAYIT) == (size_t)n * CIHAZ_KAYIT;
    storage_file_close(fl);
    storage_file_free(fl);
    free(t);
    return ok;
}

static uint8_t bag_onay_al(App* a) {
    uint8_t o = BagOnayYok;
    with_view_model(a->v_bag, BagModel * m, { o = m->onay; }, false);
    return o;
}

/* HELLO: bos yuk (v1/v2 istemci) ya da [adlen][ad][belirtec 16]. Kullaniciyi
 * beklemez; istemci "bekliyor" yanitini alinca HELLO'yu yineler. Donen: UirOnay.
 * yeni != NULL ve *yeni_var ise belirtec yanita eklenir. */
static uint8_t bag_kimlik(App* a, const UirCerceve* f, uint8_t* yeni, bool* yeni_var) {
    char ad[17] = "Smart IR 1.0";
    uint8_t belirtec[UIR_BELIRTEC_BOY] = {0};
    bool v3 = false, dolu = false;
    if(f->uzunluk > 0) {
        uint8_t l = f->yuk[0];
        if(f->uzunluk == 1 + l + UIR_BELIRTEC_BOY) {
            v3 = true;
            uint8_t k = 0;
            for(uint8_t i = 0; i < l && k < 15; i++) {
                char c = (char)f->yuk[1 + i];
                if(c >= 32 && c < 127) ad[k++] = c;
            }
            ad[k] = 0;
            if(!k) strlcpy(ad, "?", sizeof(ad));
            memcpy(belirtec, f->yuk + 1 + l, UIR_BELIRTEC_BOY);
            for(uint8_t i = 0; i < UIR_BELIRTEC_BOY; i++)
                dolu |= belirtec[i] != 0;
        }
    }
    bool tanidik = dolu && bag_cihaz_tanidik(a, belirtec);
    uint8_t o = BagOnayYok;
    bool soruldu = false;
    with_view_model(
        a->v_bag,
        BagModel * m,
        {
            if(tanidik) m->onay = BagOnayli;
            if(m->onay == BagOnayYok) {
                m->onay = BagOnaySoruluyor;
                soruldu = true;
            }
            strlcpy(m->cihaz, ad, sizeof(m->cihaz));
            o = m->onay;
        },
        true);
    if(soruldu) notification_message(a->notif, &sequence_single_vibro);
    if(o == BagOnayKabul) {
        if(v3 && bag_cihaz_ekle(a, ad, yeni)) *yeni_var = true;
        with_view_model(
            a->v_bag,
            BagModel * m,
            {
                if(m->onay == BagOnayKabul) m->onay = BagOnayli;
            },
            true);
        o = BagOnayli;
    }
    return o == BagOnayli ? UirOnayVerildi : o == BagOnayRed ? UirOnayReddedildi : UirOnayBekliyor;
}

static void bag_isle(App* a, const UirCerceve* f) {
    uint8_t durum = UirDurumTamam;
    char son[32] = "";
    if(f->tur != UirMsgHello && f->tur != UirMsgPing) {
        /* onaysiz cihaz HELLO ve PING disinda hicbir sey yapamaz */
        uint8_t o = bag_onay_al(a);
        if(o != BagOnayli && o != BagOnayKabul) {
            bag_sonuc(a, f, UirDurumOnaysiz);
            return;
        }
    }
    switch(f->tur) {
    case UirMsgHello: {
        uint8_t y[80];
        uint8_t yeni[UIR_BELIRTEC_BOY];
        bool yeni_var = false;
        uint8_t onay = bag_kimlik(a, f, yeni, &yeni_var);
        const char* surum = "0.15";
        const char* cihaz = furi_hal_version_get_name_ptr();
        if(!cihaz) cihaz = "Zero";
        uint8_t n = 0;
        y[n++] = UIR_PROTO_SURUM;
        uir_yaz_u16(y + n, UIR_PROTO_YUK_MAX);
        n += 2;
        y[n++] = (uint8_t)strlen(surum);
        memcpy(y + n, surum, strlen(surum));
        n += strlen(surum);
        uint8_t l = 0;
        while(l < 20 && cihaz[l])
            l++;
        y[n++] = l;
        memcpy(y + n, cihaz, l);
        n += l;
        y[n++] = onay;
        if(yeni_var) {
            memcpy(y + n, yeni, UIR_BELIRTEC_BOY);
            n += UIR_BELIRTEC_BOY;
        }
        bag_yanit(a, UirMsgHelloResp, f->id, y, n);
        bag_model(a, "HELLO");
        return;
    }
    case UirMsgSend: {
        uint8_t l = f->uzunluk ? f->yuk[0] : 0;
        if(f->uzunluk != 1 + l + 8 || l == 0 || l > 15) {
            durum = UirDurumBozukArguman;
            break;
        }
        char pr[16];
        memcpy(pr, f->yuk + 1, l);
        pr[l] = 0;
        InfraredProtocol p = infrared_get_protocol_by_name(pr);
        if(!infrared_is_protocol_valid(p)) {
            durum = UirDurumDesteklenmiyor;
            break;
        }
        if(a->bag_rx) {
            durum = UirDurumMesgul;
            break;
        }
        InfraredMessage m = {
            .protocol = p, .address = uir_u32(f->yuk + 1 + l), .command = uir_u32(f->yuk + 5 + l)};
        size_t tekrar = infrared_get_protocol_min_repeat_count(p);
        infrared_send(&m, tekrar < 1 ? 1 : (int)tekrar);
        notification_message(a->notif, &sequence_blink_magenta_10);
        snprintf(
            son, sizeof(son), "%s %lX/%lX", pr, (unsigned long)m.address, (unsigned long)m.command);
        break;
    }
    case UirMsgSendRaw: {
        if(f->uzunluk < 9 || (f->uzunluk - 9) % 2) {
            durum = UirDurumBozukArguman;
            break;
        }
        uint32_t frek = uir_u32(f->yuk);
        uint8_t duty = f->yuk[4];
        uint16_t top = uir_u16(f->yuk + 5), ofs = uir_u16(f->yuk + 7);
        uint16_t k = (f->uzunluk - 9) / 2;
        if(top == 0 || top > 1024 || ofs + k > top || duty == 0 || duty > 100 || frek < 10000 ||
           frek > 60000) {
            durum = UirDurumBozukArguman;
            break;
        }
        if(ofs == 0) {
            free(a->bag_ham);
            a->bag_ham = malloc(sizeof(uint32_t) * top);
            a->bag_ham_top = top;
            a->bag_ham_say = 0;
        }
        if(!a->bag_ham || top != a->bag_ham_top || ofs != a->bag_ham_say) {
            durum = UirDurumBozukArguman;
            break;
        }
        for(uint16_t i = 0; i < k; i++)
            a->bag_ham[ofs + i] = uir_u16(f->yuk + 9 + 2 * i);
        a->bag_ham_say = ofs + k;
        if(a->bag_ham_say == top) {
            if(a->bag_rx) {
                durum = UirDurumMesgul;
            } else {
                infrared_send_raw_ext(a->bag_ham, top, true, frek, duty / 100.0f);
                notification_message(a->notif, &sequence_blink_magenta_10);
                snprintf(son, sizeof(son), "RAW %u", top);
            }
            free(a->bag_ham);
            a->bag_ham = NULL;
        }
        break;
    }
    case UirMsgListen:
        if(f->uzunluk != 1) {
            durum = UirDurumBozukArguman;
            break;
        }
        bag_dinle(a, f->yuk[0] != 0);
        strlcpy(son, f->yuk[0] ? "LISTEN on" : "LISTEN off", sizeof(son));
        break;
    case UirMsgFileBegin:
        durum = bag_dosya_ac(a, f);
        strlcpy(son, "FILE", sizeof(son));
        break;
    case UirMsgFileData:
        if(!a->bag_dosya) {
            durum = UirDurumBozukArguman;
        } else if(a->bag_dosya_boy + f->uzunluk > 65536) {
            bag_dosya_kapat(a);
            durum = UirDurumBozukArguman;
        } else if(storage_file_write(a->bag_dosya, f->yuk, f->uzunluk) != f->uzunluk) {
            bag_dosya_kapat(a);
            durum = UirDurumGirisCikis;
        } else {
            a->bag_dosya_boy += f->uzunluk;
        }
        break;
    case UirMsgFileEnd: {
        if(!a->bag_dosya) {
            durum = UirDurumBozukArguman;
            break;
        }
        bag_dosya_kapat(a);
        const char* y = furi_string_get_cstr(a->bag_dosya_yol);
        if(a->bag_dosya_fav && !fav_ekle(a, y)) durum = UirDurumGirisCikis;
        /* yanit: sonuc + gercek dosya adi (cakismada _2 eklenmis olabilir) */
        const char* ad = strrchr(y, '/');
        ad = ad ? ad + 1 : y;
        uint8_t l = 0;
        while(l < 40 && ad[l])
            l++;
        uint8_t yk[44] = {f->tur, durum, l};
        memcpy(yk + 3, ad, l);
        bag_yanit(a, UirMsgResult, f->id, yk, (uint16_t)(3 + l));
        a->bag_sayac++;
        bag_model(a, a->bag_dosya_fav ? "FILE + fav" : "FILE saved");
        return;
    }
    case UirMsgPing:
        break;
    case UirMsgDbInfo:
        bag_db_bilgi(a, f);
        return;
    case UirMsgDbRead:
        if(f->uzunluk != 7 || f->yuk[0] >= KatSayisi) {
            durum = UirDurumBozukArguman;
            break;
        }
        if(bag_db_oku(a, f)) return;
        durum = UirDurumGirisCikis;
        break;
    default:
        durum = UirDurumDesteklenmiyor;
    }
    a->bag_sayac++;
    bag_sonuc(a, f, durum);
    bag_model(a, son[0] ? son : NULL);
}

static int32_t bag_dongu(void* ctx) {
    App* a = ctx;
    uint8_t buf[64];
    UirCerceve* f = malloc(sizeof(UirCerceve));
    while(a->bag_calis) {
        size_t n = furi_stream_buffer_receive(a->bag_akis, buf, sizeof(buf), 100);
        for(size_t i = 0; i < n; i++)
            if(uir_cozucu_bayt(&a->bag_coz, buf[i], f)) bag_isle(a, f);
    }
    free(f);
    return 0;
}

static void bag_al_cb(const uint8_t* veri, uint16_t n, void* ctx) {
    App* a = ctx;
    furi_stream_buffer_send(a->bag_akis, veri, n, 0);
}

static void bag_durum_cb(UirBleDurum d, void* ctx) {
    App* a = ctx;
    if(d != UirBleBagli) {
        uir_cozucu_sifirla(&a->bag_coz);
    }
    with_view_model(
        a->v_bag,
        BagModel * m,
        {
            m->durum = d;
            if(d != UirBleBagli) m->onay = BagOnayYok; /* onay baglantiya ozeldir */
        },
        true);
}

static void bag_ac(App* a) {
    with_view_model(
        a->v_bag,
        BagModel * m,
        {
            m->durum = UirBleKapali;
            m->ad[0] = 0;
            m->son[0] = 0;
            m->sayac = 0;
            m->onay = BagOnayYok;
        },
        true);
    view_dispatcher_switch_to_view(a->vd, VBag);
    /* Flipper depolamasi acik bir dosyayi ikinci kez acmak isteyeni, ilki
     * kapanana dek bekletir. Telefon veritabanini okuyabilsin diye uygulamanin
     * kendi tutamacini baglanti boyunca kapatiriz. */
    furi_mutex_acquire(a->db_mtx, FuriWaitForever);
    if(a->db_dosya) {
        storage_file_close(a->db_dosya);
        storage_file_free(a->db_dosya);
        a->db_dosya = NULL;
        a->db_bekletildi = true;
    }
    furi_mutex_release(a->db_mtx);
    a->bag_sayac = 0;
    uir_cozucu_sifirla(&a->bag_coz);
    a->bag_akis = furi_stream_buffer_alloc(1024, 1);
    a->ble = uir_ble_baslat(bag_al_cb, bag_durum_cb, a);
    if(!a->ble) {
        furi_stream_buffer_free(a->bag_akis);
        a->bag_akis = NULL;
        with_view_model(a->v_bag, BagModel * m, { m->durum = 255; }, true);
        return;
    }
    with_view_model(
        a->v_bag, BagModel * m, { strlcpy(m->ad, uir_ble_ad(a->ble), sizeof(m->ad)); }, true);
    a->bag_calis = true;
    a->bag_is = furi_thread_alloc_ex("UniIrBag", 4 * 1024, bag_dongu, a);
    furi_thread_start(a->bag_is);
}

static void bag_durdur(App* a) {
    if(a->bag_is) {
        a->bag_calis = false;
        furi_thread_join(a->bag_is);
        furi_thread_free(a->bag_is);
        a->bag_is = NULL;
    }
    bag_dinle(a, false);
    bag_dosya_kapat(a);
    bag_db_okuyucu_kapat(a);
    furi_mutex_acquire(a->db_mtx, FuriWaitForever);
    if(a->db_bekletildi) {
        a->db_dosya = storage_file_alloc(a->storage);
        if(!storage_file_open(a->db_dosya, kat_dosya[a->kat], FSAM_READ, FSOM_OPEN_EXISTING)) {
            storage_file_free(a->db_dosya);
            a->db_dosya = NULL;
        }
        a->db_bekletildi = false;
    }
    furi_mutex_release(a->db_mtx);
    free(a->bag_ham);
    a->bag_ham = NULL;
    if(a->ble) {
        uir_ble_durdur(a->ble);
        a->ble = NULL;
    }
    if(a->bag_akis) {
        furi_stream_buffer_free(a->bag_akis);
        a->bag_akis = NULL;
    }
}

static void bag_ciz(Canvas* c, void* model) {
    BagModel* m = model;
    char s[40];
    canvas_clear(c);
    canvas_draw_icon(c, 0, 0, &I_bag_14x14);
    canvas_set_font(c, FontPrimary);
    if(m->onay == BagOnaySoruluyor) {
        canvas_draw_str(c, 18, 11, Y(Y_BAG_ONAY_BASLIK));
        canvas_draw_str_aligned(c, 64, 21, AlignCenter, AlignTop, m->cihaz);
        canvas_set_font(c, FontSecondary);
        canvas_draw_str_aligned(c, 64, 36, AlignCenter, AlignTop, Y(Y_BAG_ONAY_SORU));
        elements_button_left(c, Y(Y_BAG_ONAY_HAYIR));
        elements_button_right(c, Y(Y_BAG_ONAY_EVET));
        return;
    }
    canvas_draw_str(c, 18, 11, Y(Y_BAG_MENU));
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 0, 25, m->ad[0] ? m->ad : "-");
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(
        c,
        0,
        38,
        m->durum == 255            ? Y(Y_BAG_HATA) :
        m->durum == UirBleBagli    ? Y(Y_BAG_BAGLI) :
        m->durum == UirBleBekliyor ? Y(Y_BAG_BEKLIYOR) :
                                     Y(Y_BAG_KAPALI));
    canvas_set_font(c, FontSecondary);
    snprintf(s, sizeof(s), Y(Y_BAG_SAYAC), (unsigned long)m->sayac);
    canvas_draw_str(c, 0, 49, s);
    canvas_draw_str_aligned(c, 127, 41, AlignRight, AlignTop, m->son);
    elements_button_left(c, Y(Y_BAG_KAPAT));
}

static bool bag_giris(InputEvent* e, void* ctx) {
    App* a = ctx;
    if(e->type == InputTypeShort) {
        bool soru = false;
        with_view_model(
            a->v_bag,
            BagModel * m,
            {
                soru = m->onay == BagOnaySoruluyor;
                if(soru && e->key == InputKeyRight) m->onay = BagOnayKabul;
                if(soru && (e->key == InputKeyLeft || e->key == InputKeyBack))
                    m->onay = BagOnayRed;
            },
            true);
        if(soru) return true;
    }
    /* Asagi uzun basis: izin verilen cihazlari unut */
    if(e->key == InputKeyDown && e->type == InputTypeLong) {
        storage_simply_remove(a->storage, CIHAZ_YOL);
        bag_model(a, "devices cleared");
        notification_message(a->notif, &sequence_single_vibro);
        return true;
    }
    if((e->key == InputKeyBack || e->key == InputKeyLeft) && e->type == InputTypeShort) {
        bag_durdur(a);
        view_dispatcher_switch_to_view(a->vd, VMenu);
    }
    return true;
}

static uint8_t ayar_oku(App* a, const char* yol, uint8_t ust, uint8_t vars) {
    File* f = storage_file_alloc(a->storage);
    uint8_t d = vars;
    if(!storage_file_open(f, yol, FSAM_READ, FSOM_OPEN_EXISTING) ||
       storage_file_read(f, &d, 1) != 1 || d >= ust)
        d = vars;
    storage_file_close(f);
    storage_file_free(f);
    return d;
}

static void ayar_yaz(App* a, const char* yol, uint8_t d) {
    File* f = storage_file_alloc(a->storage);
    if(storage_file_open(f, yol, FSAM_WRITE, FSOM_CREATE_ALWAYS)) storage_file_write(f, &d, 1);
    storage_file_close(f);
    storage_file_free(f);
}

static void ayar_yukle(App* a) {
    uir_dil = ayar_oku(a, DIL_YOL, DilSayisi, DilEn);
    a->kat = ayar_oku(a, KAT_YOL, KatSayisi, KatTv);
}

static void ayar_kaydet(App* a) {
    storage_simply_mkdir(a->storage, APP_DATA_PATH(""));
    ayar_yaz(a, DIL_YOL, uir_dil);
    ayar_yaz(a, KAT_YOL, a->kat);
}

static void ana_menu_kur(App* a) {
    menu_reset(a->menu);
    menu_add_item(a->menu, Y(Y_TARA), &I_tara_14x14, MenuTara, menu_cb, a);
    menu_add_item(a->menu, Y(Y_TANI_MENU), &I_tani_14x14, MenuTani, menu_cb, a);
    menu_add_item(a->menu, Y(Y_MARKA), &I_liste_14x14, MenuSetler, menu_cb, a);
    snprintf(a->kat_etiket, sizeof(a->kat_etiket), Y(Y_KAT_FMT), Y(kat_ad[a->kat]));
    menu_add_item(a->menu, a->kat_etiket, kat_ikon(a->kat), MenuKat, menu_cb, a);
    menu_add_item(a->menu, Y(Y_BAG_MENU), &I_bag_14x14, MenuBag, menu_cb, a);
    menu_add_item(a->menu, Y(Y_FAV_MENU), &I_fav_14x14, MenuFav, menu_cb, a);
    menu_add_item(a->menu, Y(Y_DIL), &I_dil_14x14, MenuDil, menu_cb, a);
}

static uint32_t onceki_menu(void* ctx) {
    UNUSED(ctx);
    return VMenu;
}

static uint32_t onceki_kumandadan(void* ctx) {
    UNUSED(ctx);
    return kumanda_geri;
}

static uint32_t onceki_tara(void* ctx) {
    UNUSED(ctx);
    return VTara;
}

static uint32_t onceki_fav(void* ctx) {
    UNUSED(ctx);
    return VFav;
}

static uint32_t onceki_kumanda(void* ctx) {
    UNUSED(ctx);
    return VKumanda;
}

static uint32_t onceki_yok(void* ctx) {
    UNUSED(ctx);
    return VIEW_NONE;
}

static bool gezinti_cb(void* ctx) {
    App* a = ctx;
    view_dispatcher_stop(a->vd);
    return true;
}

static View* ozel_view(App* a, ViewDrawCallback ciz, ViewInputCallback giris, size_t model) {
    View* v = view_alloc();
    view_set_context(v, a);
    view_allocate_model(v, ViewModelTypeLocking, model);
    view_set_draw_callback(v, ciz);
    view_set_input_callback(v, giris);
    return v;
}

int32_t uni_ir_app(void* p) {
    UNUSED(p);
    App* a = malloc(sizeof(App));
    memset(a, 0, sizeof(App));
    a->gecikme = GECIKME_VARS;
    a->test = 2; /* Ses+ */
    a->set_idx = -1;
    a->hamset_idx = -1;
    a->gezgin_fam = -1;
    a->marka_idx = -1;
    a->db_okuyucu_kat = -1;
    a->kayit_yol = furi_string_alloc();
    a->bag_dosya_yol = furi_string_alloc();
    a->db_mtx = furi_mutex_alloc(FuriMutexTypeNormal);
    a->storage = furi_record_open(RECORD_STORAGE);
    a->notif = furi_record_open(RECORD_NOTIFICATION);
    a->gui = furi_record_open(RECORD_GUI);

    ayar_yukle(a);
    if(!db_ac(a) && (a->kat = KatTv, !db_ac(a))) {
        notification_message(a->notif, &sequence_error);
        FURI_LOG_E("UniIR", "veritabani acilamadi: %s", kat_dosya[a->kat]);
        furi_mutex_free(a->db_mtx);
        furi_record_close(RECORD_GUI);
        furi_record_close(RECORD_NOTIFICATION);
        furi_record_close(RECORD_STORAGE);
        free(a);
        return 1;
    }
    a->mtx = furi_mutex_alloc(FuriMutexTypeNormal);
    a->tx_q = furi_message_queue_alloc(8, sizeof(TxIs));

    a->vd = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(a->vd, a);
    view_dispatcher_set_navigation_event_callback(a->vd, gezinti_cb);
    view_dispatcher_attach_to_gui(a->vd, a->gui, ViewDispatcherTypeFullscreen);

    a->menu = menu_alloc();
    ana_menu_kur(a);
    view_set_previous_callback(menu_get_view(a->menu), onceki_yok);
    view_dispatcher_add_view(a->vd, VMenu, menu_get_view(a->menu));

    a->v_marka = ozel_view(a, marka_ciz, marka_giris, sizeof(MarkaModel));
    view_dispatcher_add_view(a->vd, VMarka, a->v_marka);
    a->v_bag = ozel_view(a, bag_ciz, bag_giris, sizeof(BagModel));
    view_dispatcher_add_view(a->vd, VBag, a->v_bag);
    a->fav_menu = submenu_alloc();
    view_set_previous_callback(submenu_get_view(a->fav_menu), onceki_menu);
    view_dispatcher_add_view(a->vd, VFav, submenu_get_view(a->fav_menu));
    a->fav_sor = dialog_ex_alloc();
    dialog_ex_set_context(a->fav_sor, a);
    dialog_ex_set_result_callback(a->fav_sor, fav_sor_cb);
    view_set_previous_callback(dialog_ex_get_view(a->fav_sor), onceki_fav);
    view_dispatcher_add_view(a->vd, VFavSor, dialog_ex_get_view(a->fav_sor));
    a->fav_islem = submenu_alloc();
    view_set_previous_callback(submenu_get_view(a->fav_islem), onceki_fav);
    view_dispatcher_add_view(a->vd, VFavIslem, submenu_get_view(a->fav_islem));
    a->fav_ad_giris = text_input_alloc();
    view_set_previous_callback(text_input_get_view(a->fav_ad_giris), onceki_fav);
    view_dispatcher_add_view(a->vd, VFavAd, text_input_get_view(a->fav_ad_giris));

    a->kumanda = submenu_alloc();
    view_set_previous_callback(submenu_get_view(a->kumanda), onceki_kumandadan);
    view_dispatcher_add_view(a->vd, VKumanda, submenu_get_view(a->kumanda));
    a->secenek = submenu_alloc();
    view_set_previous_callback(submenu_get_view(a->secenek), onceki_tara);
    view_dispatcher_add_view(a->vd, VSecenek, submenu_get_view(a->secenek));

    a->ad_giris = text_input_alloc();
    view_set_previous_callback(text_input_get_view(a->ad_giris), onceki_kumanda);
    view_dispatcher_add_view(a->vd, VAd, text_input_get_view(a->ad_giris));

    a->v_tara = ozel_view(a, tara_ciz, tara_giris, sizeof(TaraModel));
    view_dispatcher_add_view(a->vd, VTara, a->v_tara);
    a->v_tani = ozel_view(a, tani_ciz, tani_giris, sizeof(TaniModel));
    view_dispatcher_add_view(a->vd, VTani, a->v_tani);
    a->v_gezgin = ozel_view(a, gezgin_ciz, gezgin_giris, sizeof(GezginModel));
    view_dispatcher_add_view(a->vd, VGezgin, a->v_gezgin);

    a->tx = furi_thread_alloc_ex("UniIrTx", 2048, tx_dongu, a);
    furi_thread_start(a->tx);

    view_dispatcher_switch_to_view(a->vd, VMenu);
    view_dispatcher_run(a->vd);

    /* kapanis */
    bag_durdur(a);
    tani_durdur(a);
    furi_mutex_acquire(a->mtx, FuriWaitForever);
    a->tara_calis = false;
    furi_mutex_release(a->mtx);
    TxIs dur = {.tur = TxDur};
    furi_message_queue_put(a->tx_q, &dur, FuriWaitForever);
    furi_thread_join(a->tx);
    furi_thread_free(a->tx);
    TxIs kalan;
    while(furi_message_queue_get(a->tx_q, &kalan, 0) == FuriStatusOk)
        free(kalan.sure);

    view_dispatcher_remove_view(a->vd, VMenu);
    view_dispatcher_remove_view(a->vd, VMarka);
    view_dispatcher_remove_view(a->vd, VBag);
    view_dispatcher_remove_view(a->vd, VFav);
    view_dispatcher_remove_view(a->vd, VFavSor);
    view_dispatcher_remove_view(a->vd, VFavIslem);
    view_dispatcher_remove_view(a->vd, VFavAd);
    view_dispatcher_remove_view(a->vd, VKumanda);
    view_dispatcher_remove_view(a->vd, VSecenek);
    view_dispatcher_remove_view(a->vd, VAd);
    view_dispatcher_remove_view(a->vd, VTara);
    view_dispatcher_remove_view(a->vd, VTani);
    view_dispatcher_remove_view(a->vd, VGezgin);
    menu_free(a->menu);
    view_free(a->v_marka);
    view_free(a->v_bag);
    submenu_free(a->fav_menu);
    dialog_ex_free(a->fav_sor);
    submenu_free(a->fav_islem);
    text_input_free(a->fav_ad_giris);
    for(uint8_t i = 0; i < a->fav_say; i++)
        furi_string_free(a->fav_yol[i]);
    tuslari_temizle(a);
    furi_string_free(a->kayit_yol);
    furi_string_free(a->bag_dosya_yol);
    submenu_free(a->kumanda);
    submenu_free(a->secenek);
    text_input_free(a->ad_giris);
    view_free(a->v_tara);
    view_free(a->v_tani);
    view_free(a->v_gezgin);
    view_dispatcher_free(a->vd);

    db_kapat(a);
    furi_message_queue_free(a->tx_q);
    furi_mutex_free(a->mtx);
    furi_mutex_free(a->db_mtx);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_STORAGE);
    free(a);
    return 0;
}
