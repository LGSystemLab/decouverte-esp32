#pragma once
#include "system/ConfigService.h"
#include <DNSServer.h>

class WifiService {
public:
    explicit WifiService(ConfigService& store) : store(store) {}
    void begin();
    void update();
    bool submit(WifiConfig&& candidate);
    bool startScan();

    bool portal() const { return apActive; }
    bool online() const { return state == State::Online; }
    bool saved() const { return state == State::Saved; }
    bool scanning() const { return scanActive; }
    bool busy() const { return state == State::Joining || state == State::Saved || scanning(); }
    const char* phase() const;
    const String& host() const { return current.hostname; }
    const char* failure() const { return problem; }
    uint8_t attempts() const { return failures; }
    const String& scanResult() const { return results; }
private:
    enum class State { Setup, Joining, Waiting, Online, Saved };
    State state = State::Setup;
    ConfigService& store;
    WifiConfig current, trial;
    DNSServer dns;
    bool apActive = false, dnsActive = false, hasConfig = false, testing = false;
    bool scanActive = false;
    uint8_t failures = 0;
    uint32_t since = 0, retryDelay = 0, lastScan = 0, lastAp = 0;
    String results;
    const char* problem = "";

    void openPortal();
    void connect();
    void onFailure(const char* reason);
    void onConnected();
    void collectScan();
};
