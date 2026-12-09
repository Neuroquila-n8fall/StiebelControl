#include <bus_processor.h>
#include <logger.h>
#include <driver/gpio.h>
#include <esp_timer.h>
#include <soc/gpio_reg.h>

//——————————————————————————————————————————————————————————————————————————————
//  Timing
//——————————————————————————————————————————————————————————————————————————————

//-- Half clock period when we are the master. The heater runs at ~16 kHz (62–65 µs period).
#define BUS_HALF_PERIOD_US 31
//-- The bus counts as idle if both lines are high and nothing moved for this long
#define BUS_IDLE_US 3000
//-- Give up waiting for an idle bus after this long
#define BUS_IDLE_TIMEOUT_MS 500
//-- Clock stretching / slow slave limit
#define BUS_SCL_TIMEOUT_US 2000
//-- Attempts per frame. The main board itself uses 1 attempt + 3 retries.
#define BUS_ATTEMPTS 4

//——————————————————————————————————————————————————————————————————————————————
//  Receiver state (shared with the ISR)
//——————————————————————————————————————————————————————————————————————————————

static int busSda = -1;
static int busScl = -1;
static bool busWriteEnabled = false;
static QueueHandle_t frameQueue = nullptr;

static volatile bool transmitting = false;
static volatile int64_t lastEdgeUs = 0;
static volatile uint8_t lastLines = 0x03;

static BusFrame currentFrame;
static bool inFrame = false;
static uint8_t bitCount = 0;
static uint16_t shiftRegister = 0;

//-- Bit 0 = SDA, bit 1 = SCL. Pins must be < 32.
static inline uint8_t IRAM_ATTR ReadLines()
{
  uint32_t in = REG_READ(GPIO_IN_REG);
  return ((in >> busSda) & 1) | (((in >> busScl) & 1) << 1);
}

static inline void IRAM_ATTR PushFrame()
{
  if (currentFrame.Length == 0)
    return;
  BaseType_t woken = pdFALSE;
  xQueueSendFromISR(frameQueue, &currentFrame, &woken);
  if (woken)
    portYIELD_FROM_ISR();
}

static void IRAM_ATTR OnBusEdge()
{
  uint8_t now = ReadLines();
  uint8_t previous = lastLines;
  lastLines = now;
  lastEdgeUs = esp_timer_get_time();

  // Our own frames are not decoded
  if (transmitting)
    return;

  bool sda = now & 0x01;
  bool scl = now & 0x02;
  bool previousSda = previous & 0x01;
  bool previousScl = previous & 0x02;

  // SDA changing while SCL is high: START (falling) or STOP (rising)
  if (scl && previousScl && sda != previousSda)
  {
    if (!sda)
    {
      if (inFrame)
        PushFrame(); // repeated START
      inFrame = true;
      currentFrame.Length = 0;
      currentFrame.Nacks = 0;
      bitCount = 0;
      shiftRegister = 0;
    }
    else
    {
      if (inFrame)
        PushFrame();
      inFrame = false;
    }
    return;
  }

  // Rising SCL: sample SDA. 8 data bits + ACK bit per byte.
  if (scl && !previousScl && inFrame)
  {
    shiftRegister = (shiftRegister << 1) | (sda ? 1 : 0);
    if (++bitCount == 9)
    {
      if (currentFrame.Length < BUS_MAX_FRAME)
      {
        if (shiftRegister & 0x01)
          currentFrame.Nacks |= (1 << currentFrame.Length);
        currentFrame.Data[currentFrame.Length++] = (shiftRegister >> 1) & 0xFF;
      }
      bitCount = 0;
      shiftRegister = 0;
    }
  }
}

//——————————————————————————————————————————————————————————————————————————————
//  Setup & receive
//——————————————————————————————————————————————————————————————————————————————

/// @brief Configure the bus pins and start listening.
/// @param writeEnabled false configures the pins as pure inputs, so we can never drive the bus.
bool SetupBus(int sdaPin, int sclPin, bool writeEnabled)
{
  if (sdaPin < 0 || sdaPin > 31 || sclPin < 0 || sclPin > 31)
  {
    Log.println("Bus pins must be GPIO 0..31.");
    return false;
  }

  busSda = sdaPin;
  busScl = sclPin;
  busWriteEnabled = writeEnabled;

  gpio_config_t config = {};
  config.pin_bit_mask = (1ULL << busSda) | (1ULL << busScl);
  config.mode = writeEnabled ? GPIO_MODE_INPUT_OUTPUT_OD : GPIO_MODE_INPUT;
  // The heater's pull-ups (and the ones on the ESP32 side of the isolator) do the job
  config.pull_up_en = GPIO_PULLUP_DISABLE;
  config.pull_down_en = GPIO_PULLDOWN_DISABLE;
  config.intr_type = GPIO_INTR_DISABLE;
  gpio_config(&config);

  if (writeEnabled)
  {
    // Open drain: 1 = released
    gpio_set_level((gpio_num_t)busSda, 1);
    gpio_set_level((gpio_num_t)busScl, 1);
  }

  frameQueue = xQueueCreate(32, sizeof(BusFrame));
  if (frameQueue == nullptr)
    return false;

  lastLines = ReadLines();
  lastEdgeUs = esp_timer_get_time();
  attachInterrupt(busSda, OnBusEdge, CHANGE);
  attachInterrupt(busScl, OnBusEdge, CHANGE);
  return true;
}

/// @brief Fetch the next received frame, if any. Non-blocking.
bool ReadBusFrame(BusFrame &frame)
{
  if (frameQueue == nullptr)
    return false;
  return xQueueReceive(frameQueue, &frame, 0) == pdTRUE;
}

bool BusLinesLow()
{
  return ReadLines() == 0x00;
}

unsigned long MillisSinceLastEdge()
{
  return (unsigned long)((esp_timer_get_time() - lastEdgeUs) / 1000);
}

/// @brief CRC-8, poly 0x49, init 0x00, no reflection, no final XOR.
/// Calculated over everything after the destination byte.
uint8_t Crc8(const uint8_t *data, size_t length)
{
  uint8_t crc = 0;
  for (size_t i = 0; i < length; i++)
  {
    crc ^= data[i];
    for (int b = 0; b < 8; b++)
      crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x49) : (uint8_t)(crc << 1);
  }
  return crc;
}

const char *BusResultToString(BusResult result)
{
  switch (result)
  {
  case BusOk:
    return "ok";
  case BusBusy:
    return "bus busy";
  case BusArbitrationLost:
    return "arbitration lost";
  case BusNack:
    return "NACK";
  case BusTimeout:
    return "SCL timeout";
  case BusWriteDisabled:
    return "write disabled";
  }
  return "?";
}

//——————————————————————————————————————————————————————————————————————————————
//  Transmit (bit-banged master)
//——————————————————————————————————————————————————————————————————————————————

static inline void SdaRelease() { gpio_set_level((gpio_num_t)busSda, 1); }
static inline void SdaLow() { gpio_set_level((gpio_num_t)busSda, 0); }
static inline void SclLow() { gpio_set_level((gpio_num_t)busScl, 0); }
static inline bool SdaIsHigh() { return gpio_get_level((gpio_num_t)busSda); }

//-- Release SCL and wait until it actually goes high (clock stretching / other master)
static bool SclRelease()
{
  gpio_set_level((gpio_num_t)busScl, 1);
  unsigned long start = micros();
  while (!gpio_get_level((gpio_num_t)busScl))
  {
    if (micros() - start > BUS_SCL_TIMEOUT_US)
      return false;
  }
  return true;
}

static bool WaitForIdle()
{
  unsigned long start = millis();
  while (millis() - start < BUS_IDLE_TIMEOUT_MS)
  {
    if (ReadLines() == 0x03 && esp_timer_get_time() - lastEdgeUs > BUS_IDLE_US)
      return true;
    delay(1);
  }
  return false;
}

static BusResult WriteFrameOnce(const uint8_t *data, size_t length)
{
  if (!WaitForIdle())
    return BusBusy;

  transmitting = true;
  // Someone may have started in the meantime
  if (ReadLines() != 0x03)
  {
    transmitting = false;
    return BusBusy;
  }

  BusResult result = BusOk;

  // START
  SdaLow();
  delayMicroseconds(BUS_HALF_PERIOD_US);
  SclLow();
  delayMicroseconds(BUS_HALF_PERIOD_US);

  for (size_t i = 0; i < length && result == BusOk; i++)
  {
    for (int bit = 7; bit >= 0; bit--)
    {
      bool one = (data[i] >> bit) & 0x01;
      if (one)
        SdaRelease();
      else
        SdaLow();
      delayMicroseconds(BUS_HALF_PERIOD_US);

      if (!SclRelease())
      {
        result = BusTimeout;
        break;
      }

      // We let SDA go high but somebody holds it low: another master wins.
      // Release everything and get out of the way, no STOP.
      if (one && !SdaIsHigh())
      {
        SdaRelease();
        lastLines = ReadLines();
        transmitting = false;
        return BusArbitrationLost;
      }

      delayMicroseconds(BUS_HALF_PERIOD_US);
      SclLow();
    }
    if (result != BusOk)
      break;

    // ACK bit
    SdaRelease();
    delayMicroseconds(BUS_HALF_PERIOD_US);
    if (!SclRelease())
    {
      result = BusTimeout;
      break;
    }
    bool ack = !SdaIsHigh();
    delayMicroseconds(BUS_HALF_PERIOD_US);
    SclLow();

    if (!ack)
      result = BusNack;
  }

  // STOP
  SdaLow();
  delayMicroseconds(BUS_HALF_PERIOD_US);
  SclRelease();
  delayMicroseconds(BUS_HALF_PERIOD_US);
  SdaRelease();
  delayMicroseconds(BUS_HALF_PERIOD_US);

  lastLines = ReadLines();
  lastEdgeUs = esp_timer_get_time();
  transmitting = false;
  return result;
}

/// @brief Send a value frame as general call: 00 E3 <sender> <id> <value> <crc>
/// Retries like the main board does: up to 4 attempts, 10–40 ms apart.
BusResult WriteBusValue(uint8_t sender, uint16_t id, uint16_t value)
{
  if (!busWriteEnabled)
    return BusWriteDisabled;

  uint8_t frame[8] = {
      BUS_ADDR_ALL,
      BUS_CMD_VALUE,
      sender,
      (uint8_t)(id >> 8),
      (uint8_t)(id & 0xFF),
      (uint8_t)(value >> 8),
      (uint8_t)(value & 0xFF),
      0};
  frame[7] = Crc8(&frame[1], 6);

  BusResult result = BusBusy;
  for (int attempt = 0; attempt < BUS_ATTEMPTS; attempt++)
  {
    result = WriteFrameOnce(frame, sizeof(frame));
    if (result == BusOk)
      break;
    delay(random(10, 41));
  }

  Log.printf("TX 00 E3 %02X %04X = %u: %s\r\n", sender, id, value, BusResultToString(result));
  return result;
}
