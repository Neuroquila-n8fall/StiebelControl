#include <heater.h>
#include <configuration.h>
#include <logger.h>

HeaterValues heater;

//——————————————————————————————————————————————————————————————————————————————
//  Receive
//——————————————————————————————————————————————————————————————————————————————

static void Store(HeaterValue &target, int32_t raw)
{
  target.Raw = raw;
  target.Known = true;
}

/// @brief Decode a received frame and update the heater state.
void ProcessBusFrame(const BusFrame &frame)
{
  // Shortest frames are heartbeats: [dest] [cmd] [sender] [crc]
  if (frame.Length < 4)
    return;

  if (Crc8(&frame.Data[1], frame.Length - 2) != frame.Data[frame.Length - 1])
  {
    heater.CrcErrors++;
    return;
  }

  heater.ValidFrames++;
  heater.LastValidFrame = millis();
  heater.SupplyFault = false;

  if (configuration.General.Sniffing)
  {
    for (int i = 0; i < frame.Length; i++)
      Log.printf("%02X ", frame.Data[i]);
    Log.println();
  }

  // Only value frames carry something we care about: [dest] [E3|F3] [sender] [id] [id] [val] [val] [crc]
  uint8_t cmd = frame.Data[1];
  if (frame.Length != 8 || (cmd != BUS_CMD_VALUE && cmd != BUS_CMD_VALUE_HI))
    return;

  uint16_t id = (frame.Data[3] << 8) | frame.Data[4];
  uint16_t value = (frame.Data[5] << 8) | frame.Data[6];

  switch (id)
  {
  case ID_SETPOINT:
    Store(heater.Setpoint, value);
    if (heater.MinSetpoint.Known ? (int32_t)value > heater.MinSetpoint.Raw : value > 200)
      heater.LastOnSetpoint = value;
    break;
  case ID_OUTLET:
    Store(heater.Outlet, (int16_t)value);
    break;
  case ID_INLET:
    Store(heater.Inlet, (int16_t)value);
    break;
  case ID_FLOW:
    Store(heater.Flow, value);
    break;
  case ID_POWER:
    Store(heater.Power, value);
    break;
  case ID_STATE:
    Store(heater.State, value);
    break;
  case ID_OFF:
    Store(heater.Off, value);
    break;
  case ID_ECO_ON:
    Store(heater.EcoOn, value);
    break;
  case ID_ECO_LEVEL:
    Store(heater.EcoLevel, value);
    break;
  case ID_MIN_SETPOINT:
    Store(heater.MinSetpoint, value);
    break;
  case ID_MAX_SETPOINT:
    Store(heater.MaxSetpoint, value);
    break;
  case ID_RATED_POWER:
    Store(heater.RatedPower, value);
    break;
  case ID_CONTROL_0051:
    Store(heater.Control0051, (int16_t)value);
    break;
  case ID_ECO_TABLE_1:
  case ID_ECO_TABLE_2:
  case ID_ECO_TABLE_3:
    heater.EcoTable[id - ID_ECO_TABLE_1] = value;
    break;
  default:
    break;
  }
}

/// @brief Both lines low for a while means the heater's low-voltage supply is gone.
/// See docs/fault-analysis.md
void CheckBusHealth()
{
  if (BusLinesLow() && MillisSinceLastEdge() > 500)
    heater.SupplyFault = true;
}

bool BusProblem()
{
  return heater.SupplyFault || heater.LastValidFrame == 0 || millis() - heater.LastValidFrame > configuration.General.BusTimeout;
}

/// @brief 0 = eco off, 1..3 = eco step, -1 = unknown
int EcoStep()
{
  if (!heater.EcoOn.Known)
    return -1;
  if (heater.EcoOn.Raw == 0)
    return 0;
  if (!heater.EcoLevel.Known)
    return -1;
  for (int i = 0; i < 3; i++)
    if (heater.EcoTable[i] == heater.EcoLevel.Raw)
      return i + 1;
  return -1;
}

/// @brief Electrical power estimate: power level (0010, %) × rated power (0014, kW).
/// Matches the heat put into the water within ~7%, see docs/protocol.md. -1 = unknown.
int32_t EstimatedPowerW()
{
  if (!heater.Power.Known)
    return -1;
  int32_t ratedKw = heater.RatedPower.Known ? heater.RatedPower.Raw : configuration.Heater.RatedPowerKw;
  if (ratedKw <= 0)
    return -1;
  return heater.Power.Raw * ratedKw * 10;
}

/// @brief Integrate the power estimate into kWh. Stops while the bus is unhealthy,
/// so a stale power value doesn't keep counting.
void UpdateEnergy()
{
  unsigned long now = millis();
  int32_t watts = EstimatedPowerW();
  if (heater.LastEnergyUpdate != 0 && watts > 0 && !BusProblem())
    heater.EnergyKwh += (double)watts * (now - heater.LastEnergyUpdate) / 3.6e9;
  heater.LastEnergyUpdate = now;
}

const char *StateToString(int32_t state)
{
  switch (state)
  {
  case 1:
    return "idle";
  case 2:
    return "heating";
  case 4:
  case 5:
    return "starting";
  default:
    return "unknown";
  }
}

//——————————————————————————————————————————————————————————————————————————————
//  Commands
//  Each one replays what the panel itself sends, see docs/protocol.md
//——————————————————————————————————————————————————————————————————————————————

//-- Conservative defaults until the panel has read the limits from the board
static int32_t MinSetpoint() { return heater.MinSetpoint.Known ? heater.MinSetpoint.Raw : 200; }
static int32_t MaxSetpoint() { return heater.MaxSetpoint.Known ? heater.MaxSetpoint.Raw : 550; }

static BusResult SendSetpointCommand(int32_t tenths)
{
  return WriteBusValue(configuration.Bus.SenderAddress, ID_SETPOINT_COMMAND, SETPOINT_COMMAND_FLAGS | (tenths & 0x3FF));
}

/// @brief Set the target temperature. Rounded to 0.5 °C and clamped to the jumpered limits.
/// Setting the minimum switches the heater off, just like turning the dial all the way down.
BusResult HeaterSetSetpoint(float celsius)
{
  if (!configuration.Bus.WriteEnabled)
    return BusWriteDisabled;

  int32_t tenths = lroundf(celsius * 2.0F) * 5;
  tenths = constrain(tenths, MinSetpoint(), MaxSetpoint());

  if (tenths <= MinSetpoint())
    return HeaterSetEnabled(false);

  // The panel clears the off flag before turning the dial up again
  if (heater.Off.Known && heater.Off.Raw == 1)
  {
    BusResult result = WriteBusValue(configuration.Bus.SenderAddress, ID_OFF, 0);
    if (result != BusOk)
      return result;
    heater.Off.Raw = 0;
    delay(100);
  }

  return SendSetpointCommand(tenths);
}

/// @brief Off = dial at minimum + 0021 = 1. On = 0021 = 0 + last setpoint.
BusResult HeaterSetEnabled(bool enabled)
{
  if (!configuration.Bus.WriteEnabled)
    return BusWriteDisabled;

  BusResult result;
  if (enabled)
  {
    result = WriteBusValue(configuration.Bus.SenderAddress, ID_OFF, 0);
    if (result != BusOk)
      return result;
    Store(heater.Off, 0);
    delay(100);
    return SendSetpointCommand(constrain(heater.LastOnSetpoint, MinSetpoint() + 5, MaxSetpoint()));
  }

  result = SendSetpointCommand(MinSetpoint());
  if (result != BusOk)
    return result;
  // The panel waits ~0.3 s before it sends the off flag
  delay(300);
  result = WriteBusValue(configuration.Bus.SenderAddress, ID_OFF, 1);
  if (result == BusOk)
    Store(heater.Off, 1);
  return result;
}

/// @brief 0 = eco off, 1..3 = eco step. The panel sends 0006 twice, then 0007.
BusResult HeaterSetEco(int step)
{
  if (!configuration.Bus.WriteEnabled)
    return BusWriteDisabled;
  if (step < 0 || step > 3)
    return BusOk;

  uint16_t on = step > 0 ? 1 : 0;
  // When switching eco off, the panel re-sends the last level unchanged
  uint16_t level = step > 0 ? heater.EcoTable[step - 1] : (heater.EcoLevel.Known ? heater.EcoLevel.Raw : heater.EcoTable[2]);

  BusResult result = BusOk;
  for (int i = 0; i < 2 && result == BusOk; i++)
  {
    result = WriteBusValue(configuration.Bus.SenderAddress, ID_ECO_ON, on);
    delay(30);
  }
  if (result != BusOk)
    return result;

  delay(50);
  result = WriteBusValue(configuration.Bus.SenderAddress, ID_ECO_LEVEL, level);
  if (result == BusOk)
  {
    // The board doesn't broadcast these, so we wouldn't see our own change otherwise
    Store(heater.EcoOn, on);
    Store(heater.EcoLevel, level);
  }
  return result;
}
