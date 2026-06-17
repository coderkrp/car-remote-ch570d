#include "CH57x_common.h"
#include "CH572rf.h"
#include "button.h"
#include "flash_store.h"
#include "rf_protocol.h"
#include <string.h>

// Global tick counter updated in Timer 0 interrupt
volatile uint32_t g_ms_ticks = 0;

// Local remote configuration
static RemoteConfig_t s_remote_cfg;

// Track last button states for edge detection (press event)
static ButtonState_t s_last_btn_states[BTN_COUNT];

// Helper to update cumulative speed LEDs
static void UpdateSpeedLeds(uint8_t speed_level) {
    // Turn off all status LEDs first (PA4, PA8, PA9)
    GPIOA_ResetBits(GPIO_Pin_4 | GPIO_Pin_8 | GPIO_Pin_9);
    
    // Set cumulative pattern
    switch (speed_level) {
        case 2: // High Speed
            GPIOA_SetBits(GPIO_Pin_9);
            // fallthrough
        case 1: // Medium Speed
            GPIOA_SetBits(GPIO_Pin_8);
            // fallthrough
        case 0: // Low Speed
        default:
            GPIOA_SetBits(GPIO_Pin_4);
            break;
    }
}

// Edge detector for button press
static bool Button_WasPressed(Button_t btn) {
    ButtonState_t curr = Button_GetState(btn);
    bool pressed = (curr == BTN_STATE_PRESSED) && (s_last_btn_states[btn] == BTN_STATE_RELEASED);
    return pressed;
}

// Timer 0 Interrupt Handler (200 Hz / every 5 ms)
__INTERRUPT
__HIGH_CODE
void TMR_IRQHandler(void) {
    if (TMR_GetITFlag(TMR_IT_CYC_END)) {
        TMR_ClearITFlag(TMR_IT_CYC_END);
        
        g_ms_ticks += 5;
        Button_Process();
    }
}

// GPIO Port A Interrupt Handler (required for wakeup, even if it resets)
__INTERRUPT
__HIGH_CODE
void GPIOA_IRQHandler(void) {
    GPIOA_ClearITFlagBit(GPIO_Pin_2 | GPIO_Pin_3 | GPIO_Pin_5 | GPIO_Pin_6 | 
                         GPIO_Pin_7 | GPIO_Pin_10 | GPIO_Pin_11);
}

// Enter low power deep sleep
static void EnterDeepSleep(void) {
    // 1. Turn off all status LEDs
    GPIOA_ResetBits(GPIO_Pin_4 | GPIO_Pin_8 | GPIO_Pin_9);
    
    // 2. Shut down RF radio power
    RFRole_Shut();
    
    // 3. Stop Timer 0 interrupts before sleep
    TMR_ITCfg(DISABLE, TMR_IT_CYC_END);
    PFIC_DisableIRQ(TMR_IRQn);
    
    // 4. Configure GPIO pins to wake on falling edge (active-low buttons)
    uint32_t button_pins = GPIO_Pin_2 | GPIO_Pin_3 | GPIO_Pin_5 | GPIO_Pin_6 | 
                           GPIO_Pin_7 | GPIO_Pin_10 | GPIO_Pin_11;
    
    GPIOA_ClearITFlagBit(button_pins);
    GPIOA_ITModeCfg(button_pins, GPIO_ITMode_FallEdge);
    PFIC_EnableIRQ(GPIO_A_IRQn);
    
    // 5. Configure peripheral wakeup
    PWR_PeriphWakeUpCfg(ENABLE, RB_SLP_GPIO_WAKE, Fsys_Delay_3584);
    
    // 6. Enter shutdown mode (SRAM retained, resets upon GPIO wakeup)
    LowPower_Shutdown(0);
}

// Run pairing mode broadcast and negotiation
static void RunPairingMode(void) {
    uint32_t pairing_start_ms = g_ms_ticks;
    uint32_t last_hop_ms = g_ms_ticks;
    uint32_t last_blink_ms = g_ms_ticks;
    bool led_state = false;
    const uint8_t pairing_channels[3] = {15, 45, 75};
    uint8_t channel_idx = 0;
    
    // Switch to first pairing channel
    RF_Protocol_SetChannel(pairing_channels[channel_idx]);
    
    RadioPacket_t packet;
    packet.packet_type = RF_PACKET_TYPE_REQ;
    packet.remote_id = s_remote_cfg.my_id;
    packet.sequence = 0;
    packet.payload_len = 0; // Requests carry no payload
    
    // Start with LEDs ON
    GPIOA_SetBits(GPIO_Pin_4 | GPIO_Pin_8 | GPIO_Pin_9);
    led_state = true;
    
    // Enable radio listening on pairing channel to wait for ACK
    RF_Protocol_ReceivePacket(NULL); // dummy call to restart RX internally if needed
    
    while (g_ms_ticks - pairing_start_ms < 30000) { // 30-second timeout
        // 1. All 3 LEDs blink in unison (0.5s ON / 0.5s OFF)
        if (g_ms_ticks - last_blink_ms >= 500) {
            last_blink_ms = g_ms_ticks;
            led_state = !led_state;
            if (led_state) {
                GPIOA_SetBits(GPIO_Pin_4 | GPIO_Pin_8 | GPIO_Pin_9);
            } else {
                GPIOA_ResetBits(GPIO_Pin_4 | GPIO_Pin_8 | GPIO_Pin_9);
            }
        }
        
        // 2. Hop pairing channels and send PAIR_REQUEST every 50 ms
        if (g_ms_ticks - last_hop_ms >= 50) {
            last_hop_ms = g_ms_ticks;
            
            // Send request packet
            RF_Protocol_SendPacket(&packet);
            
            // Hop to next pairing channel
            channel_idx = (channel_idx + 1) % 3;
            RF_Protocol_SetChannel(pairing_channels[channel_idx]);
        }
        
        // 3. Poll for PAIR_ACK from the car
        RadioPacket_t rx_packet;
        if (RF_Protocol_ReceivePacket(&rx_packet)) {
            if (rx_packet.packet_type == RF_PACKET_TYPE_ACK) {
                // Pairing successful! Save channel and ID
                s_remote_cfg.communication_channel = rx_packet.data.pairing.channel;
                Flash_SaveRemoteConfig(&s_remote_cfg);
                
                // Exit pairing loop
                break;
            }
        }
        
        // Small delay to prevent tight loop spinning
        DelayMs(1);
    }
    
    // Switch RF to the operational channel (negotiated or previous fallback)
    RF_Protocol_SetChannel(s_remote_cfg.communication_channel);
    
    // Restore LEDs to show speed level
    UpdateSpeedLeds(s_remote_cfg.selected_speed_level);
}

int main(void) {
    // 1. Configure System Clock to 60 MHz (HSE PLL)
    SetSysClock(CLK_SOURCE_HSE_PLL_60MHz);
    
    // 2. Initialize Status LEDs (PA4, PA8, PA9) as push-pull outputs
    GPIOA_ModeCfg(GPIO_Pin_4 | GPIO_Pin_8 | GPIO_Pin_9, GPIO_ModeOut_PP_5mA);
    GPIOA_ResetBits(GPIO_Pin_4 | GPIO_Pin_8 | GPIO_Pin_9);
    
    // 3. Initialize Flash store and load config
    Flash_Init();
    Flash_LoadRemoteConfig(&s_remote_cfg);
    
    // If Flash is unprogrammed (first run), generate ID and default settings
    if (s_remote_cfg.my_id == 0xFFFFFFFF) {
        uint8_t mac_addr[6] __attribute__((aligned(4)));
        GetMACAddress(mac_addr);
        s_remote_cfg.my_id = ((uint32_t)mac_addr[0] << 24) | 
                             ((uint32_t)mac_addr[1] << 16) | 
                             ((uint32_t)mac_addr[2] << 8)  | 
                             mac_addr[3];
        s_remote_cfg.communication_channel = 34; // Default operational channel
        s_remote_cfg.selected_speed_level = 0;   // Default Low speed
        Flash_SaveRemoteConfig(&s_remote_cfg);
    }
    
    // Apply cumulative speed LEDs
    UpdateSpeedLeds(s_remote_cfg.selected_speed_level);
    
    // 4. Initialize Buttons (PA2, PA3, PA5, PA6, PA7, PA10, PA11)
    Button_Init();
    
    // Load initial last state array
    for (int i = 0; i < BTN_COUNT; i++) {
        s_last_btn_states[i] = Button_GetState(i);
    }
    
    // 5. Initialize RF Protocol using Remote's unique ID
    RF_Protocol_Init(s_remote_cfg.my_id);
    RF_Protocol_SetChannel(s_remote_cfg.communication_channel);
    
    // 6. Initialize Timer 0 at 200 Hz (every 5 ms) for button processing and ticks
    TMR_TimerInit(GetSysClock() / 200);
    TMR_ITCfg(ENABLE, TMR_IT_CYC_END);
    PFIC_EnableIRQ(TMR_IRQn);
    
    // Track timestamps
    uint32_t last_send_ms = 0;
    uint32_t last_activity_ms = g_ms_ticks;
    uint16_t seq_num = 0;
    
    while (1) {
        // Evaluate button states & transitions
        bool any_button_active = false;
        
        // Edge detector processing for Speed button
        if (Button_WasPressed(BTN_SPEED)) {
            // Cycle speed level (0 -> 1 -> 2 -> 0)
            s_remote_cfg.selected_speed_level = (s_remote_cfg.selected_speed_level + 1) % 3;
            Flash_SaveRemoteConfig(&s_remote_cfg);
            UpdateSpeedLeds(s_remote_cfg.selected_speed_level);
            
            any_button_active = true;
        }
        
        // Enter pairing mode if PAIR is held for 3 seconds
        if (Button_GetState(BTN_PAIR) == BTN_STATE_HELD) {
            Button_ResetFlags(BTN_PAIR);
            RunPairingMode();
            
            // Reset inactivity watchdog after pairing
            last_activity_ms = g_ms_ticks;
            any_button_active = true;
        }
        
        // Check if any drive/steering/stop buttons are pressed to wake watchdog
        for (int i = 0; i < BTN_COUNT; i++) {
            if (Button_GetState(i) != BTN_STATE_RELEASED) {
                any_button_active = true;
            }
        }
        
        // Update inactivity timestamp on button activity
        if (any_button_active) {
            last_activity_ms = g_ms_ticks;
        }
        
        // 5-second inactivity timeout -> sleep
        if (g_ms_ticks - last_activity_ms >= 5000) {
            EnterDeepSleep();
            // Code will reset on wake, this point is rarely reached
            last_activity_ms = g_ms_ticks;
        }
        
        // Transmit Control packet every 20 ms
        if (g_ms_ticks - last_send_ms >= 20) {
            last_send_ms = g_ms_ticks;
            
            RadioPacket_t packet;
            packet.packet_type = RF_PACKET_TYPE_CONTROL;
            packet.remote_id = s_remote_cfg.my_id;
            packet.sequence = seq_num++;
            packet.payload_len = 2; // control payload len: buttons (1) + speed_lvl (1)
            
            // Build buttons bitmask
            uint8_t btns_mask = 0;
            if (Button_GetState(BTN_FORWARD) != BTN_STATE_RELEASED)  btns_mask |= 0x01;
            if (Button_GetState(BTN_BACKWARD) != BTN_STATE_RELEASED) btns_mask |= 0x02;
            if (Button_GetState(BTN_LEFT) != BTN_STATE_RELEASED)     btns_mask |= 0x04;
            if (Button_GetState(BTN_RIGHT) != BTN_STATE_RELEASED)    btns_mask |= 0x08;
            if (Button_GetState(BTN_STOP) != BTN_STATE_RELEASED)     btns_mask |= 0x10;
            
            packet.data.control.buttons = btns_mask;
            packet.data.control.speed_lvl = s_remote_cfg.selected_speed_level;
            
            RF_Protocol_SendPacket(&packet);
        }
        
        // Save current button states for next iteration edge detection
        for (int i = 0; i < BTN_COUNT; i++) {
            s_last_btn_states[i] = Button_GetState(i);
        }
        
        // Brief CPU yield
        DelayUs(500);
    }
}
