#include "ConfigService.h"
#include "models/NetworkRules.h"
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <esp_partition.h>

namespace {
constexpr char configFile[] = "/wifi.json";
constexpr char nextFile[] = "/wifi.tmp";
constexpr size_t maxBytes = 1024;

// Une partition absente, illisible ou partiellement écrite n'est jamais vierge.
bool partitionIsBlank() {
    const auto* part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
                                                ESP_PARTITION_SUBTYPE_DATA_SPIFFS, "spiffs");
    if (!part || !part->size) return false;
    uint8_t bytes[512];
    for (size_t i = 0; i < part->size; i += sizeof(bytes)) {
        if (esp_partition_read(part, i, bytes, sizeof(bytes)) != ESP_OK) return false;
        for (auto byte : bytes) if (byte != 0xff) return false;
        if ((i & 0x7fff) == 0) vTaskDelay(1);
    }
    return true;
}

bool textField(JsonVariantConst field, String& dst) {
    if (!field.is<const char*>()) return false;
    JsonString s = field.as<JsonString>();
    if (s.size() != strlen(s.c_str())) return false;
    dst = s.c_str();
    return dst.length() == s.size();
}
}

bool ConfigService::begin(WifiConfig& cfg) {
    mounted = LittleFS.begin(false);
    if (!mounted && partitionIsBlank()) {
        Serial.println("Première initialisation d'une partition vierge.");
        mounted = LittleFS.format() && LittleFS.begin(false);
    }
    if (!mounted) {
        Serial.println("LittleFS inaccessible. Données préservées, écriture désactivée.");
        return false;
    }
    if (!load(configFile, cfg)) {
        Serial.println("Configuration absente, vide ou invalide.");
        return false;
    }
    return true;
}

bool ConfigService::decode(const String& body, WifiConfig& cfg) const {
    if (!body.length() || body.length() > maxBytes || !body.endsWith("}")) return false;
    JsonDocument doc;
    if (deserializeJson(doc, body, DeserializationOption::NestingLimit(3)) ||
        !doc["version"].is<int>() || doc["version"].as<int>() != 1)
        return false;
    JsonObjectConst wifi = doc["wifi"];
    JsonObjectConst net = doc["network"];
    WifiConfig c;
    if (!textField(wifi["ssid"], c.ssid) || !textField(wifi["password"], c.password) ||
        !textField(wifi["hostname"], c.hostname) || !net["dhcp"].is<bool>()) return false;
    c.hostname.toLowerCase();
    if (c.ssid.isEmpty() || c.ssid.length() > 32 || !Rules::hostname(c.hostname.c_str())) return false;
    if (c.password.length() > 63 || (c.password.length() && c.password.length() < 8)) return false;
    for (char ch : c.password) if (ch < 32 || ch > 126) return false;
    c.dhcp = net["dhcp"];
    if (!c.dhcp) {
        if (!textField(net["ip"], c.ip) || !textField(net["gateway"], c.gateway) ||
            !textField(net["subnet"], c.subnet) || !textField(net["primaryDNS"], c.primaryDNS) ||
            (!net["secondaryDNS"].isNull() && !textField(net["secondaryDNS"], c.secondaryDNS))) return false;
        if (!Rules::network(c.ip.c_str(), c.gateway.c_str(), c.subnet.c_str(),
                            c.primaryDNS.c_str(), c.secondaryDNS.c_str())) return false;
    }
    cfg = std::move(c);
    return true;
}

bool ConfigService::load(const char* path, WifiConfig& cfg) const {
    if (!LittleFS.exists(path)) return false;
    File f = LittleFS.open(path, "r");
    if (!f || !f.size() || f.size() > maxBytes) return false;
    String body = f.readString();
    if (body.length() != f.size()) return false;
    body.trim();
    return decode(body, cfg);
}

bool ConfigService::save(const WifiConfig& cfg) {
    if (!mounted) return false;
    JsonDocument doc;
    doc["version"] = 1;
    auto wifi = doc["wifi"].to<JsonObject>();
    wifi["ssid"] = cfg.ssid;
    wifi["password"] = cfg.password;
    wifi["hostname"] = cfg.hostname;
    auto net = doc["network"].to<JsonObject>();
    net["dhcp"] = cfg.dhcp;
    net["ip"] = cfg.ip;
    net["gateway"] = cfg.gateway;
    net["subnet"] = cfg.subnet;
    net["primaryDNS"] = cfg.primaryDNS;
    net["secondaryDNS"] = cfg.secondaryDNS;
    if (doc.overflowed() || measureJson(doc) > maxBytes) return false;
    File file = LittleFS.open(nextFile, "w");
    if (!file) return false;
    size_t count = serializeJson(doc, file);
    file.close();
    WifiConfig check;
    if (count != measureJson(doc) || !load(nextFile, check) ||
        check.ssid != cfg.ssid || check.password != cfg.password || check.hostname != cfg.hostname ||
        check.dhcp != cfg.dhcp || check.ip != cfg.ip || check.gateway != cfg.gateway ||
        check.subnet != cfg.subnet || check.primaryDNS != cfg.primaryDNS ||
        check.secondaryDNS != cfg.secondaryDNS) return false;
    // Le renommage LittleFS remplace le fichier en une seule opération.
    return LittleFS.rename(nextFile, configFile);
}
