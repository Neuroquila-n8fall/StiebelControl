#include <mqtt.h>
#include <map>
#include <configuration.h>
#include <logger.h>
#include <heater.h>
#include <ha_autodiscovery.h>

//——————————————————————————————————————————————————————————————————————————————
//  MQTT Client (uses Wifi Client)
//——————————————————————————————————————————————————————————————————————————————

PubSubClient client(espClient);
PendingCommand pendingCommand;

static std::map<String, String> lastPublished;
static unsigned long lastFullPublish = 0;
static unsigned long lastMqttAttempt = 0;
//-- Limits known when discovery was last sent; re-send when they change
static int32_t discoveredMin = -1;
static int32_t discoveredMax = -1;

/// @brief Full topic for a key, ex. "stiebel/del/outlet"
String Topic(const char *key)
{
  return configuration.Mqtt.BaseTopic + "/" + key;
}

static void callback(char *topic, byte *payload, unsigned int length)
{
  String t = topic;
  String p;
  for (unsigned int i = 0; i < length; i++)
    p += (char)payload[i];
  p.trim();

  Log.printf("MQTT %s = %s\r\n", topic, p.c_str());

  // Executed in loop(), writing to the bus takes a moment
  if (t == Topic("setpoint/set"))
  {
    pendingCommand.Type = CommandSetpoint;
    pendingCommand.Value = p.toFloat();
  }
  else if (t == Topic("enabled/set"))
  {
    pendingCommand.Type = CommandEnabled;
    pendingCommand.Value = p.equalsIgnoreCase("ON") ? 1 : 0;
  }
  else if (t == Topic("eco/set"))
  {
    pendingCommand.Type = CommandEco;
    pendingCommand.Value = p.equalsIgnoreCase("off") ? 0 : p.toInt();
  }
}

static void reconnectMqtt()
{
  if (!WiFi.isConnected() || client.connected() || millis() - lastMqttAttempt < 5000)
    return;
  lastMqttAttempt = millis();

  Log.print("Attempting MQTT connection...");
  String clientId = configuration.HomeAssistant.DeviceId;
  String availability = Topic("status");

  if (client.connect(clientId.c_str(), configuration.Mqtt.User, configuration.Mqtt.Password,
                     availability.c_str(), 1, true, "offline"))
  {
    Log.println("connected");
    client.publish(availability.c_str(), "online", true);

    if (configuration.Bus.WriteEnabled)
    {
      client.subscribe(Topic("setpoint/set").c_str());
      client.subscribe(Topic("enabled/set").c_str());
      client.subscribe(Topic("eco/set").c_str());
    }

    if (configuration.HomeAssistant.Enabled)
    {
      SetupAutodiscovery();
      discoveredMin = heater.MinSetpoint.Known ? heater.MinSetpoint.Raw : -1;
      discoveredMax = heater.MaxSetpoint.Known ? heater.MaxSetpoint.Raw : -1;
    }

    PublishHeaterValues(true);
  }
  else
  {
    Log.printf("failed, rc=%d, try again in 5 seconds\r\n", client.state());
  }
}

void setupMqttClient()
{
  client.setServer(configuration.Mqtt.Server, configuration.Mqtt.Port);
  client.setBufferSize(MQTT_MAX_PACKET_SIZE);
  client.setCallback(callback);
}

void loopMqtt()
{
  reconnectMqtt();
  if (!client.connected())
    return;
  client.loop();

  // The number entity's range follows the jumpered limits once we've seen them
  if (configuration.HomeAssistant.Enabled &&
      ((heater.MinSetpoint.Known && heater.MinSetpoint.Raw != discoveredMin) ||
       (heater.MaxSetpoint.Known && heater.MaxSetpoint.Raw != discoveredMax)))
  {
    SetupAutodiscovery();
    discoveredMin = heater.MinSetpoint.Raw;
    discoveredMax = heater.MaxSetpoint.Raw;
  }

  bool force = millis() - lastFullPublish > configuration.General.RepublishInterval;
  PublishHeaterValues(force);
  if (force)
    lastFullPublish = millis();
}

//——————————————————————————————————————————————————————————————————————————————
//  Publishing
//——————————————————————————————————————————————————————————————————————————————

static void Publish(const char *key, const String &value, bool force)
{
  auto it = lastPublished.find(key);
  if (!force && it != lastPublished.end() && it->second == value)
    return;
  if (client.publish(Topic(key).c_str(), value.c_str(), true))
    lastPublished[key] = value;
}

static void PublishTenths(const char *key, const HeaterValue &v, bool force)
{
  if (v.Known)
    Publish(key, String(v.Raw / 10.0F, 1), force);
}

static void PublishRaw(const char *key, const HeaterValue &v, bool force)
{
  if (v.Known)
    Publish(key, String(v.Raw), force);
}

/// @brief Publish every known value. Unchanged values are skipped unless forced.
void PublishHeaterValues(bool force)
{
  PublishTenths("setpoint", heater.Setpoint, force);
  PublishTenths("outlet", heater.Outlet, force);
  PublishTenths("inlet", heater.Inlet, force);
  PublishTenths("flow", heater.Flow, force);
  PublishRaw("power", heater.Power, force);
  PublishTenths("eco_limit", heater.EcoLevel, force);
  PublishTenths("min_setpoint", heater.MinSetpoint, force);
  PublishTenths("max_setpoint", heater.MaxSetpoint, force);
  PublishRaw("rated_power", heater.RatedPower, force);
  PublishRaw("control_0051", heater.Control0051, force);

  int32_t watts = EstimatedPowerW();
  if (watts >= 0)
    Publish("electrical_power", String(watts), force);
  // Only once something has been counted; 3 decimals = publish every Wh
  if (heater.EnergyKwh > 0)
    Publish("energy", String(heater.EnergyKwh, 3), force);

  if (heater.State.Known)
  {
    Publish("state", StateToString(heater.State.Raw), force);
    Publish("heating", heater.State.Raw == 2 ? "ON" : "OFF", force);
  }
  if (heater.Off.Known)
    Publish("enabled", heater.Off.Raw ? "OFF" : "ON", force);

  int eco = EcoStep();
  if (eco >= 0)
    Publish("eco", eco == 0 ? "off" : String(eco), force);

  Publish("bus_problem", BusProblem() ? "ON" : "OFF", force);
  // Counters change constantly, only send them with the periodic update
  if (force)
  {
    Publish("valid_frames", String(heater.ValidFrames), true);
    Publish("crc_errors", String(heater.CrcErrors), true);
  }
}
