#include "WebServerService.h"
#include "models/NetworkRules.h"
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <esp_timer.h>

// Les trois ressources sont liées au programme par board_build.embed_files.
extern const uint8_t htmlStart[] asm("_binary_web_index_html_start");
extern const uint8_t htmlEnd[] asm("_binary_web_index_html_end");
extern const uint8_t cssStart[] asm("_binary_web_style_css_start");
extern const uint8_t cssEnd[] asm("_binary_web_style_css_end");
extern const uint8_t jsStart[] asm("_binary_web_app_js_start");
extern const uint8_t jsEnd[] asm("_binary_web_app_js_end");

bool WebServerService::viaPortal() {
    return wifi.portal() && server.client().localIP() == WiFi.softAPIP();
}

bool WebServerService::authorized() {
    // Éviter les écritures depuis le LAN ou un formulaire hébergé sur un autre site.
    String host = server.hostHeader();
    return viaPortal() && (host == "192.168.4.1" || host == "192.168.4.1:80") &&
           server.header("X-ESP32-Portal") == "1";
}

void WebServerService::redirect() {
    server.sendHeader("Location", "http://192.168.4.1/", true);
    server.sendHeader("Cache-Control", "no-store");
    server.send(302, "text/plain", "");
}

void WebServerService::json(int code, const String& body) {
    server.sendHeader("Cache-Control", "no-store");
    server.send(code, "application/json; charset=utf-8", body);
}

void WebServerService::asset(const char* type, const uint8_t* first, const uint8_t* end) {
    server.sendHeader("Cache-Control", "no-cache");
    server.sendHeader("X-Content-Type-Options", "nosniff");
    server.sendHeader("Content-Security-Policy",
        "default-src 'self'; object-src 'none'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'");
    server.send_P(200, type, reinterpret_cast<const char*>(first), size_t(end - first));
}

void WebServerService::status() {
    TaskStats sample = {};
    xQueuePeek(samples, &sample, 0);
    const bool connected = wifi.online() || wifi.saved();
    if (config.available() && (!lastStorageCheck || Rules::elapsed(millis(), lastStorageCheck, 30000))) {
        fsTotal = LittleFS.totalBytes();
        fsUsed = LittleFS.usedBytes();
        lastStorageCheck = millis();
    }
    JsonDocument doc;
    doc["version"] = "1.0.0";
    doc["phase"] = wifi.phase();
    doc["portal"] = viaPortal();
    doc["hostname"] = wifi.host();
    doc["problem"] = wifi.failure();
    doc["attempts"] = wifi.attempts();
    doc["storage"] = config.available();
    if (connected) {
        doc["ip"] = WiFi.localIP().toString();
        doc["ssid"] = WiFi.SSID();
        doc["signal"] = WiFi.RSSI();
    }
    doc["heapTotal"] = ESP.getHeapSize();
    doc["heapFree"] = ESP.getFreeHeap();
    doc["heapMin"] = ESP.getMinFreeHeap();
    doc["heapBlock"] = ESP.getMaxAllocHeap();
    doc["fsTotal"] = fsTotal;
    doc["fsUsed"] = fsUsed;
    doc["uptime"] = uint32_t(esp_timer_get_time() / 1000000);
    doc["webStack"] = uxTaskGetStackHighWaterMark(nullptr);
    doc["mainStack"] = sample.stackFree;
    doc["webCore"] = xPortGetCoreID();
    doc["mainCore"] = sample.core;
    doc["ticks"] = sample.ticks;
    String payload;
    payload.reserve(540);
    serializeJson(doc, payload);
    json(200, payload);
}

void WebServerService::begin() {
    const char* headers[] = {"X-ESP32-Portal", "Content-Type"};
    server.collectHeaders(headers, 2);
    server.on("/", HTTP_GET, [this] {
        if (viaPortal() && server.hostHeader() != "192.168.4.1" && server.hostHeader() != "192.168.4.1:80")
            return redirect();
        asset("text/html; charset=utf-8", htmlStart, htmlEnd);
    });
    server.on("/favicon.ico", HTTP_GET, [this] { server.send(204, "text/plain", ""); });
    server.on("/style.css", HTTP_GET, [this] { asset("text/css", cssStart, cssEnd); });
    server.on("/app.js", HTTP_GET, [this] { asset("application/javascript", jsStart, jsEnd); });
    server.on("/api/status", HTTP_GET, [this] { status(); });
    server.on("/api/scan", HTTP_POST, [this] {
        if (!authorized()) return json(403, "{}");
        if (!wifi.startScan()) return json(409, "{}");
        json(202, "{}");
    });
    server.on("/api/scan", HTTP_GET, [this] {
        if (!authorized()) return json(403, "{}");
        if (wifi.scanning()) return json(202, "{}");
        if (!wifi.scanResult().length()) return json(404, "{}");
        json(200, wifi.scanResult());
    });
    server.on("/api/wifi", HTTP_POST, [this] {
        if (!authorized()) return json(403, "{}");
        if (!config.available()) return json(503, "{}");
        if (wifi.busy()) return json(409, "{}");
        WifiConfig candidate;
        if (!server.header("Content-Type").startsWith("application/json") ||
            !config.decode(server.arg("plain"), candidate)) return json(400, "{}");
        if (!wifi.submit(std::move(candidate))) return json(409, "{}");
        json(202, "{}");
    });
    // Les sondes Android, Apple et Windows utilisent des URL différentes.
    server.onNotFound([this] {
        if (viaPortal() && server.method() == HTTP_GET && !server.uri().startsWith("/api/") &&
            !server.uri().startsWith("/wifi.")) return redirect();
        server.send(404, "text/plain", "Introuvable");
    });
    server.begin();
}
