#ifndef _HEATER_H
#define _HEATER_H

#include <Arduino.h>
#include <bus_processor.h>

//——————————————————————————————————————————————————————————————————————————————
//  Parameter IDs, see docs/protocol.md
//——————————————————————————————————————————————————————————————————————————————

#define ID_SETPOINT 0x0000
#define ID_ECO_ON 0x0006
#define ID_ECO_LEVEL 0x0007
#define ID_INLET 0x000D
#define ID_OUTLET 0x000E
#define ID_FLOW 0x000F
#define ID_POWER 0x0010
#define ID_RATED_POWER 0x0014
#define ID_OFF 0x0021
#define ID_STATE 0x0022
#define ID_SETPOINT_COMMAND 0x0042
#define ID_MAX_SETPOINT 0x004C
#define ID_MIN_SETPOINT 0x004D
#define ID_CONTROL_0051 0x0051
#define ID_ECO_TABLE_1 0x039F
#define ID_ECO_TABLE_2 0x03A0
#define ID_ECO_TABLE_3 0x03A1

//-- High byte of the setpoint command, has never changed so far
#define SETPOINT_COMMAND_FLAGS 0x1400

//——————————————————————————————————————————————————————————————————————————————
//  Heater state as seen on the bus
//——————————————————————————————————————————————————————————————————————————————

struct HeaterValue
{
    int32_t Raw = 0;
    bool Known = false;
};

struct HeaterValues
{
    HeaterValue Setpoint;    // °C×10
    HeaterValue Outlet;      // °C×10
    HeaterValue Inlet;       // °C×10
    HeaterValue Flow;        // l/min×10
    HeaterValue Power;       // % of rated power
    HeaterValue State;       // 1 idle, 2 heating, 4/5 start-up
    HeaterValue Off;         // 1 = panel shows "OFF"
    HeaterValue EcoOn;       // 0 off, 1 on
    HeaterValue EcoLevel;    // flow limit, l/min×10
    HeaterValue MinSetpoint; // °C×10
    HeaterValue MaxSetpoint; // °C×10
    HeaterValue RatedPower;  // kW, likely
    HeaterValue Control0051; // signed, meaning unknown

    uint16_t EcoTable[3] = {80, 70, 60};

    //-- Setpoint to return to when switching back on
    int32_t LastOnSetpoint = 380;

    //-- Bus health
    unsigned long ValidFrames = 0;
    unsigned long CrcErrors = 0;
    unsigned long LastValidFrame = 0;
    bool SupplyFault = false;

    //-- Estimated electrical energy since start (kWh)
    double EnergyKwh = 0;
    unsigned long LastEnergyUpdate = 0;
};

extern HeaterValues heater;

//——————————————————————————————————————————————————————————————————————————————
//  Functions
//——————————————————————————————————————————————————————————————————————————————

extern void ProcessBusFrame(const BusFrame &frame);
extern void CheckBusHealth();
extern bool BusProblem();
extern int EcoStep();
extern const char *StateToString(int32_t state);
extern int32_t EstimatedPowerW();
extern void UpdateEnergy();

extern BusResult HeaterSetSetpoint(float celsius);
extern BusResult HeaterSetEnabled(bool enabled);
extern BusResult HeaterSetEco(int step);

#endif
