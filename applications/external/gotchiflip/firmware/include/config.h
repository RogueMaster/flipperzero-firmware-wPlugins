#pragma once

#include <Arduino.h>

// ---------------------------------------------------------------------------
// Build / identity
// ---------------------------------------------------------------------------

#ifndef PWNA_FW_VERSION
#define PWNA_FW_VERSION "0.2.0-dev"
#endif

#if defined(PWNA_BOARD_WROOM32)
#define PWNA_BOARD_NAME "wroom32"
#elif defined(PWNA_BOARD_S3)
#define PWNA_BOARD_NAME "s3"
#elif defined(PWNA_BOARD_S2)
#define PWNA_BOARD_NAME "s2"
#else
#define PWNA_BOARD_NAME "unknown"
#endif

#define PWNA_HAS_5GHZ 0
#define PWNA_HAS_SD   0

// ---------------------------------------------------------------------------
// UART to Flipper Zero (3.3 V level, 8N1, 921600)
//
// Flipper USART: GPIO13 = TX, GPIO14 = RX.
// Connect: Flipper TX -> ESP32 RX, ESP32 TX -> Flipper RX, GND <-> GND.
// TX/RX are remappable on classic ESP32; keep wires short for 921600.
// ---------------------------------------------------------------------------

#define PWNA_UART_BAUD 115200
#define PWNA_LINE_MAX  768
#define PWNA_FRAME_MAX 512

// Marauder-compatible wiring on WROOM-32: UART0 TX=GPIO1, RX=GPIO3.
// These are the pins labelled TX/RX on a typical ESP32 DevKit board.
// Do not keep USB connected while the Flipper is using this UART.
#define PWNA_UART_USE_UART0 1

#if defined(PWNA_BOARD_WROOM32)
#define PWNA_UART_TX 1
#define PWNA_UART_RX 3
#elif defined(PWNA_BOARD_S3)
#define PWNA_UART_TX 17
#define PWNA_UART_RX 18
#elif defined(PWNA_BOARD_S2)
#define PWNA_UART_TX 17
#define PWNA_UART_RX 18
#else
#define PWNA_UART_TX 17
#define PWNA_UART_RX 18
#endif

// ---------------------------------------------------------------------------
// Radio / scanning
// ---------------------------------------------------------------------------

#define PWNA_CHANNEL_MIN        1
#define PWNA_CHANNEL_MAX        13
#define PWNA_CHANNEL_HOP_MS     400
#define PWNA_STATUS_INTERVAL_MS 1000

// Start scanning only after the FAP sends SCAN START: PCAP exists only while
// the FAP is open (PR-2), so autonomous boot-time capture is pointless.
#define PWNA_AUTOSTART 0

#define PWNA_AP_TABLE_SIZE     32
#define PWNA_CLIENT_TABLE_SIZE 64
#define PWNA_AP_NAME_MAX       33
#define PWNA_AP_REPORT_MS      1000
#define PWNA_CLIENT_FRESH_MS   60000
#define PWNA_BEACON_RESEND_MS  5000
#define PWNA_AP_TTL_MS         120000

// ---------------------------------------------------------------------------
// Policy / safety
// ---------------------------------------------------------------------------

// Passive by default. Deauth requires STRICT OFF + explicit ARM (LE-1/LE-2).
#define PWNA_STRICT_DEFAULT 1

#define PWNA_BLACKLIST_MAX 32

#define PWNA_DEAUTH_BURST           3
#define PWNA_DEAUTH_MIN_INTERVAL_MS 2000
#define PWNA_DEAUTH_REASON          7
#define PWNA_DEAUTH_MAX_PER_MIN     90
#define PWNA_ATTACK_TTL_MS          300000UL

// Auto Active: spend at most this long on one AP, then skip it for a while.
#define PWNA_AUTO_AP_TIMEOUT_MS 30000UL
#define PWNA_AUTO_SKIP_MS       60000UL

#define PWNA_ARM_MIN 10
#define PWNA_ARM_MAX 300

// ---------------------------------------------------------------------------
// Handshake dedup
// ---------------------------------------------------------------------------

#define PWNA_HS_COOLDOWN_MS 10000
#define PWNA_HS_QUEUE_DEPTH 8

// ---------------------------------------------------------------------------
// FCS handling
//
// Verified on hardware: the ESP32 promiscuous driver includes a 4-byte FCS in
// sig_len and the payload. Strip it so 802.11 frames (and EAPOL for hashcat)
// are exactly the on-air frame length. Set to 0 only if FCS is absent.
#define PWNA_STRIP_FCS 1

// ---------------------------------------------------------------------------
// PCAP streaming
//
// Flipper builds the PCAP (PR-4). ESP32 only filters and forwards raw frames:
//   - EAPOL (all)
//   - beacons/probe responses only for APs of interest (CAP-2)
// Frames larger than PWNA_FRAME_MAX are dropped and counted.
// ---------------------------------------------------------------------------

#define PWNA_TX_QUEUE_DEPTH 24
#define PWNA_TX_TASK_STACK  4096

// ---------------------------------------------------------------------------
// Legacy SD (unused on WROOM-32, kept for future boards)
// ---------------------------------------------------------------------------

#if PWNA_HAS_SD
#ifndef PWNA_SD_CS
#define PWNA_SD_CS            5
#define PWNA_SD_MOSI          23
#define PWNA_SD_MISO          19
#define PWNA_SD_SCK           18
#define PWNA_SD_SPI_HZ        4000000
#define PWNA_PCAP_DIR         "/gotchiflip/pcap"
#define PWNA_PCAP_QUEUE_DEPTH 24
#define PWNA_PCAP_MAX_PACKET  1500
#define PWNA_PCAP_MAX_FILE_MB 64
#define PWNA_PCAP_FLUSH_EVERY 32
#endif
#endif
