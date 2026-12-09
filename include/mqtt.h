#ifndef _MQTT_H
#define _MQTT_H

#include <Arduino.h>
#include <PubSubClient.h>
#include <wifi_config.h>

//——————————————————————————————————————————————————————————————————————————————
//  MQTT Client (uses Wifi Client)
//
//  Every value gets its own retained topic below configuration.Mqtt.BaseTopic,
//  e.g. stiebel/del/outlet = "43.5". Commands go to <topic>/set.
//——————————————————————————————————————————————————————————————————————————————

extern PubSubClient client;

enum CommandType
{
    CommandNone,
    CommandSetpoint,
    CommandEnabled,
    CommandEco
};

struct PendingCommand
{
    CommandType Type = CommandNone;
    float Value = 0;
};

extern PendingCommand pendingCommand;

//——————————————————————————————————————————————————————————————————————————————
//  Functions
//——————————————————————————————————————————————————————————————————————————————

extern void setupMqttClient();
extern void loopMqtt();
extern String Topic(const char *key);
extern void PublishHeaterValues(bool force);

#endif
