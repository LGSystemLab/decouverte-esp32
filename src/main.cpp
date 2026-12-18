#include <Arduino.h>
#include "models/TaskStats.h"
#include "network/WifiService.h"
#include "system/OtaService.h"
#include "web/WebServerService.h"

#if CONFIG_FREERTOS_UNICORE
#error "ESP32 Découverte nécessite une cible à deux cœurs."
#endif

namespace {
QueueHandle_t measurements;

void MainTask(void*) {
    Serial.printf("MainTask sur le cœur %d\n", xPortGetCoreID());
    TaskStats sample = {0, 0, xPortGetCoreID()};
    TickType_t last = xTaskGetTickCount();
    for (;;) {
        sample.stackFree = uxTaskGetStackHighWaterMark(nullptr);
        xQueueOverwrite(measurements, &sample);
        vTaskDelayUntil(&last, pdMS_TO_TICKS(1000));
        ++sample.ticks;
    }
}

void WebTask(void*) {
    Serial.printf("WebTask sur le cœur %d\n", xPortGetCoreID());
    static ConfigService config;
    static WifiService wifi(config);
    static OtaService ota;
    static WebServerService web(wifi, config, measurements);
    wifi.begin();
    web.begin();
    for (;;) {
        wifi.update();
        ota.update(wifi.online(), wifi.host());
        web.update();
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}
}

void setup() {
    Serial.begin(115200);
    measurements = xQueueCreate(1, sizeof(TaskStats));
    if (!measurements ||
        xTaskCreatePinnedToCore(MainTask, "MainTask", 4096, nullptr, 1, nullptr, 1) != pdPASS ||
        xTaskCreatePinnedToCore(WebTask, "WebTask", 16384, nullptr, 2, nullptr, 0) != pdPASS) {
        Serial.println("Mémoire insuffisante pour démarrer les deux tâches.");
    }
}

void loop() {
    // Les deux tâches du projet prennent le relais.
    vTaskDelay(portMAX_DELAY);
}
