#include <wifi_config.h>
#include <configuration.h>
#include <logger.h>

WiFiClient espClient;

//-- Last connection attempt
static unsigned long lastWifiAttempt = 0;

void connectWifi()
{
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(configuration.Wifi.Hostname);
  WiFi.begin(configuration.Wifi.SSID, configuration.Wifi.Password);
  lastWifiAttempt = millis();

  Log.print("Connecting to WiFi");
  unsigned long start = millis();
  while (!WiFi.isConnected() && millis() - start < 20000)
  {
    delay(500);
    Log.print(".");
  }
  Log.println();

  if (WiFi.isConnected())
    Log.printf("WiFi connected, IP %s\r\n", WiFi.localIP().toString().c_str());
  else
    Log.println("WiFi not connected yet, will keep trying in the background.");
}

/// @brief Non-blocking reconnect. The bus keeps being read while WiFi is down.
void checkWifi()
{
  if (WiFi.isConnected() || millis() - lastWifiAttempt < 30000)
    return;
  lastWifiAttempt = millis();
  Log.println("WiFi lost, reconnecting...");
  WiFi.disconnect();
  WiFi.begin(configuration.Wifi.SSID, configuration.Wifi.Password);
}
