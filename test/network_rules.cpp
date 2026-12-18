#include "../lib/models/NetworkRules.h"
#include <cassert>
#include <cstdio>

int main() {
    using namespace Rules;
    assert(hostname("esp32-decouverte") && hostname("a"));
    assert(!hostname("") && !hostname("-a") && !hostname("a-") && !hostname("a.local"));
    assert(!hostname("123456789012345678901234567890123"));
    assert(!elapsed(4u, 0xfffffffbu, 10u) && elapsed(5u, 0xfffffffbu, 10u));
    assert(backoff(0) == 5000 && backoff(3) == 40000 && backoff(4) == 60000 && backoff(255) == 60000);
    uint32_t ip;
    assert(ipv4("192.168.1.23", ip) && ip == 0xc0a80117);
    const char* invalid[] = {"256.1.1.1", "1.1.1.", "1.1.1", "1..2.3", "01.2.3.4", "1.2.3.4a"};
    for (auto value : invalid) assert(!ipv4(value, ip));
    const char* gw = "192.168.1.1";
    const char* mask = "255.255.255.0";
    assert(network("192.168.1.20", gw, mask, gw, ""));
    assert(!network("192.168.1.20", gw, "255.0.255.0", gw, ""));
    assert(!network("192.168.1.0", gw, mask, gw, ""));
    assert(!network("192.168.1.255", gw, mask, gw, ""));
    assert(!network("192.168.1.2", gw, mask, gw, "224.1.1.1"));
    assert(!network("192.168.2.2", gw, mask, gw, ""));
    assert(!network(gw, gw, mask, gw, ""));
    puts("OK - IPv4, DNS, masque, nom d'hote, delais et debordement millis");
}
