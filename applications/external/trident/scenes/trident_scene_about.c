#include "../trident_i.h"

void trident_scene_about_on_enter(void* context) {
    TridentApp* app = context;
    Widget* widget = app->widget;

    widget_reset(widget);
    widget_add_icon_element(widget, 2, 2, &I_trident_10px);
    widget_add_string_element(
        widget, 16, 2, AlignLeft, AlignTop, FontPrimary, "Trident v" TRIDENT_VERSION);
    widget_add_string_element(
        widget, 16, 14, AlignLeft, AlignTop, FontSecondary, "3-in-1 board control");

    widget_add_text_scroll_element(
        widget,
        0,
        26,
        128,
        38,
        "One control surface for a\n"
        "3-in-1 expansion board:\n"
        "ESP32 + NRF24 + CC1101.\n"
        " \n"
        "== ESP32 (Wi-Fi / BT / GPS) ==\n"
        "Front-end for an ESP32\n"
        "Marauder board over GPIO UART\n"
        "at 115200. Features:\n"
        "  Scan All / AP / Station\n"
        "  Sniff: deauth, PMKID, SAE,\n"
        "    beacon, probe, raw, ESP\n"
        "  Attacks: deauth, beacon,\n"
        "    probe, rickroll, evil portal\n"
        "  BLE Spam (8 targets)\n"
        "  Drone Remote ID detection\n"
        "  Tools: recon, fox hunt, ping\n"
        "    scan, MAC track, CSI motion\n"
        "    detect, join network\n"
        "  BT: sniff, skimmer detect,\n"
        "    AirTag sniff + spoof\n"
        "  GPS data + wardrive\n"
        "  Device: info, LED, save/load,\n"
        "    settings, update, reboot\n"
        "  Live console with log save\n"
        "Pins in Settings > UART:\n"
        "  13/14 - standard wiring\n"
        "  15/16 - alternate wiring\n"
        " \n"
        "== NRF24 (2.4 GHz) ==\n"
        "Spectrum analyzer across all\n"
        "126 channels (2400-2525 MHz),\n"
        "a Channel Finder gauge and an\n"
        "experimental promiscuous\n"
        "Sniffer. Read-only.\n"
        "Wiring: 2=MOSI 3=MISO 4=CSN\n"
        "  5=SCK 6=CE  3V3=VCC GND=GND\n"
        " \n"
        "== CC1101 (Sub-GHz) ==\n"
        "RSSI sweep over 300-348,\n"
        "387-464 and 779-928 MHz, plus\n"
        "a Frequency Finder with common\n"
        "presets (315/433/868/915...).\n"
        "Pick Internal or External\n"
        "CC1101 in Settings (External\n"
        "needs cc1101_ext firmware).\n"
        " \n"
        "== Console shortcuts ==\n"
        "<  Quick stop\n"
        ">  Rerun last command\n"
        "OK  Send a raw command\n"
        "Hold OK  Save log to SD\n"
        "Up/Down  Scroll output\n"
        "Logs: /ext/apps_data/trident/\n"
        " \n"
        "== Finders ==\n"
        "<> tune  ^v step/channel\n"
        "OK resets the peak hold.\n"
        "Sound gives Geiger feedback.\n"
        "Settings are saved across runs.\n"
        " \n"
        "Speaks the upstream ESP32\n"
        "Marauder CLI by justcallmekoko.\n"
        " \n"
        "For authorised testing and RF\n"
        "exploration only - use it on\n"
        "hardware and networks you own\n"
        "or are permitted to assess.\n"
        " \n"
        "by at0m-b0mb\n"
        "github.com/at0m-b0mb/Trident-FlipperZero");

    view_dispatcher_switch_to_view(app->view_dispatcher, TridentViewWidget);
}

bool trident_scene_about_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void trident_scene_about_on_exit(void* context) {
    TridentApp* app = context;
    widget_reset(app->widget);
}
