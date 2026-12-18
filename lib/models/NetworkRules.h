#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

// Fonctions sans matériel pour pouvoir vérifier les cas limites sur un PC.
namespace Rules {
inline bool elapsed(uint32_t now, uint32_t start, uint32_t delayMs) {
    return uint32_t(now - start) >= delayMs;
}

inline uint32_t backoff(uint8_t failures) {
    return failures >= 4 ? 60000u : 5000u << failures;
}

inline bool hostname(const char* name) {
    size_t n = strlen(name);
    if (!n || n > 32 || *name == '-' || name[n - 1] == '-') return false;
    for (; *name; ++name) {
        char c = *name;
        if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != '-') return false;
    }
    return true;
}

inline bool ipv4(const char* text, uint32_t& result) {
    result = 0;
    for (int i = 0; i < 4; ++i) {
        if (*text < '0' || *text > '9') return false;
        if (*text == '0' && text[1] >= '0' && text[1] <= '9') return false;
        unsigned octet = 0;
        while (*text >= '0' && *text <= '9') {
            octet = octet * 10 + (*text++ - '0');
            if (octet > 255) return false;
        }
        result = (result << 8) | octet;
        if (i != 3 && *text++ != '.') return false;
    }
    return *text == 0;
}

inline bool unicast(uint32_t address) {
    unsigned first = address >> 24;
    return first > 0 && first != 127 && first < 224;
}

inline bool network(const char* address, const char* router, const char* mask,
                    const char* primary, const char* secondary) {
    uint32_t ip, gateway, subnet, dns;
    if (!ipv4(address, ip) || !ipv4(router, gateway) || !ipv4(mask, subnet)) return false;
    uint32_t hosts = ~subnet;
    if (!subnet || hosts < 3 || (hosts & (hosts + 1))) return false;
    if (!unicast(ip) || !unicast(gateway) || ip == gateway || ((ip ^ gateway) & subnet)) return false;
    if (!(ip & hosts) || (ip & hosts) == hosts || !(gateway & hosts) || (gateway & hosts) == hosts)
        return false;
    return ipv4(primary, dns) && unicast(dns) &&
           (!*secondary || (ipv4(secondary, dns) && unicast(dns)));
}
}
