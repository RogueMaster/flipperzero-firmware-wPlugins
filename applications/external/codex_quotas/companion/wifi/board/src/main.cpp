#include <Arduino.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <mbedtls/base64.h>
#include <cstring>
#include <time.h>
#include "status_led.h"

namespace {
constexpr int kFlipperRx = 44; // ESP32-S2 RX, Flipper pin 13 (TX).
constexpr int kFlipperTx = 43; // ESP32-S2 TX, Flipper pin 14 (RX).
constexpr size_t kConfigLimit = 4096;
constexpr size_t kFrameLimit = 48;

struct Settings {
    String url;
    String ssid;
    String password;
    String token;
    String ntp;
    String ca;
};

Settings settings;
bool configured = false;
bool joining = false;
bool clockStarted = false;
uint32_t lastJoin = 0;
uint32_t clockStartedAt = 0;
uint32_t lastStatusCheck = 0;
StatusPolicy statusPolicy;
StatusLed statusLed;
String consoleLine;
bool discardConsole = false;
char uartLine[8];
size_t uartLength = 0;
bool discardUart = false;

bool validToken(const String& token) {
    if(token.length() != 64) return false;
    return strspn(token.c_str(), "0123456789abcdef") == token.length();
}

bool parseSettings(const String& data, Settings& out) {
    String* fields[] = {&out.url, &out.ssid, &out.password, &out.token, &out.ntp};
    int offset = 0;
    for(String* field : fields) {
        const int end = data.indexOf('\n', offset);
        if(end < 0) return false;
        *field = data.substring(offset, end);
        if(field->indexOf('\r') >= 0) return false;
        offset = end + 1;
    }
    out.ca = data.substring(offset);
    return out.url.startsWith("https://") && out.url.endsWith("/v1/quotas") &&
           out.url.length() <= 253 && out.url.indexOf('@') < 0 && out.url.indexOf('?') < 0 &&
           out.url.indexOf('#') < 0 && out.ssid.length() > 0 && out.ssid.length() <= 32 &&
           out.password.length() <= 63 && validToken(out.token) && out.ntp.length() > 0 &&
           out.ntp.length() <= 253 && out.ca.startsWith("-----BEGIN CERTIFICATE-----\n") &&
           out.ca.indexOf("-----END CERTIFICATE-----") > 0 && out.ca.length() <= 2400;
}

void handleConsole(const String& line) {
    if(line == "CQPING") {
        Serial.println("CQBOARD 1");
        return;
    }
    if(!line.startsWith("CQCFG ")) return;
    unsigned char decoded[kConfigLimit + 1];
    size_t len = 0;
    if(mbedtls_base64_decode(
           decoded,
           kConfigLimit,
           &len,
           reinterpret_cast<const unsigned char*>(line.c_str() + 6),
           line.length() - 6) != 0 ||
       memchr(decoded, '\0', len)) {
        Serial.println("CQCFG ERROR");
        return;
    }
    decoded[len] = '\0';
    String data(reinterpret_cast<const char*>(decoded));
    Settings next;
    Preferences prefs;
    if(!parseSettings(data, next) || !prefs.begin("codexquotas", false)) {
        Serial.println("CQCFG ERROR");
        return;
    }
    const bool saved = prefs.putString("config", data) == data.length();
    prefs.end();
    if(!saved) {
        Serial.println("CQCFG ERROR");
        return;
    }
    settings = next;
    configured = true;
    joining = false;
    clockStarted = false;
    statusPolicy.reset();
    WiFi.disconnect();
    Serial.println("CQCFG OK");
}

void serviceConsole() {
    while(Serial.available()) {
        const char byte = static_cast<char>(Serial.read());
        if(byte == '\n') {
            if(!discardConsole) handleConsole(consoleLine);
            consoleLine = "";
            discardConsole = false;
        } else if(byte != '\r' && !discardConsole) {
            if(consoleLine.length() >= kConfigLimit)
                discardConsole = true;
            else
                consoleLine += byte;
        }
    }
}

bool fetchFrame() {
    if(!configured) return false;
    if(WiFi.status() != WL_CONNECTED) {
        if(!joining || millis() - lastJoin >= 15000) {
            WiFi.mode(WIFI_STA);
            WiFi.setSleep(true);
            WiFi.begin(settings.ssid.c_str(), settings.password.c_str());
            joining = true;
            lastJoin = millis();
        }
        return false;
    }
    if(!clockStarted) {
        configTime(0, 0, settings.ntp.c_str());
        clockStartedAt = millis();
        clockStarted = true;
    }
    if(time(nullptr) < 1704067200) {
        if(millis() - clockStartedAt >= 20000)
            statusLed.show(statusPolicy.relayResult(millis(), false));
        return false;
    }

    WiFiClientSecure tls;
    tls.setCACert(settings.ca.c_str());
    tls.setHandshakeTimeout(4);
    HTTPClient http;
    http.setConnectTimeout(3000);
    http.setTimeout(3000);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    http.useHTTP10(true);
    if(!http.begin(tls, settings.url)) {
        statusLed.show(statusPolicy.relayResult(millis(), false));
        return false;
    }
    http.addHeader("Authorization", "Bearer " + settings.token);
    bool success = false;
    if(http.GET() == HTTP_CODE_OK) {
        const int size = http.getSize();
        char frame[kFrameLimit];
        if(size > 6 && size < static_cast<int>(sizeof(frame)) &&
           http.getStream().readBytes(frame, size) == static_cast<size_t>(size) &&
           (memcmp(frame, "CQ1 R ", 6) == 0 || memcmp(frame, "CQ1 D ", 6) == 0) &&
           frame[size - 1] == '\n' && memchr(frame, '\n', size - 1) == nullptr) {
            Serial1.write(reinterpret_cast<const uint8_t*>(frame), size);
            success = true;
        }
    }
    http.end();
    statusLed.show(statusPolicy.relayResult(millis(), success));
    return success;
}

void serviceFlipper() {
    while(Serial1.available()) {
        const char byte = static_cast<char>(Serial1.read());
        if(byte == '\n') {
            const bool probe = !discardUart && uartLength == 4 && memcmp(uartLine, "CQ1?", 4) == 0;
            uartLength = 0;
            discardUart = false;
            if(probe && !fetchFrame()) Serial1.print("CQ1 E\n");
        } else if(!discardUart) {
            if(uartLength == sizeof(uartLine))
                discardUart = true;
            else
                uartLine[uartLength++] = byte;
        }
    }
}
} // namespace

void setup() {
    statusLed.begin();
    statusLed.show(Signal::Boot);
    Serial.setRxBufferSize(kConfigLimit + 16);
    consoleLine.reserve(kConfigLimit);
    Serial.begin(115200);
    Serial1.begin(115200, SERIAL_8N1, kFlipperRx, kFlipperTx);
    WiFi.persistent(false);
    Preferences prefs;
    if(prefs.begin("codexquotas", true)) {
        configured = parseSettings(prefs.getString("config"), settings);
        prefs.end();
    }
}

void loop() {
    serviceConsole();
    const uint32_t now = millis();
    if(configured && joining && now - lastStatusCheck >= 100) {
        lastStatusCheck = now;
        statusLed.show(statusPolicy.observeWifi(now, WiFi.status() == WL_CONNECTED, true));
    }
    serviceFlipper();
    delay(10);
}
