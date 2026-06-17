#include "CH57x_common.h"
#include "CH572rf.h"
#include "rf_protocol.h"
#include <string.h>

// Low-level RF hardware configuration macros from official RF_Extend example
#ifndef PKT_DET_CFG4
#define PKT_DET_CFG4(var)     { (*((PUINT32V)0x4000C120)) = var; } // Demodulation parameter
#endif

#ifndef PKT_DET_CFG3
#define PKT_DET_CFG3(timacq)  { (*((PUINT32V)0x4000C11C)) &= ~0x3ff; (*((PUINT32V)0x4000C11C)) |= (timacq) & 0x3ff; } // Synchronization delay value
#endif

// Global time tracking ticks defined in motor.c
#ifdef ROLE_RECEIVER
extern volatile uint32_t g_ms_ticks;
#else
// Transmitter main.c will define its own g_ms_ticks
extern volatile uint32_t g_ms_ticks;
#endif

// Local state caching
static uint32_t s_paired_id = 0;
static uint16_t s_last_sequence = 0;
static bool s_last_sequence_valid = false;

// DMA buffers (must be 4-byte aligned)
static uint8_t s_tx_buf[32] __attribute__((aligned(4)));
static uint8_t s_rx_buf[64] __attribute__((aligned(4)));

// RF physical parameters
static rfipTx_t s_tx_param;
static rfipRx_t s_rx_param;

// Volatile flags set by RF callback in interrupt context
static volatile bool s_packet_received = false;
static volatile bool s_crc_error = false;
static volatile bool s_timeout = false;
static volatile bool s_tx_done = false;

// RF callback handler
__HIGH_CODE
void RF_ProcessCallBack(uint32_t status, uint8_t id) {
    (void)id; // Unused parameter
    
    if (status & RF_STATE_RX) {
        s_packet_received = true;
    }
    if (status & RF_STATE_RX_CRCERR) {
        s_crc_error = true;
    }
    if (status & RF_STATE_TIMEOUT) {
        s_timeout = true;
    }
    if (status & RF_STATE_TX_FINISH) {
        s_tx_done = true;
    }
}

// Override the weak interrupt vectors in SDK to route them to library handlers
__INTERRUPT
__HIGH_CODE
void LLE_IRQHandler(void) {
    LLE_LibIRQHandler();
}

__INTERRUPT
__HIGH_CODE
void BB_IRQHandler(void) {
    BB_LibIRQHandler();
}

void RF_Protocol_Init(uint32_t paired_id) {
    s_paired_id = paired_id;
    s_last_sequence_valid = false;

    // Apply low-level RF hardware register tuning for optimal sensitivity/range
    sys_safe_access_enable();
    R32_MISC_CTRL = (R32_MISC_CTRL & (~(0x3f << 24))) | (0xe << 24);
    sys_safe_access_disable();

    PKT_DET_CFG4(0x78);  // Set demodulation sensitivity optimization
    PKT_DET_CFG3(160);   // Set sync window to 160 (for 4/5-byte Access Address at 2M PHY mode)

    // 1. Configure GFSK 2 Mbps physical properties
    TPROPERTIES_CFG properties = {0};
    properties.whitOff = 1;         // Data Whitening OFF
    properties.modePHY = 3;        // 11: 2.4G proprietary mode
    properties.lengthCrc = 2;      // 10: 2 bytes CRC
    properties.ctlFiled = 0;       // 00: no control field
    properties.lengthAA = 1;       // 01: 4 bytes Access Address length
    properties.lengthPreamble = 1; // 01: 1 byte preamble (sufficient for 2 Mbps)
    properties.dplEnable = 0;      // 0: Nondpl (fixed length)
    properties.mode2G4 = 0;        // 00: 2 Mbps GFSK rate
    properties.bitOrderData = 0;   // 0: MSB first
    properties.crcXOREnable = 0;   // 0: no CRC XOR

    // 2. Configure RF basic role
    rfRoleConfig_t conf = {0};
    conf.rfProcessCB = RF_ProcessCallBack;
    conf.processMask = RF_STATE_RX | RF_STATE_RX_CRCERR | RF_STATE_TX_FINISH | RF_STATE_TIMEOUT;
    RFRole_BasicInit(&conf);

    // 3. Set Tx parameters
    // Default Access Address: 0x71764129 (balanced transition density)
    s_tx_param.accessAddress = 0x71764129;
    s_tx_param.accessAddressEx = 0;
    s_tx_param.crcInit = 0;
    s_tx_param.crcPoly = 0x00011021;      // CRC-16-CCITT polynomial
    s_tx_param.properties = properties.cfgVal;
    s_tx_param.txDMA = (uint32_t)s_tx_buf;
    s_tx_param.txLen = sizeof(RadioPacket_t);
    s_tx_param.waitTime = 80 * 2;         // 160us wait time
    s_tx_param.txPowerVal = 0x0F;         // Max +6dBm transmit power
    s_tx_param.whiteChannel = 0;

    // 4. Set Rx parameters
    s_rx_param.accessAddress = 0x71764129;
    s_rx_param.accessAddressEx = 0;
    s_rx_param.crcInit = 0;
    s_rx_param.crcPoly = 0x00011021;
    s_rx_param.properties = properties.cfgVal;
    s_rx_param.rxDMA = (uint32_t)s_rx_buf;
    s_rx_param.rxMaxLen = sizeof(RadioPacket_t);
    s_rx_param.timeOut = 5000 * 2;        // 5000us (5 ms) timeout
    s_rx_param.whiteChannel = 0;
}

void RF_Protocol_SetPairedId(uint32_t paired_id) {
    s_paired_id = paired_id;
    s_last_sequence_valid = false;
}

void RF_Protocol_SetChannel(uint8_t channel) {
    RFRole_Stop();
    
    // Channel frequency calculation: 2400 MHz + channel * 1 MHz
    s_tx_param.frequency = 2400000 + channel * 1000;
    s_rx_param.frequency = 2400000 + channel * 1000;
    
    s_packet_received = false;
    s_crc_error = false;
    s_timeout = false;
}

#ifdef ROLE_RECEIVER
uint8_t RF_Protocol_ScanCleanChannel(void) {
    uint8_t best_channel = 34; // default clean channel fallback
    int16_t min_noise = 100;
    
    RFRole_Stop();
    
    // Scan channels 11 to 78, skipping pairing channels 15, 45, 75
    for (uint8_t ch = 11; ch <= 78; ch++) {
        if (ch == 15 || ch == 45 || ch == 75) {
            continue;
        }
        
        s_rx_param.frequency = 2400000 + ch * 1000;
        
        s_packet_received = false;
        s_crc_error = false;
        s_timeout = false;
        
        // Start RX listening
        RFIP_SetRx(&s_rx_param);
        
        // Listen for 5 ms
        uint32_t start_ms = g_ms_ticks;
        while ((g_ms_ticks - start_ms < 5) && !s_packet_received && !s_crc_error && !s_timeout) {
            __asm__("nop");
        }
        
        // Stop radio to read/process buffer safely
        RFRole_Stop();
        
        int16_t noise_score = 0;
        if (s_packet_received) {
            // Received a valid packet (index 4 is payload, index 14 is RSSI for 10-byte payload)
            int8_t rssi = (int8_t)s_rx_buf[sizeof(RadioPacket_t) + 4];
            noise_score = rssi;
        } else if (s_crc_error) {
            // Received packet with CRC error (noise matches Access Address but fails checksum)
            int8_t rssi = (int8_t)s_rx_buf[sizeof(RadioPacket_t) + 4];
            noise_score = rssi;
        } else {
            // Timeout (quiet channel)
            noise_score = -128; // Minimum noise floor representation
        }
        
        if (noise_score < min_noise) {
            min_noise = noise_score;
            best_channel = ch;
        }
    }
    
    return best_channel;
}
#endif

void RF_Protocol_SendPacket(const RadioPacket_t *packet) {
    if (packet == NULL) return;
    
    memcpy(s_tx_buf, packet, sizeof(RadioPacket_t));
    
    RFRole_Stop();
    s_tx_done = false;
    
    RFIP_StartTx(&s_tx_param);
    
    // Wait for transmit complete interrupt callback (timeout after ~50000 loops)
    uint32_t timeout = 50000;
    while (!s_tx_done && --timeout) {
        __asm__("nop");
    }
    
    RFRole_Stop();
}

bool RF_Protocol_ReceivePacket(RadioPacket_t *packet) {
    if (packet == NULL) return false;
    
    if (s_packet_received) {
        s_packet_received = false;
        
        RadioPacket_t rx_packet;
        // Payload is written at index 4 (after 4-byte hardware header)
        memcpy(&rx_packet, &s_rx_buf[4], sizeof(RadioPacket_t));
        
        // Immediately restart RX for the next packet
        RFIP_SetRx(&s_rx_param);
        
        // Validate remote ID and sequence number for control packets
        if (rx_packet.packet_type == RF_PACKET_TYPE_CONTROL) {
            if (rx_packet.remote_id != s_paired_id) {
                return false;
            }
            if (s_last_sequence_valid) {
                int16_t diff = (int16_t)(rx_packet.sequence - s_last_sequence);
                if (diff <= 0) {
                    return false; // Old or duplicate packet
                }
            }
            s_last_sequence = rx_packet.sequence;
            s_last_sequence_valid = true;
        }
        
        memcpy(packet, &rx_packet, sizeof(RadioPacket_t));
        return true;
    }
    
    if (s_crc_error) {
        s_crc_error = false;
        RFIP_SetRx(&s_rx_param);
        return false;
    }
    
    if (s_timeout) {
        s_timeout = false;
        RFIP_SetRx(&s_rx_param);
        return false;
    }
    
    return false;
}
