#ifndef CONFIGURATION_H
#define CONFIGURATION_H

#include <Arduino.h>

#if __has_include(<arduino_secrets.h>)
#include <arduino_secrets.h>
#else
#warning "include/arduino_secrets.h not found. Using arduino_secrets.example.h, copy it and fill in your values."
#include <arduino_secrets.example.h>
#endif

#ifndef BUS_SDA_PIN
#define BUS_SDA_PIN 21
#endif

#ifndef BUS_SCL_PIN
#define BUS_SCL_PIN 22
#endif

#ifndef HEATER_RATED_KW
#define HEATER_RATED_KW 0
#endif

#ifndef BUS_WRITE_ENABLED
#define BUS_WRITE_ENABLED 0
#endif

//——————————————————————————————————————————————————————————————————————————————
//  Configuration
//  Compile time only in this sample. JunkersControl reads the same kind of
//  structure from a JSON file, which would be the next step here.
//——————————————————————————————————————————————————————————————————————————————

struct Configuration
{
    struct Wifi_
    {
        const char *SSID = SECRET_WIFI_SSID;
        const char *Password = SECRET_WIFI_PASS;
        const char *Hostname = "STIEBEL-DEL";
    } Wifi;

    struct Mqtt_
    {
        const char *Server = SECRET_MQTT_SERVER;
        int Port = SECRET_MQTT_PORT;
        const char *User = SECRET_MQTT_USER;
        const char *Password = SECRET_MQTT_PASS;
        // All topics live below this one, ex. "stiebel/del/outlet"
        String BaseTopic = "stiebel/del";
    } Mqtt;

    struct HomeAssistant_
    {
        bool Enabled = true;
        String AutoDiscoveryPrefix = "homeassistant";
        // Filled in at runtime from the chip's MAC address
        String DeviceId = "";
    } HomeAssistant;

    struct Bus_
    {
        int SdaPin = BUS_SDA_PIN;
        int SclPin = BUS_SCL_PIN;
        // Address we put into the "sender" byte. 0x28 is the panel's own address,
        // which is the only sender the main board is known to accept commands from.
        uint8_t SenderAddress = 0x28;
        bool WriteEnabled = BUS_WRITE_ENABLED;
    } Bus;

    struct Heater_
    {
        // Rated power in kW (power jumper). The board only sends it (0014) at a cold boot,
        // so if the ESP32 starts later, this fallback is used. 0 = unknown, no power estimate.
        int RatedPowerKw = HEATER_RATED_KW;
    } Heater;

    struct General_
    {
        // Print every decoded frame to the serial console
        bool Sniffing = false;
        // Publish interval for unchanged values (ms)
        unsigned long RepublishInterval = 60000;
        // No valid frame for this long counts as a bus problem (ms)
        unsigned long BusTimeout = 10000;
    } General;
};

extern Configuration configuration;

extern void SetupConfiguration();

#endif
