#pragma once
#ifndef MESHTALK_HOST_NODE_STUB
#include <datetime/datetime.h>

static void node_time(Canvas* c, int y, const char* title, uint32_t stamp) {
    char buf[40];
    if(stamp < 946684800 || stamp >= 4102444800UL) {
        snprintf(buf, sizeof(buf), "%s  --", title);
    } else {
        DateTime d;
        datetime_timestamp_to_datetime(stamp, &d);
        snprintf(
            buf,
            sizeof(buf),
            "%s %02u-%02u-%02u %02u:%02u",
            title,
            d.year % 100,
            d.month,
            d.day,
            d.hour,
            d.minute);
    }
    line(c, y, buf, false);
}

static void sensor_line(Canvas* c, int y, const Telemetry* t, unsigned i) {
    const char *name = "Value", *unit = "";
    unsigned decimals = 0;
    int32_t raw = t->rows[i].value;
    unsigned type = t->rows[i].type;
    switch(type) {
    case 0:
        name = "Input";
        break;
    case 1:
        name = "Output";
        break;
    case 2:
    case 3:
        name = type == 2 ? "Analog in" : "Analog out";
        decimals = 2;
        break;
    case 101:
        name = "Light";
        unit = " lx";
        break;
    case 102:
        name = "Presence";
        break;
    case 103:
        name = "Temp";
        decimals = 1;
        unit = " C";
        break;
    case 104:
        name = "Humidity";
        decimals = 1;
        raw *= 5;
        unit = "%";
        break;
    case 115:
        name = "Press";
        decimals = 1;
        unit = " hPa";
        break;
    case 116:
        name = "Voltage";
        decimals = 2;
        unit = " V";
        break;
    case 117:
        name = "Current";
        unit = " mA";
        break;
    case 118:
        name = "Freq";
        unit = " Hz";
        break;
    case 120:
        name = "Level";
        unit = "%";
        break;
    case 121:
    case 138:
        name = "Alt";
        decimals = type == 138 ? 2 : 0;
        unit = " m";
        break;
    case 125:
        name = "Conc";
        unit = " ppm";
        break;
    case 128:
        name = "Power";
        unit = " W";
        break;
    case 130:
        name = "Dist";
        unit = " mm";
        break;
    case 131:
        name = "Energy";
        unit = " Wh";
        break;
    case 132:
        name = "Dir";
        unit = " deg";
        break;
    case 133:
        node_time(c, y, "UTC", (uint32_t)raw);
        return;
    case 136:
    case 137:
        name = type == 136 ? "Lat" : "Lon";
        decimals = 4;
        break;
    case 142:
        name = "Switch";
        break;
    }
    bool neg = raw < 0 && (type == 2 || type == 3 || type == 103 || type == 121 ||
                           (type >= 136 && type <= 138));
    uint32_t value = neg ? 0u - (uint32_t)raw : (uint32_t)raw;
    unsigned scale = decimals == 4 ? 10000 : decimals == 2 ? 100 : decimals ? 10 : 1;
    char buf[48], frac[8] = "";
    if(decimals) {
        snprintf(frac, sizeof(frac), ".%0*u", (int)decimals, (unsigned)(value % scale));
    }
    snprintf(
        buf,
        sizeof(buf),
        "%u %s  %s%lu%s%s",
        t->rows[i].channel,
        name,
        neg ? "-" : "",
        (unsigned long)(value / scale),
        frac,
        unit);
    line(c, y, buf, false);
}

static void node_draw(Canvas* c, Model* m, Contact* p, const char* id) {
    Radio* r = &m->r;
    unsigned index = p - r->nodes, count = 0;
    bool mc = m->active == ModeMC, ambiguous = mc && m->mc.ambiguous[index];
    char buf[48];
    uint32_t dm = 0;
    for(unsigned i = 0; i < r->total; i++) {
        Message* msg = recent(r, i);
        if(!matches_chat(m, msg, p->id, p->channel)) {
            continue;
        }
        count++;
        if(!dm && msg->status == Incoming) {
            dm = msg->received_at;
        }
    }
    if(m->detail == 2 && mc) {
        Telemetry* t = &m->mc.telemetry;
        bool busy = m->query_busy || memcmp(t->key, m->mc.keys[index], 32);
        bool ready = !busy && !ambiguous && t->state == TelemReady;
        snprintf(buf, sizeof(buf), "%s", p->name);
        if(ready && t->count > 3) {
            snprintf(buf, sizeof(buf), "%u-%u/%u", m->sensor_row + 1, m->sensor_row + 3, t->count);
        }
        buf[9] = 0;
        header(c, "Telemetry", buf);
        if(ready) {
            for(unsigned i = 0; i < 3 && m->sensor_row + i < t->count; i++) {
                sensor_line(c, 23 + i * 13, t, m->sensor_row + i);
            }
            if(t->count <= 2) {
                node_time(c, 49, "Rx", t->received);
            }
            line(
                c,
                62,
                t->partial   ? "Partial   OK Refresh" :
                t->count > 3 ? "Up/Dn    OK Refresh" :
                               "OK Refresh",
                false);
        } else {
            bool wait = !busy && !ambiguous &&
                        (t->state == TelemSending || t->state == TelemWaiting);
            line(c, 23, p->name, false);
            line(
                c,
                36,
                ambiguous                 ? "Ambiguous key" :
                busy                      ? "Radio busy / offline" :
                wait                      ? "Waiting for reply..." :
                t->state == TelemTimeout  ? "No reply / timed out" :
                t->state == TelemRejected ? "Request rejected" :
                t->state == TelemInvalid  ? "Invalid response" :
                                            "No supported data",
                false);
            if(!busy && t->state == TelemTimeout) {
                line(c, 49, "Check access / range", false);
            }
            line(c, 62, wait || ambiguous ? "Back to details" : "OK Retry", false);
        }
    } else if(m->detail == 1) {
        header(c, "Activity", "< 2/2 >");
        node_time(c, 23, mc ? "Adv UTC" : "Heard UTC", p->heard);
        if(mc) {
            node_time(c, 36, "Adv RX", p->advert_rx);
        } else {
            if(p->path) {
                snprintf(buf, sizeof(buf), "Hops away  %u", p->path - 1);
            } else {
                snprintf(buf, sizeof(buf), "Hops away  --");
            }
            line(c, 36, buf, false);
        }
        node_time(c, 49, "DM RX", dm);
        line(c, 62, mc ? "OK Telemetry" : "RX = Flipper clock", false);
    } else {
        header(c, "Node details", p->favorite ? "Fav < 1/2 >" : "< 1/2 >");
        line(c, 23, *p->name ? p->name : "Unknown", false);
        line(c, 36, id, false);
        const char* kind = p->kind == 1 ? "Chat" :
                           p->kind == 2 ? "Repeater" :
                           p->kind == 3 ? "Room" :
                           p->kind == 4 ? "Sensor" :
                                          "MeshCore";
        if(!mc) {
            snprintf(buf, sizeof(buf), "Channel %u    DMs %u", p->channel, count);
        } else if(ambiguous) {
            snprintf(buf, sizeof(buf), "Ambiguous key");
        } else if(p->path == 255) {
            snprintf(buf, sizeof(buf), "%s   Flood   DM %u", kind, count);
        } else {
            snprintf(buf, sizeof(buf), "%s   %u hop   DM %u", kind, p->path & 63, count);
        }
        line(c, 49, buf, false);
        line(c, 62, mc ? "> Times   OK Telemetry" : "> Activity", false);
    }
}
#endif
