#if !defined(HA_AUTODISCOVERY_H)
#define HA_AUTODISCOVERY_H

#include <Arduino.h>
#include <configuration.h>
#include <mqtt.h>

//——————————————————————————————————————————————————————————————————————————————
//  Home Assistant MQTT Discovery
//  https://www.home-assistant.io/integrations/mqtt/#mqtt-discovery
//——————————————————————————————————————————————————————————————————————————————

extern void SetupAutodiscovery();

#endif // HA_AUTODISCOVERY_H
