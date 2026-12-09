#ifndef _BUS_PROCESSOR_H
#define _BUS_PROCESSOR_H

#include <Arduino.h>

//——————————————————————————————————————————————————————————————————————————————
//  Panel bus (I²C, ~16 kHz, multi-master). See docs/protocol.md
//
//  Receiving: both lines trigger an interrupt on every edge. The ISR detects
//  START/STOP and samples SDA on the rising edge of SCL, exactly like
//  tools/decode.py does. It never ACKs anything, so it is invisible on the bus.
//
//  Sending: bit-banged open-drain master with clock synchronisation and
//  arbitration. If someone else wins arbitration, we back off and retry.
//——————————————————————————————————————————————————————————————————————————————

#define BUS_ADDR_ALL 0x00
#define BUS_ADDR_BOARD 0x20
#define BUS_ADDR_PANEL 0x28

#define BUS_CMD_VALUE 0xE3
#define BUS_CMD_VALUE_HI 0xF3

#define BUS_MAX_FRAME 16

struct BusFrame
{
    uint8_t Length = 0;
    uint8_t Data[BUS_MAX_FRAME];
    // Bit n set = byte n was NACKed
    uint16_t Nacks = 0;
};

enum BusResult
{
    BusOk,
    BusBusy,
    BusArbitrationLost,
    BusNack,
    BusTimeout,
    BusWriteDisabled
};

//——————————————————————————————————————————————————————————————————————————————
//  Functions
//——————————————————————————————————————————————————————————————————————————————

extern bool SetupBus(int sdaPin, int sclPin, bool writeEnabled);
extern bool ReadBusFrame(BusFrame &frame);
extern BusResult WriteBusValue(uint8_t sender, uint16_t id, uint16_t value);
extern uint8_t Crc8(const uint8_t *data, size_t length);
extern bool BusLinesLow();
extern unsigned long MillisSinceLastEdge();
extern const char *BusResultToString(BusResult result);

#endif
