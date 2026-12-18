#pragma once
#include <WebServer.h>
#include "network/WifiService.h"
#include "models/TaskStats.h"

class WebServerService {
public:
    WebServerService(WifiService& wifi, ConfigService& config, QueueHandle_t samples)
        : wifi(wifi), config(config), samples(samples) {}
    void begin();
    void update() { server.handleClient(); }
private:
    WebServer server{80};
    WifiService& wifi;
    ConfigService& config;
    QueueHandle_t samples;
    uint32_t lastStorageCheck = 0;
    size_t fsUsed = 0, fsTotal = 0;
    bool viaPortal();
    bool authorized();
    void redirect();
    void status();
    void json(int code, const String& body);
    void asset(const char* type, const uint8_t* first, const uint8_t* end);
};
