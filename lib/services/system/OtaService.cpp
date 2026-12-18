#include "OtaService.h"
#include <ArduinoOTA.h>
#include <DeviceSecrets.h>

void OtaService::update(bool online, const String& hostname) {
    if (!online) {
        if (started) ArduinoOTA.end();
        started = false;
        return;
    }
    if (!started) {
        ArduinoOTA.setHostname(hostname.c_str());
        ArduinoOTA.setPasswordHash(DEVICE_OTA_HASH);
        ArduinoOTA.onStart([] { Serial.println("Mise à jour OTA en cours…"); });
        ArduinoOTA.onError([](ota_error_t code) { Serial.printf("Erreur OTA %u\n", unsigned(code)); });
        ArduinoOTA.begin();
        started = true;
    }
    ArduinoOTA.handle();
}
