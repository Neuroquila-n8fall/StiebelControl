//——————————————————————————————————————————————————————————————————————————————
//  StiebelControl sample firmware
//
//  !! SAMPLE CODE - NOT PRODUCTION TESTED !!
//
//  It compiles, it follows what the bus captures show, and that's it. It has
//  not been run against a real heater yet. Writing to the bus can make the
//  heater misbehave, and a water heater that misbehaves can scald you.
//  Read docs/firmware.md before connecting this to anything.
//——————————————————————————————————————————————————————————————————————————————

#include <Arduino.h>

// Main Header
#include <main.h>

Print &Log = Serial;

void setup()
{
  Serial.begin(115200);
  delay(500);
  Serial.printf("\e[1;32mRunning Environment: %s\r\n\e[0m", STR(ENV));
  Serial.printf("\e[1;32mRunning Build: %s\r\n\e[0m", STR(VERSION));
  Serial.println("\e[1;31mSAMPLE CODE - NOT PRODUCTION TESTED. See docs/firmware.md\e[0m");

  SetupConfiguration();

  Log.printf("Bus: SDA GPIO%d, SCL GPIO%d, %s\r\n",
             configuration.Bus.SdaPin, configuration.Bus.SclPin,
             configuration.Bus.WriteEnabled ? "READ + WRITE" : "read only");

  if (!SetupBus(configuration.Bus.SdaPin, configuration.Bus.SclPin, configuration.Bus.WriteEnabled))
  {
    Log.println("Bus setup failed.");
    return;
  }

  connectWifi();
  setupMqttClient();
}

static void ExecutePendingCommand()
{
  if (pendingCommand.Type == CommandNone)
    return;

  PendingCommand command = pendingCommand;
  pendingCommand.Type = CommandNone;

  // Never write blind: we want to have heard the board recently
  if (BusProblem())
  {
    Log.println("Command ignored: bus not healthy.");
    return;
  }

  BusResult result = BusOk;
  switch (command.Type)
  {
  case CommandSetpoint:
    result = HeaterSetSetpoint(command.Value);
    break;
  case CommandEnabled:
    result = HeaterSetEnabled(command.Value > 0);
    break;
  case CommandEco:
    result = HeaterSetEco((int)command.Value);
    break;
  default:
    break;
  }

  if (result != BusOk)
    Log.printf("Command failed: %s\r\n", BusResultToString(result));
}

void loop()
{
  BusFrame frame;
  while (ReadBusFrame(frame))
    ProcessBusFrame(frame);

  CheckBusHealth();
  UpdateEnergy();
  checkWifi();
  loopMqtt();
  ExecutePendingCommand();
}
