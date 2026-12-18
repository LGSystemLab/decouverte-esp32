#pragma once
#include <Arduino.h>

struct WifiConfig {
    String ssid;
    String password;
    String hostname = "esp32-decouverte";
    bool dhcp = true;
    String ip, gateway, subnet, primaryDNS, secondaryDNS;
};
