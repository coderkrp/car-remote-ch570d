#ifndef RF_PROTOCOL_H
#define RF_PROTOCOL_H

#include <stdint.h>
#include <stdbool.h>

#define RF_PACKET_TYPE_CONTROL 0x01
#define RF_PACKET_TYPE_REQ     0x02
#define RF_PACKET_TYPE_ACK     0x03

#pragma pack(push, 1)
typedef struct {
    uint8_t packet_type;      // 0x01: CONTROL, 0x02: PAIR_REQUEST, 0x03: PAIR_ACK
    uint32_t remote_id;       // 32-bit unique MAC/UUID identifier of transmitter
    uint16_t sequence;        // Rolling sequence number (0 to 65535)
    uint8_t payload_len;      // Length of data payload (2 bytes for control, 1 byte for pairing)
    union {
        struct {
            uint8_t buttons;  // Bitfield: Fwd=0x01, Back=0x02, Left=0x04, Right=0x08, Stop=0x10
            uint8_t speed_lvl;// Current speed level (0=Low, 1=Medium, 2=High)
        } control;
        struct {
            uint8_t channel;  // Clean channel selected by the car (used in PAIR_ACK)
        } pairing;
    } data;
} RadioPacket_t;
#pragma pack(pop)

// Initialize RF hardware configuration
// paired_id should be loaded from Flash and passed here to be cached locally in the RF module
void RF_Protocol_Init(uint32_t paired_id);

// Update cached paired ID locally (used after successful pairing)
void RF_Protocol_SetPairedId(uint32_t paired_id);

// Change communication channel index
void RF_Protocol_SetChannel(uint8_t channel);

// Scan channels 11 to 78 and return the one with the lowest background RSSI
uint8_t RF_Protocol_ScanCleanChannel(void);

// Send a raw packet
void RF_Protocol_SendPacket(const RadioPacket_t *packet);

// Check if a packet is received, unpacks it and validates sequence number
// Uses the locally cached paired ID for verification
bool RF_Protocol_ReceivePacket(RadioPacket_t *packet);

#endif // RF_PROTOCOL_H
