#include <configuration.h>
#include <WiFi.h>

Configuration configuration;

/// @brief Fill in runtime parts of the configuration.
void SetupConfiguration()
{
  // Unique device id from the MAC address, ex. "stiebel_del_a1b2c3"
  uint64_t mac = ESP.getEfuseMac();
  char id[32];
  snprintf(id, sizeof(id), "stiebel_del_%02x%02x%02x",
           (uint8_t)(mac >> 24), (uint8_t)(mac >> 32), (uint8_t)(mac >> 40));
  configuration.HomeAssistant.DeviceId = id;
}
