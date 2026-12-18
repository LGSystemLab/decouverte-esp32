#pragma once
#include <Arduino.h>

// La file transporte une copie du dernier relevé du cœur 1 vers le cœur 0.
struct TaskStats {
    uint32_t ticks;
    uint32_t stackFree;
    int core;
};
