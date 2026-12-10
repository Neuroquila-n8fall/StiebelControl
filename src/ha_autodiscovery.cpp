#include <ha_autodiscovery.h>
#include <ArduinoJson.h>
#include <heater.h>
#include <logger.h>

#ifndef ENV
#define ENV "NOT_SET"
#endif
#define ST(A) #A
#define STR(A) ST(A)

//——————————————————————————————————————————————————————————————————————————————
//  Helpers
//——————————————————————————————————————————————————————————————————————————————

/// @brief Fill the fields every entity shares and return the discovery topic.
/// @param component sensor, binary_sensor, number, select, switch
/// @param objectId short id, also the state topic key, ex. "outlet"
static String PrepareEntity(DynamicJsonDocument &doc, const char *component, const char *objectId, const char *name)
{
  String deviceId = configuration.HomeAssistant.DeviceId;

  doc["name"] = name;
  doc["unique_id"] = deviceId + "_" + objectId;
  doc["object_id"] = deviceId + "_" + objectId;
  doc["state_topic"] = Topic(objectId);
  doc["availability_topic"] = Topic("status");

  JsonObject device = doc.createNestedObject("device");
  device["identifiers"][0] = deviceId;
  device["name"] = "Stiebel Eltron DEL";
  device["manufacturer"] = "Stiebel Eltron (unofficial interface)";
  device["model"] = "DEL 18/21/24 Plus";
  device["sw_version"] = "StiebelControl sample " STR(ENV);

  return configuration.HomeAssistant.AutoDiscoveryPrefix + "/" + component + "/" + deviceId + "/" + objectId + "/config";
}

static void PublishEntity(const String &topic, DynamicJsonDocument &doc)
{
  String payload;
  serializeJson(doc, payload);
  if (!client.publish(topic.c_str(), (const uint8_t *)payload.c_str(), payload.length(), true))
    Log.printf("Discovery publish failed (%u bytes): %s\r\n", payload.length(), topic.c_str());
}

static void Sensor(const char *objectId, const char *name, const char *unit, const char *deviceClass,
                   const char *stateClass, bool diagnostic = false)
{
  DynamicJsonDocument doc(1024);
  String topic = PrepareEntity(doc, "sensor", objectId, name);
  if (unit)
    doc["unit_of_measurement"] = unit;
  if (deviceClass)
    doc["device_class"] = deviceClass;
  if (stateClass)
    doc["state_class"] = stateClass;
  if (diagnostic)
    doc["entity_category"] = "diagnostic";
  PublishEntity(topic, doc);
}

static void BinarySensor(const char *objectId, const char *name, const char *deviceClass, bool diagnostic = false)
{
  DynamicJsonDocument doc(1024);
  String topic = PrepareEntity(doc, "binary_sensor", objectId, name);
  doc["device_class"] = deviceClass;
  if (diagnostic)
    doc["entity_category"] = "diagnostic";
  PublishEntity(topic, doc);
}

//——————————————————————————————————————————————————————————————————————————————
//  Entities
//——————————————————————————————————————————————————————————————————————————————

void SetupAutodiscovery()
{
  Log.println("Publishing Home Assistant discovery");

  //-- Read-only
  Sensor("setpoint", "Setpoint", "°C", "temperature", "measurement");
  Sensor("outlet", "Outlet temperature", "°C", "temperature", "measurement");
  Sensor("inlet", "Inlet temperature", "°C", "temperature", "measurement");
  Sensor("flow", "Flow", "L/min", "volume_flow_rate", "measurement");
  Sensor("power", "Heating power", "%", nullptr, "measurement");
  Sensor("electrical_power", "Electrical power (estimated)", "W", "power", "measurement");
  Sensor("energy", "Energy (estimated)", "kWh", "energy", "total_increasing");
  Sensor("state", "Operating state", nullptr, nullptr, nullptr);
  Sensor("eco_limit", "Eco flow limit", "L/min", "volume_flow_rate", nullptr);
  Sensor("min_setpoint", "Minimum setpoint", "°C", "temperature", nullptr, true);
  Sensor("max_setpoint", "Maximum setpoint", "°C", "temperature", nullptr, true);
  Sensor("rated_power", "Rated power", "kW", "power", nullptr, true);
  Sensor("control_0051", "Control value 0051", nullptr, nullptr, "measurement", true);
  Sensor("valid_frames", "Valid frames", nullptr, nullptr, "total_increasing", true);
  Sensor("crc_errors", "CRC errors", nullptr, nullptr, "total_increasing", true);
  BinarySensor("heating", "Heating", "heat");
  BinarySensor("bus_problem", "Bus problem", "problem", true);

  if (!configuration.Bus.WriteEnabled)
    return;

  //-- Controls, only with the readwrite build
  {
    DynamicJsonDocument doc(1024);
    String topic = PrepareEntity(doc, "number", "setpoint_target", "Target temperature");
    doc["state_topic"] = Topic("setpoint");
    doc["command_topic"] = Topic("setpoint/set");
    doc["min"] = (heater.MinSetpoint.Known ? heater.MinSetpoint.Raw : 200) / 10.0F;
    doc["max"] = (heater.MaxSetpoint.Known ? heater.MaxSetpoint.Raw : 550) / 10.0F;
    doc["step"] = 0.5;
    doc["unit_of_measurement"] = "°C";
    doc["device_class"] = "temperature";
    doc["mode"] = "box";
    PublishEntity(topic, doc);
  }
  {
    DynamicJsonDocument doc(1024);
    String topic = PrepareEntity(doc, "select", "eco", "Eco");
    doc["command_topic"] = Topic("eco/set");
    JsonArray options = doc.createNestedArray("options");
    options.add("off");
    options.add("1");
    options.add("2");
    options.add("3");
    PublishEntity(topic, doc);
  }
  {
    DynamicJsonDocument doc(1024);
    String topic = PrepareEntity(doc, "switch", "enabled", "Heater enabled");
    doc["command_topic"] = Topic("enabled/set");
    doc["payload_on"] = "ON";
    doc["payload_off"] = "OFF";
    PublishEntity(topic, doc);
  }
}
