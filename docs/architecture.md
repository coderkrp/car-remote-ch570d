# Toy Car Controller System Architecture

This document defines the software architecture, modular interfaces, state machines, and system timing for the CH570D-based Transmitter (Remote) and Receiver (Car) systems.

---

## 1. Layered Software Architecture

Both the transmitter and receiver follow a layered architecture to decouple hardware-specific code from core application logic.

```mermaid
graph TD
    subgraph Application Layer
        App[Remote Control / Car Loop]
    end

    subgraph Service / Protocol Layer
        StateMachine[State Machine Engine]
        RFProto[RF Protocol: Packet Assembly, Seq Check, RSSI Scan]
        ButtonDebounce[Button Handler: Debounce & Hold Detection]
    end

    subgraph HAL / Drivers
        HAL_RF[RF_PHY proprietary Driver]
        HAL_PWM[Timer PWM Output Driver]
        HAL_GPIO[GPIO Input/Output Driver]
        HAL_Flash[EEPROM Emulation API]
    end

    subgraph Hardware Layer
        HW_MCU[WCH CH570D / CH573 RISC-V core]
        HW_RF[2.4 GHz Transceiver]
        HW_Periph[PWM Timers, GPIOs, Flash Sector]
    end

    App --> Service
    Service --> StateMachine & RFProto & ButtonDebounce
    StateMachine & RFProto & ButtonDebounce --> HAL
    HAL --> HAL_RF & HAL_PWM & HAL_GPIO & HAL_Flash
    HAL_RF & HAL_PWM & HAL_GPIO & HAL_Flash --> Hardware
    Hardware --> HW_MCU & HW_RF & HW_Periph
```

---

## 2. System State Machines

### 2.1 Transmitter (Remote) State Machine

The transmitter transitions between states based on user interaction (button presses), battery voltage, and transmission timers.

```mermaid
stateDiagram-v2
    [*] --> Init
    Init --> Idle : Initialization Complete
    
    state Idle {
        [*] --> Sleep
        Sleep --> WakeOnPin : Any Button Interrupt
        WakeOnPin --> Active : Process Pin State
    }

    Active --> Active : Send Control Packet (Every 20ms)
    Active --> Idle : No Buttons Pressed for 5s
    
    Active --> Pairing : Hold Pair Button for 3s
    Idle --> Pairing : Hold Pair Button for 3s
    
    state Pairing {
        [*] --> BroadcastRequest
        BroadcastRequest --> BroadcastRequest : Hop pairing channels (15, 45, 75) & Transmit (50ms)
        BroadcastRequest --> PairSuccess : PAIR_ACK Received
        BroadcastRequest --> Idle : Timeout (30s)
    }
    
    PairSuccess --> Idle : Save channel & ID to Flash
    
```

### 2.2 Receiver (Car) State Machine

The receiver manages motor states, wireless tracking, failsafe triggers, and pairing inputs.

```mermaid
stateDiagram-v2
    [*] --> Init
    Init --> UnpairedBoot : No Paired ID in Flash
    Init --> PairedBoot : Valid Paired ID in Flash

    state UnpairedBoot {
        [*] --> UnpairedPairingScan : Start scanning pairing channels
        UnpairedPairingScan --> RSSIScan : PAIR_REQUEST Received
    }

    state PairedBoot {
        [*] --> PairedPairingScan : Start 2-second scan window
        PairedPairingScan --> RSSIScan : PAIR_REQUEST Received
        PairedPairingScan --> ControlActive : 2-second Timeout Expired (Load saved configuration)
    }

    state RSSIScan {
        [*] --> PerformChannelRSSI : Scan channels 11-78
        PerformChannelRSSI --> SendACK : Select channel with lowest RSSI
        SendACK --> WriteFlash : PAIR_ACK sent to Remote
        WriteFlash --> ControlActive : Save channel & ID, enter control mode
    }

    state ControlActive {
        [*] --> ProcessCommands
        ProcessCommands --> UpdateActuators : Update Motor PWMs
        ProcessCommands --> ProcessCommands : Packet Received (Reset Heartbeat)
        ProcessCommands --> Failsafe : Heartbeat Timer > 500ms
    }

    state Failsafe {
        [*] --> StopMotors
        StopMotors --> CenterSteering : PWMs set to 0% / Default
        CenterSteering --> AlertLostSignal : Enter lost signal state
        AlertLostSignal --> ControlActive : Valid Packet Received
    }
```

---

## 3. Module API Definitions

To achieve decoupling, the system is split into four primary service modules.

### 3.1 Button Handler (`button.h` / `button.c`)
Responsible for active-low button debouncing and tracking short vs. long presses.

```c
#ifndef BUTTON_H
#define BUTTON_H

#include <stdint.h>
#include <stdbool.h>

#define BTN_HOLD_TIME_MS 3000

typedef enum {
    BTN_FORWARD = 0,
    BTN_BACKWARD,
    BTN_LEFT,
    BTN_RIGHT,
    BTN_SPEED,
    BTN_PAIR,
    BTN_STOP,
    BTN_COUNT
} Button_t;

typedef enum {
    BTN_STATE_RELEASED = 0,
    BTN_STATE_PRESSED,
    BTN_STATE_HELD
} ButtonState_t;

// Initialize GPIOs for buttons (enable pull-ups)
void Button_Init(void);

// Sample buttons periodically (called in 5ms timer interrupt)
void Button_Process(void);

// Get current state of a button
ButtonState_t Button_GetState(Button_t btn);

// Reset held status flags
void Button_ResetFlags(Button_t btn);

#endif // BUTTON_H
```

### 3.2 Motor Control Driver (`motor.h` / `motor.c`)
Responsible for translating high-level movement commands and speed settings into duty cycles.

```c
#ifndef MOTOR_H
#define MOTOR_H

#include <stdint.h>

typedef enum {
    STEER_LEFT = -1,
    STEER_CENTER = 0,
    STEER_RIGHT = 1
} SteerDir_t;

typedef enum {
    DRIVE_REVERSE = -1,
    DRIVE_STOP = 0,
    DRIVE_FORWARD = 1
} DriveDir_t;

typedef enum {
    SPEED_LOW = 0,
    SPEED_MEDIUM,
    SPEED_HIGH,
    SPEED_LEVEL_COUNT
} SpeedLevel_t;

// Initialize PWM channels on the car (PA2, PA7, PA10, PA11)
void Motor_Init(void);

#define MOTOR_FLAG_REMOTE_STOP  (1 << 0)
#define MOTOR_FLAG_PEDAL_FWD    (1 << 1)
#define MOTOR_FLAG_PEDAL_REV    (1 << 2)
#define MOTOR_FLAG_ROCK_ENGAGED (1 << 3)

// Update steering and driving based on raw direction inputs and current speed level
// steering: STEER_LEFT (-1), STEER_CENTER (0), STEER_RIGHT (1)
// drive: DRIVE_REVERSE (-1), DRIVE_STOP (0), DRIVE_FORWARD (1)
// control_flags: Bitmask containing MOTOR_FLAG_REMOTE_STOP, MOTOR_FLAG_PEDAL_FWD,
//                MOTOR_FLAG_PEDAL_REV, and MOTOR_FLAG_ROCK_ENGAGED
void Motor_SetOutputs(SteerDir_t steering, DriveDir_t drive, SpeedLevel_t speed_lvl,
                      uint8_t control_flags);

// Direct motor stop (used for failsafe trigger)
void Motor_EmergencyStop(void);

// Update the rocking state and cycle (forward/backward at Low speed alternating every 1.0s)
void Motor_UpdateRockCycle(void);

#endif // MOTOR_H
```

### 3.3 Flash Storage Manager (`flash_store.h` / `flash_store.c`)
Wraps WCH's Data Flash library to persist pairing info and speed configurations.

```c
#ifndef FLASH_STORE_H
#define FLASH_STORE_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    uint32_t paired_remote_id;
    uint8_t communication_channel;
    uint8_t is_paired;
} CarConfig_t;

// Load settings into car configuration struct
void Flash_LoadCarConfig(CarConfig_t *config);

// Write active settings back to flash
void Flash_SaveCarConfig(const CarConfig_t *config);

typedef struct {
    uint32_t my_id;
    uint8_t communication_channel;
    uint8_t selected_speed_level;
} RemoteConfig_t;

// Load settings into remote configuration struct
void Flash_LoadRemoteConfig(RemoteConfig_t *config);

// Write active settings back to flash
void Flash_SaveRemoteConfig(const RemoteConfig_t *config);

// Initialize Flash/EEPROM emulation library (shared across both roles)
bool Flash_Init(void);

#endif // FLASH_STORE_H
```

### 3.4 RF Protocol Engine (`rf_protocol.h` / `rf_protocol.c`)
Handles packet framing, RSSI scans, sequence checking, and raw packet delivery.

```c
#ifndef RF_PROTOCOL_H
#define RF_PROTOCOL_H

#include <stdint.h>
#include <stdbool.h>

#define RF_PACKET_TYPE_CONTROL 0x01
#define RF_PACKET_TYPE_REQ     0x02
#define RF_PACKET_TYPE_ACK     0x03

#pragma pack(push, 1)
typedef struct {
    uint8_t packet_type;      
    uint32_t remote_id;       
    uint16_t sequence;        
    uint8_t payload_len;      
    union {
        struct {
            uint8_t buttons;  // Bitfield: Fwd=0x01, Back=0x02, Left=0x04, Right=0x08, Stop=0x10
            uint8_t speed_lvl;
        } control;
        struct {
            uint8_t channel;  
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
void RF_Protocol_SendPacket(RadioPacket_t *packet);

// Check if a packet is received, unpacks it and validates sequence number
// Uses the locally cached paired ID for verification
bool RF_Protocol_ReceivePacket(RadioPacket_t *packet);

#endif // RF_PROTOCOL_H
```

### 3.5 WCH Proprietary RF_PHY API (`rf_phy.h`)

This is the low-level physical layer interface provided by the WCH SDK for the CH570D transceiver.

```c
#ifndef RF_PHY_H
#define RF_PHY_H

#include <stdint.h>

// Initialize RF PHY stack with a specific device role (TX or RX) and TX power (e.g. +6dBm)
// txPower: 0x00 to 0x0F (corresponds to -20dBm to +6dBm)
uint8_t RF_PHY_Init(uint8_t role, uint8_t txPower);

// Set the active transceiver frequency channel
// channel: 0 to 79 (corresponds to 2400 MHz to 2479 MHz)
void RF_PHY_SetChannel(uint8_t channel);

// Enable the receiver mode to listen for incoming packets
void RF_PHY_RxEnable(void);

// Enable transmitter mode to prepare for packet transmission
void RF_PHY_TxEnable(void);

// Transmit a raw packet buffer over the air
// pBuf: pointer to the packet payload
// len: payload length (max 32 bytes for basic payload)
uint8_t RF_PHY_SendPacket(uint8_t *pBuf, uint8_t len);

// Read RSSI (Received Signal Strength Indicator) of the current channel
// Returns RSSI in dBm
int8_t RF_PHY_GetRSSI(void);

#endif // RF_PHY_H
```

---

## 4. Flash Emulation Layout

CH570D flash memory has 256KB of total space. The last sector of the user-writable flash is allocated for EEPROM Emulation (Data Flash).

- **Data Flash Sector**: Sector 60 (Address: `0x0003C000`)

### 4.1 Car (Receiver) Configuration Mapping
```text
0x0003C000 + 0x00: Paired Remote ID (4 bytes)
0x0003C000 + 0x04: Negotiated RF Channel (1 byte)
0x0003C000 + 0x05: Pairing Status Flag (1 byte, 0xA5 = Paired)
```

### 4.2 Remote (Transmitter) Configuration Mapping
```text
0x0003C000 + 0x00: My ID (4 bytes)
0x0003C000 + 0x04: Negotiated RF Channel (1 byte)
0x0003C000 + 0x05: Selected Speed Level (1 byte)
```

---

## 5. System Timing & Control Loop

### 5.1 Transmitter (Remote) Main Loop (20 ms Period)
1. **Low-Power Sleep Mode**: If no button is pressed for 5 seconds, the transmitter shuts down the RF radio to save power and enters `LowPower_Shutdown` mode. In this mode, SRAM registers are retained. The core is configured to wake up on GPIO edge interrupts from any button pins (PA2, PA3, PA5, PA6, PA7, PA10, PA11).
2. **Read Inputs**: Debounce and evaluate the status of the buttons.
3. **Check Timers**:
   - If `Pair` button state transitions to held for 3000 ms, enter Pairing mode.
4. **Wireless Update**:
    - In **Control Mode**: Transmit `RadioPacket_t` control payload (Fwd/Back/Left/Right/Stop inputs + current sequence increment) every 20 ms.
   - In **Pairing Mode**: Switch channels sequentially across the three pairing channels (15, 45, 75) every 50 ms and send `PAIR_REQUEST`. Wait for `PAIR_ACK`.
5. **LED Control**: Update blink state based on current device mode.

### 5.2 Receiver (Car) Main Loop (Continuous / Interrupt Driven)

1. **Boot Window & Pairing Scan**:
   - On power-on, initialize system hardware and read configuration from Flash.
   - **Unpaired State**: If no valid Remote ID is stored:
     - Enter continuous Pairing Mode: cycle RX across pairing channels (15, 45, 75) and wait for a `PAIR_REQUEST`.
   - **Paired State**: If a valid Remote ID exists:
     - Start a **2-second timer** for the pairing scan window.
     - Cycle RX across pairing channels (15, 45, 75) to listen for a `PAIR_REQUEST`.
     - If the 2-second timer expires without receiving a `PAIR_REQUEST`, exit the pairing window, load the saved Remote ID and operational channel, tune the radio to that channel, and enter **Control Mode**.
2. **Pairing Negotiation**:
   - If a `PAIR_REQUEST` is received (either in Unpaired state or during the 2-second Paired boot window):
     - Perform a quick RSSI scan on candidate operational channels (11 to 78, excluding pairing channels) and select the quietest channel index.
     - Write the new Remote ID and selected channel index to Flash.
     - Send a `PAIR_ACK` containing the selected channel index back to the remote on the same pairing channel (with a 10–50 ms random jitter delay to prevent collisions if multiple cars respond simultaneously).
     - Configure the radio to the selected operational channel and enter **Control Mode**.
3. **Control Mode**:
   - Wait for packet arrivals on the negotiated operational channel.
   - Verify `remote_id` matches the paired ID, and validate the sequence number. If valid:
     - Reset the 500 ms heartbeat watchdog timer.
     - Extract remote inputs: buttons (Fwd/Back/Left/Right/Stop) and target speed level.
     - Read local inputs: Accelerator Forward (PA4), Accelerator Backward (PA5), ROCK switch (PA6).
     - Resolve input priorities:
       1. If remote Stop is active: Stop all movement (overrides accelerator and remote drive).
       2. If remote drive commands are active (Fwd/Back/Left/Right): Remote overrides local inputs (accelerator and ROCK).
       3. If remote is idle and ROCK switch is active: Run ROCK cycle (alternates forward/backward at Low speed every 1.0s).
       4. If remote is idle and ROCK is inactive: Drive based on local Accelerator (Fwd = PA4 High, Rev = PA5 High) using selected speed level.
     - Drive steering and speed actuators based on resolved states.
4. **Heartbeat Evaluation**:
   - If the 500 ms heartbeat watchdog timer expires without a valid control packet:
     - Transition to Failsafe state.
     - Call `Motor_EmergencyStop()`.
     - Note: Local accelerator and ROCK switch are disabled during failsafe as a safety precaution.
