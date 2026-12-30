#include "meter_decode.h"

MeterDecodeResult meter_decode(
    WmbusApp* app,
    WmbusMeter* row,
    MeterKind kind,
    const WmbusDriverApi* drivers,
    uint16_t* inner_manuf,
    MeterDecode* out) {
    const MeterFrame* f = &row->frames[kind];
    WmbusTelegram* tg = &out->tg;
    out->text[0] = 0;
    if(!f->len || !wmbus_link_parse(f->data, f->len, &out->link)) return MeterDecodeNoFrame;
    wmbus_app_open_telegram(app, &out->link, tg);
    if(kind == MeterKindEncrypted) {
        row->have_key = tg->key_found;
        row->decrypted_ok = row->opened = tg->dec_ok;
    }
    if(drivers) {
        if(wmbus_telegram_other_pack(tg, drivers, inner_manuf)) return MeterDecodeOtherPack;
        if(*inner_manuf) wmbus_telegram_try_inner(tg, drivers);
    }
    wmbus_telegram_text(&out->link, tg, drivers, out->text, sizeof(out->text));
    return MeterDecodeOk;
}
