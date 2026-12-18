#pragma once
#include "models/WifiConfig.h"

class ConfigService {
public:
    bool begin(WifiConfig& cfg);
    bool available() const { return mounted; }
    bool decode(const String& body, WifiConfig& cfg) const;
    bool save(const WifiConfig& cfg);
private:
    bool mounted = false;
    bool load(const char* path, WifiConfig& cfg) const;
};
