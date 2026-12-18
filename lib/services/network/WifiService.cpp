#include "WifiService.h"
#include "models/NetworkRules.h"
#include <WiFi.h>
#include <ArduinoJson.h>
#include <DeviceSecrets.h>

namespace {
constexpr uint32_t joinTimeout = 15000;
constexpr uint32_t restartDelay = 12000;
IPAddress address(const String& text) {
    IPAddress ip;
    if (text.length()) ip.fromString(text);
    return ip;
}
}

void WifiService::begin() {
    WiFi.persistent(false); // LittleFS est l'unique source des paramètres réseau.
    WiFi.setAutoReconnect(false);
    hasConfig = store.begin(current);
    if (hasConfig) connect();
    else openPortal();
}

const char* WifiService::phase() const {
    switch (state) {
        case State::Joining: return testing ? "testing" : "joining";
        case State::Waiting: return "waiting";
        case State::Online: return "online";
        case State::Saved: return "saved";
        default: return "setup";
    }
}

void WifiService::openPortal() {
    if (apActive) return;
    lastAp = millis();
    char suffix[5];
    snprintf(suffix, sizeof(suffix), "%04X", unsigned((ESP.getEfuseMac() >> 32) & 0xffff));
    String name = String("ESP32-Decouverte-") + suffix;
    String password = String(DEVICE_AP_PREFIX) + suffix;
    const IPAddress local(192, 168, 4, 1);
    if (!WiFi.mode(WIFI_AP) || !WiFi.softAPConfig(local, local, IPAddress(255,255,255,0)) ||
        !WiFi.softAP(name.c_str(), password.c_str())) {
        WiFi.mode(WIFI_OFF);
        Serial.println("Échec du point d'accès, nouvelle tentative dans 5 s.");
        return;
    }
    apActive = true;
    dns.setTTL(10);
    dnsActive = dns.start(53, "*", local);
    if (!dnsActive) Serial.println("DNS indisponible, utiliser l'adresse IP.");
    Serial.printf("Point d'accès %s | http://192.168.4.1/\n", name.c_str());
}

void WifiService::connect() {
    const WifiConfig& cfg = testing ? trial : current;
    state = State::Joining;
    since = millis();
    WiFi.setHostname(cfg.hostname.c_str());
    // Pendant un essai, le formulaire reste sur l'interface AP.
    bool radioReady = WiFi.mode(apActive ? WIFI_AP_STA : WIFI_STA);
    if (radioReady) {
        radioReady = cfg.dhcp
            ? WiFi.config(IPAddress(), IPAddress(), IPAddress())
            : WiFi.config(address(cfg.ip), address(cfg.gateway), address(cfg.subnet),
                          address(cfg.primaryDNS), address(cfg.secondaryDNS));
    }
    if (!radioReady) {
        onFailure("network");
        return;
    }
    WiFi.setMinSecurity(cfg.password.isEmpty() ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK);
    WiFi.begin(cfg.ssid.c_str(), cfg.password.c_str());
    Serial.println(testing ? "Test des nouveaux paramètres…" : "Connexion au réseau enregistré…");
}

bool WifiService::submit(WifiConfig&& candidate) {
    if (!apActive || busy() || !store.available()) return false;
    trial = std::move(candidate);
    testing = true;
    problem = "";
    connect();
    return true;
}

void WifiService::onFailure(const char* reason) {
    const bool wasTesting = testing;
    testing = false;
    trial = WifiConfig();
    problem = reason;
    if (WiFi.getMode() & WIFI_STA) WiFi.disconnect(false, false);
    if (!apActive) openPortal();
    else WiFi.mode(WIFI_AP);
    state = hasConfig ? State::Waiting : State::Setup;
    since = millis();
    retryDelay = wasTesting ? 60000u : Rules::backoff(failures);
    if (failures < 255) ++failures;
    Serial.println("Échec de connexion ou d'enregistrement. Configuration précédente conservée.");
}

void WifiService::onConnected() {
    if (testing && !store.save(trial)) {
        onFailure("write");
        return;
    }
    if (dnsActive) { dns.stop(); dnsActive = false; }
    since = millis();
    problem = "";
    failures = 0;
    results = "";
    Serial.printf("Adresse locale http://%s/\n", WiFi.localIP().toString().c_str());
    if (testing) {
        // Laisser au navigateur le temps d'afficher l'adresse avant le redémarrage.
        current = std::move(trial);
        testing = false;
        state = State::Saved;
        return;
    }
    if (apActive) WiFi.mode(WIFI_STA);
    apActive = false;
    state = State::Online;
    Serial.printf("Nom local http://%s.local/\n", current.hostname.c_str());
}

bool WifiService::startScan() {
    if (!apActive || busy() || (lastScan && !Rules::elapsed(millis(), lastScan, 5000))) return false;
    lastScan = millis();
    results = "";
    // Le scan asynchrone active temporairement le mode AP+STA.
    scanActive = WiFi.scanNetworks(true, false, false, 180) == WIFI_SCAN_RUNNING;
    if (!scanActive) {
        results = R"({"error":"scan"})";
        WiFi.mode(WIFI_AP);
    }
    return true;
}

void WifiService::collectScan() {
    int count = WiFi.scanComplete();
    if (count == WIFI_SCAN_RUNNING) return;
    JsonDocument doc;
    if (count < 0) doc["error"] = "scan";
    auto items = doc["networks"].to<JsonArray>();
    // L'ESP32 trie les résultats par puissance décroissante. Garder le plus fort par SSID.
    for (int i = 0; i < count && i < 255 && items.size() < 16; ++i) {
        String ssid = WiFi.SSID(i);
        if (!ssid.length()) continue;
        bool duplicate = false;
        for (JsonObjectConst item : items) {
            if (ssid == item["ssid"].as<const char*>()) { duplicate = true; break; }
        }
        if (duplicate) continue;
        auto item = items.add<JsonObject>();
        item["ssid"] = ssid;
        item["rssi"] = WiFi.RSSI(i);
        item["open"] = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
    }
    WiFi.scanDelete();
    WiFi.mode(WIFI_AP);
    scanActive = false;
    serializeJson(doc, results);
    if (doc.overflowed()) results = R"({"error":"scan"})";
}

void WifiService::update() {
    if (dnsActive) dns.processNextRequest();
    if (scanActive) { collectScan(); return; }
    const uint32_t now = millis();
    switch (state) {
        case State::Joining:
            if (WiFi.status() == WL_CONNECTED && uint32_t(WiFi.localIP()) != 0) onConnected();
            else if (Rules::elapsed(now, since, joinTimeout)) onFailure("network");
            break;
        case State::Online:
            if (WiFi.status() != WL_CONNECTED) {
                Serial.println("Connexion perdue. Reconnexion automatique.");
                state = State::Waiting;
                retryDelay = 2000;
                since = now;
            }
            break;
        case State::Waiting:
            if (Rules::elapsed(now, since, retryDelay)) {
                // Une minute pour corriger le formulaire sans concurrence sur la radio.
                if (!apActive || !WiFi.softAPgetStationNum() || Rules::elapsed(now, since, 60000))
                    connect();
            }
            break;
        case State::Saved:
            if (Rules::elapsed(now, since, restartDelay)) ESP.restart();
            break;
        case State::Setup:
            if (!apActive && Rules::elapsed(now, lastAp, 5000)) openPortal();
            break;
    }
}
