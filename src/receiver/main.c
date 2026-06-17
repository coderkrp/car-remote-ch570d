#include "CH57x_common.h"
#include "CH572rf.h"
#include "motor.h"
#include "flash_store.h"
#include "rf_protocol.h"
#include <string.h>

// Global time tracking tick defined in motor.c and updated in TMR_IRQHandler
extern volatile uint32_t g_ms_ticks;

// Local car configuration settings
static CarConfig_t s_car_cfg;

int main(void) {
    // 1. Configure System Clock to 60 MHz (HSE PLL)
    SetSysClock(CLK_SOURCE_HSE_PLL_60MHz);
    
    // 2. Initialize Motor Controller (sets up outputs and 160 kHz timer)
    Motor_Init();
    
    // 3. Configure Local Inputs (PA4: Fwd Accelerator, PA5: Rev Accelerator, PA6: ROCK Switch)
    // Configure with internal pull-downs (active-high inputs)
    GPIOA_ModeCfg(GPIO_Pin_4 | GPIO_Pin_5 | GPIO_Pin_6, GPIO_ModeIN_PD);
    
    // 4. Initialize Flash store and load config
    Flash_Init();
    Flash_LoadCarConfig(&s_car_cfg);
    
    // Determine initial pairing status
    bool is_paired = (s_car_cfg.is_paired == 0xA5);
    
    // Initialize RF protocol module using loaded paired ID (0 if unpaired)
    uint32_t paired_id = is_paired ? s_car_cfg.paired_remote_id : 0;
    RF_Protocol_Init(paired_id);
    
    // Pairing state tracking
    bool pairing_done = false;
    const uint8_t pairing_channels[3] = {15, 45, 75};
    uint8_t channel_idx = 0;
    
    uint32_t boot_time_ms = g_ms_ticks;
    uint32_t last_hop_ms = g_ms_ticks;
    
    // Switch RF to first pairing channel to start scanning
    RF_Protocol_SetChannel(pairing_channels[channel_idx]);
    
    // --- Phase A: Boot & Pairing Scan Loop ---
    if (!is_paired) {
        // Unpaired: scan pairing channels indefinitely until a request is received
        while (!pairing_done) {
            // Hop channels every 50 ms
            if (g_ms_ticks - last_hop_ms >= 50) {
                last_hop_ms = g_ms_ticks;
                channel_idx = (channel_idx + 1) % 3;
                RF_Protocol_SetChannel(pairing_channels[channel_idx]);
            }
            
            // Poll for PAIR_REQUEST
            RadioPacket_t rx_packet;
            if (RF_Protocol_ReceivePacket(&rx_packet)) {
                if (rx_packet.packet_type == RF_PACKET_TYPE_REQ) {
                    // 1. Run dynamic spectrum scan to select quietest channel
                    uint8_t clean_chan = RF_Protocol_ScanCleanChannel();
                    
                    // 2. Save settings to config & Flash
                    s_car_cfg.paired_remote_id = rx_packet.remote_id;
                    s_car_cfg.communication_channel = clean_chan;
                    s_car_cfg.is_paired = 0xA5;
                    Flash_SaveCarConfig(&s_car_cfg);
                    
                    // 3. Update RF Protocol local cache
                    RF_Protocol_SetPairedId(s_car_cfg.paired_remote_id);
                    
                    // 4. Random jitter delay (10-50 ms) to avoid collision
                    uint32_t jitter_ms = (g_ms_ticks % 41) + 10;
                    DelayMs(jitter_ms);
                    
                    // 5. Send PAIR_ACK containing selected clean channel
                    RadioPacket_t ack_packet;
                    ack_packet.packet_type = RF_PACKET_TYPE_ACK;
                    ack_packet.remote_id = s_car_cfg.paired_remote_id;
                    ack_packet.sequence = 0;
                    ack_packet.payload_len = 1; // carrying 1 byte for channel
                    ack_packet.data.pairing.channel = clean_chan;
                    
                    // Send back on same pairing channel where request was received
                    RF_Protocol_SetChannel(pairing_channels[channel_idx]);
                    RF_Protocol_SendPacket(&ack_packet);
                    
                    // 6. Switch to operational channel and exit boot loop
                    RF_Protocol_SetChannel(clean_chan);
                    pairing_done = true;
                }
            }
            DelayMs(1);
        }
    } else {
        // Paired: Scan pairing channels for 2 seconds boot window
        while (g_ms_ticks - boot_time_ms < 2000) {
            // Hop channels every 50 ms
            if (g_ms_ticks - last_hop_ms >= 50) {
                last_hop_ms = g_ms_ticks;
                channel_idx = (channel_idx + 1) % 3;
                RF_Protocol_SetChannel(pairing_channels[channel_idx]);
            }
            
            // Poll for PAIR_REQUEST
            RadioPacket_t rx_packet;
            if (RF_Protocol_ReceivePacket(&rx_packet)) {
                if (rx_packet.packet_type == RF_PACKET_TYPE_REQ) {
                    // Pair triggered during boot window!
                    uint8_t clean_chan = RF_Protocol_ScanCleanChannel();
                    
                    s_car_cfg.paired_remote_id = rx_packet.remote_id;
                    s_car_cfg.communication_channel = clean_chan;
                    s_car_cfg.is_paired = 0xA5;
                    Flash_SaveCarConfig(&s_car_cfg);
                    
                    RF_Protocol_SetPairedId(s_car_cfg.paired_remote_id);
                    
                    uint32_t jitter_ms = (g_ms_ticks % 41) + 10;
                    DelayMs(jitter_ms);
                    
                    RadioPacket_t ack_packet;
                    ack_packet.packet_type = RF_PACKET_TYPE_ACK;
                    ack_packet.remote_id = s_car_cfg.paired_remote_id;
                    ack_packet.sequence = 0;
                    ack_packet.payload_len = 1;
                    ack_packet.data.pairing.channel = clean_chan;
                    
                    RF_Protocol_SetChannel(pairing_channels[channel_idx]);
                    RF_Protocol_SendPacket(&ack_packet);
                    
                    RF_Protocol_SetChannel(clean_chan);
                    pairing_done = true;
                    break;
                }
            }
            DelayMs(1);
        }
        
        // If 2-second boot window expired without request, load previous configuration
        if (!pairing_done) {
            RF_Protocol_SetChannel(s_car_cfg.communication_channel);
        }
    }
    
    // --- Phase B: Operational Control Loop ---
    
    // Watchdog and input caching
    uint32_t last_packet_time_ms = g_ms_ticks;
    bool failsafe_active = false;
    
    // Default cached speed level if remote control goes idle
    SpeedLevel_t current_speed = SPEED_LOW;
    
    while (1) {
        // 1. Poll for packet arrivals
        RadioPacket_t rx_packet;
        bool packet_received = RF_Protocol_ReceivePacket(&rx_packet);
        
        // Status tracking
        uint8_t remote_buttons = 0;
        
        if (packet_received) {
            if (rx_packet.packet_type == RF_PACKET_TYPE_CONTROL) {
                // Reset heartbeat watchdog
                last_packet_time_ms = g_ms_ticks;
                failsafe_active = false;
                
                // Extract commands
                remote_buttons = rx_packet.data.control.buttons;
                current_speed = (SpeedLevel_t)rx_packet.data.control.speed_lvl;
            }
        }
        
        // 2. Evaluate Heartbeat Timeout (Failsafe)
        if (g_ms_ticks - last_packet_time_ms >= 500) {
            failsafe_active = true;
            Motor_EmergencyStop();
        }
        
        if (!failsafe_active) {
            // Read local inputs
            bool local_fwd = (GPIOA_ReadPortPin(GPIO_Pin_4) != 0);
            bool local_rev = (GPIOA_ReadPortPin(GPIO_Pin_5) != 0);
            bool local_rock = (GPIOA_ReadPortPin(GPIO_Pin_6) != 0);
            
            // Resolve priorities
            SteerDir_t target_steering = STEER_CENTER;
            DriveDir_t target_drive = DRIVE_STOP;
            uint8_t motor_flags = 0;
            
            // Check remote buttons
            bool remote_fwd = (remote_buttons & 0x01) != 0;
            bool remote_back = (remote_buttons & 0x02) != 0;
            bool remote_left = (remote_buttons & 0x04) != 0;
            bool remote_right = (remote_buttons & 0x08) != 0;
            bool remote_stop = (remote_buttons & 0x10) != 0;
            
            // Priority 1: Remote Stop override
            if (remote_stop) {
                motor_flags |= MOTOR_FLAG_REMOTE_STOP;
                target_drive = DRIVE_STOP;
                target_steering = STEER_CENTER;
            }
            // Priority 2: Remote Control driving/steering overrides local inputs
            else if (remote_fwd || remote_back || remote_left || remote_right) {
                if (remote_fwd) {
                    target_drive = DRIVE_FORWARD;
                } else if (remote_back) {
                    target_drive = DRIVE_REVERSE;
                }
                
                if (remote_left) {
                    target_steering = STEER_LEFT;
                } else if (remote_right) {
                    target_steering = STEER_RIGHT;
                }
            }
            // Priority 3: Local ROCK switch active when remote is idle
            else if (local_rock) {
                motor_flags |= MOTOR_FLAG_ROCK_ENGAGED;
                Motor_UpdateRockCycle(); // toggles direction every 1.0s
                target_steering = STEER_CENTER;
            }
            // Priority 4: Local Accelerator active when remote is idle
            else {
                if (local_fwd && !local_rev) {
                    motor_flags |= MOTOR_FLAG_PEDAL_FWD;
                } else if (local_rev && !local_fwd) {
                    motor_flags |= MOTOR_FLAG_PEDAL_REV;
                }
                target_steering = STEER_CENTER;
            }
            
            // Apply outputs to actuators
            Motor_SetOutputs(target_steering, target_drive, current_speed, motor_flags);
        }
        
        // Brief CPU yield
        DelayUs(500);
    }
}
