#ifndef _MAIN_H
#define _MAIN_H

#include <Arduino.h>
// Logging
#include <logger.h>
// General Configuration
#include <configuration.h>
// Panel bus
#include <bus_processor.h>
// Heater state and commands
#include <heater.h>
// WiFi
#include <wifi_config.h>
// MQTT
#include <mqtt.h>
// Home Assistant
#include <ha_autodiscovery.h>

// Environment
#ifndef ENV
#define ENV "NOT_SET"
#endif

// Version
#ifndef VERSION
#define VERSION "SAMPLE"
#endif

//-- Preprocessor
#define ST(A) #A
#define STR(A) ST(A)

#endif
