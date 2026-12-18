#pragma once
#include <Arduino.h>

class OtaService {
public:
    void update(bool online, const String& hostname);
private:
    bool started = false;
};
