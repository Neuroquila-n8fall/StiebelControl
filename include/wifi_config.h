#ifndef _WIFI_CONFIG_H
#define _WIFI_CONFIG_H

#include <Arduino.h>
#include <WiFi.h>

//——————————————————————————————————————————————————————————————————————————————
//  WiFi Settings
//——————————————————————————————————————————————————————————————————————————————

//-- Wifi Client object
extern WiFiClient espClient;

//——————————————————————————————————————————————————————————————————————————————
//  Functions
//——————————————————————————————————————————————————————————————————————————————

extern void connectWifi();
extern void checkWifi();

#endif
