# Toy Car Controller System Requirements

This document specifies the system architecture, wireless protocol, and hardware/software requirements for a toy car controller system using the CH570D microcontroller. The system consists of two parts: the **Transmitter (Remote Control)** and the **Receiver (Toy Car)**.

---

## 1. System Overview

### Transmitter (Remote)
- **Microcontroller**: WCH CH570D (QFN20 Package)
- **User Interface**:
  - Buttons: Forward (PA2), Backward (PA5), Left (PA6), Right (PA7), Speed (PA10), Pair (PA11), Stop (PA3)
  - Status LEDs: 3 speed/pairing indicator LEDs (PA4, PA8, PA9)
- **Power**: Battery-powered (via 2x AAA batteries or single-cell LiPo)

### Receiver (Car)
- **Microcontroller**: WCH CH570D (QFN20 Package)
- **Actuators**:
  - Steering Motor: Controlled by TC118SS H-Bridge; driven by Pin PA7 (Steer Left) and Pin PA10 (Steer Right)
  - Drive Motor: Controlled by H-Bridge (e.g. MX1508); driven by Pin PA2 (Forward) and Pin PA11 (Backward)
  - **PWM Frequency**: 16 kHz (near-ultrasonic) to eliminate audible motor whine and ensure smooth drive control
- **User Interface**:
  - Accelerator Input: Active High Inputs on Pins PA4 (Forward) and PA5 (Backward)
  - ROCK Switch Input: Active High Input on Pin PA6 (engages rocking mode)
  - *Note: Pin functions are independent of the Transmitter (e.g., PA4 is an input on the car but an output LED on the remote).*
  - *Note: The physical pairing button has been removed from the car in favor of a Pair-on-Boot protocol.*

---

## 2. Hardware Pin Mapping

The system utilizes a conflict-free pin configuration optimized for the CH570D/CH573 package. All buttons are configured as GPIO inputs with internal pull-up resistors (active low).

### Transmitter (Remote)
| Pin | Direction | Function | Active State / Description |
|---|---|---|---|
| **PA0** | - | SWDIO | SWD Programming Pin (Reserved) |
| **PA1** | - | SWCLK | SWD Programming Pin (Reserved) |
| **PA2** | Input | Forward Button | Active Low (Internal Pull-up) |
| **PA3** | Input | Stop Button | Active Low (Internal Pull-up) - Halts all motion |
| **PA4** | Output | Status LED 1 | Active High (Low Speed / Pairing indicator) |
| **PA5** | Input | Backward Button | Active Low (Internal Pull-up) |
| **PA6** | Input | Left Button | Active Low (Internal Pull-up) |
| **PA7** | Input | Right Button | Active Low (Internal Pull-up) |
| **PA8** | Output | Status LED 2 | Active High (Medium Speed / Pairing indicator) |
| **PA9** | Output | Status LED 3 | Active High (High Speed / Pairing indicator) |
| **PA10**| Input | Speed Button | Active Low (Internal Pull-up) |
| **PA11**| Input | Pair Button | Active Low (Internal Pull-up) |

### Receiver (Car)
| Pin | Direction | PWM/Function | Actuator / Description |
|---|---|---|---|
| **PA0** | - | SWDIO | SWD Programming Pin (Reserved) |
| **PA1** | - | SWCLK | SWD Programming Pin (Reserved) |
| **PA2** | Output | PWM | Forward Motor (Drive Forward) |
| **PA3** | - | - | Unused / No Connection |
| **PA4** | Input | GPIO Input | Accelerator Forward Switch (Active High) |
| **PA5** | Input | GPIO Input | Accelerator Backward Switch (Active High) |
| **PA6** | Input | GPIO Input | ROCK Switch (Active High) |
| **PA7** | Output | PWM/GPIO | Steering Motor (Steer Left / TC118SS IN1) |
| **PA8** | - | - | Unused / No Connection |
| **PA9** | - | - | Unused / No Connection |
| **PA10**| Output | PWM/GPIO | Steering Motor (Steer Right / TC118SS IN2) |
| **PA11**| Output | PWM | Backwards Motor (Drive Backward) |

---

## 3. Wireless Protocol & Packet Design

### 3.1 RF Physical Layer
- **Frequency Band**: 2.4 GHz Proprietary RF
- **Modulation**: GFSK (using WCH RF_PHY library)
- **Data Rate**: 2 Mbps (Default: provides shorter airtime and lower susceptibility to interference for short-range toy car operation; WCH RF_PHY supports 1 Mbps for longer range if required)
- **Transmit Power**: Max supported (+6dBm)
- **Channel Spectrum**: 0 to 79 channels (2400 MHz to 2479 MHz)
- **Packet Integrity**: Hardware-level CRC-16 (automatically calculated, appended, and verified by the WCH transceiver hardware engine)

### 3.2 Packet Structure
To ensure robustness, packets include the Remote's Unique ID (read from the CH570D's internal chip UUID/MAC), a rolling sequence number, and the control payload.

*Note: The packed structure size is exactly 10 bytes. The header is 8 bytes, and the union payload is statically 2 bytes in memory (with 1 byte of padding for the pairing payload).*

```c
#pragma pack(push, 1)
typedef struct {
    uint8_t packet_type;      // 0x01: CONTROL, 0x02: PAIR_REQUEST, 0x03: PAIR_ACK
    uint32_t remote_id;       // 32-bit unique MAC/UUID identifier of transmitter
    uint16_t sequence;        // Rolling sequence number (0 to 65535)
    uint8_t payload_len;      // Length of data payload (2 bytes for control, 1 byte for pairing)
    union {
        struct {
            uint8_t buttons;  // Bitfield: Fwd=0x01, Back=0x02, Left=0x04, Right=0x08, Stop=0x10
            uint8_t speed_lvl;// Current speed setting (0 = Low, 1 = Medium, 2 = High)
        } control;
        struct {
            uint8_t channel;  // Clean channel selected by the car (used in PAIR_ACK; remote ID is in header)
        } pairing;
    } data;
} RadioPacket;
#pragma pack(pop)
```

---

## 4. Pairing & Dynamic Spectrum Scanning Protocol

```mermaid
sequenceDiagram
    autonumber
    participant Car as Receiver (Car)
    participant Remote as Transmitter (Remote)

    Note over Remote: User holds Pair button for 3 seconds
    Remote->>Remote: Enter pairing mode (blinks all LEDs)
    loop Every ~50ms on pairing channels (15, 45, 75)
        Remote->>Car: PAIR_REQUEST (Remote ID = Chip UUID/MAC)
    end
    Note over Car: User turns on Car power switch
    Car->>Car: Start 2-second pairing scan window
    Car->>Car: Cycle RX on pairing channels (15, 45, 75)
    Car->>Car: Receives PAIR_REQUEST on pairing channel
    Car->>Car: Dynamic Spectrum Scan (RSSI scan channels 11-78)
    Car->>Car: Select channel with lowest RSSI (e.g. Ch 34)
    Car->>Car: Stores Remote ID & Channel 34 in Flash
    Car->>Remote: PAIR_ACK (including Ch 34)
    Car->>Car: Switches to Ch 34 & exits pairing mode
    Remote->>Remote: Receives PAIR_ACK
    Remote->>Remote: Stores Remote ID & Ch 34 in Flash
    Remote->>Remote: Switches to Ch 34 & exits pairing mode
    Note over Car, Remote: Paired state established
```

### Detailed Flow
1. **Transmitter (Remote) Pairing Trigger**:
   - The user holds the remote's `Pair` button for **3 seconds**.
   - The remote enters pairing mode, flashing all 3 speed LEDs in unison (**0.5s ON / 0.5s OFF**).
   - It starts broadcasting `PAIR_REQUEST` packets containing its unique 32-bit ID. The transmission cycles across the three dedicated pairing channels (channels 15, 45, and 75) every 50 ms.
2. **Receiver (Car) Pair-on-Boot Flow**:
   - The user powers on the car via its physical power switch.
   - **Unpaired State**: If no valid Remote ID is found in the car's Flash, the car enters pairing mode **indefinitely** and cycles listening on the pairing channels.
   - **Paired State (Normal Boot)**: If a valid Remote ID already exists in Flash:
     - It enters a **2-second pairing scan window** during which it cycles listening on the three pairing channels (15, 45, and 75) before enabling normal drive logic.
3. **Dynamic Channel Selection**:
   - If the car receives a `PAIR_REQUEST` on one of the pairing channels (either during the 2-second window for a paired car, or indefinitely for an unpaired car), it performs a fast RSSI scan across the candidate operational channels (channels 11 to 78, excluding the pairing channels).
   - The car identifies the channel with the lowest noise floor (e.g., Channel 34).
4. **Acknowledgment**:
   - The car writes the remote's 32-bit ID and the selected channel to Flash.
   - To prevent ACK collisions if multiple cars receive a `PAIR_REQUEST` simultaneously, the car applies a random jitter delay (e.g., 10–50 ms) before transmitting the `PAIR_ACK`.
   - It sends a `PAIR_ACK` packet containing the selected clean channel (Channel 34) back to the remote on the same pairing channel where the request was received.
5. **Save & Switching**:
   - The remote receives the `PAIR_ACK`, saves the selected channel index to Flash, and switches its RF channel to Channel 34.
   - The car immediately switches its RF channel to Channel 34 and exits the pairing sequence.
   - Both devices exit pairing mode. The car configures its radio to listen *only* on Channel 34 and *only* accept packets matching the saved `remote_id`.
   - **Timeout (No Pairing Request)**: If the car's 2-second pairing window expires on boot without receiving a `PAIR_REQUEST`, it loads the existing Remote ID/channel from Flash and enters normal control mode.
   - **Normal Operation Channeling**: Communication stays on this single negotiated fixed channel (simplex transmission from Remote to Car) to avoid channel-hopping sync overhead. Dynamic scan during pairing ensures this channel starts free of local interference.

### 4.3 Handling Multiple Cars & Collisions
- **Power-On Sequence Protocol**: Since pairing is triggered on boot, users must power on and pair only one car-remote pair at a time to prevent:
  - **Cross-Pairing (Hijacking)**: Multiple cars booting simultaneously and pairing with the same broadcasting remote.
  - **ACK Collisions**: Multiple cars sending `PAIR_ACK` packets simultaneously on the pairing channel, causing packet corruption.
- **Boot Window Restriction**: If multiple cars are already paired and are turned on simultaneously, they will not conflict as long as no remote is broadcasting a `PAIR_REQUEST` (they will transition to normal operation after 2 seconds).

---

## 5. Prevention of Interference & Robustness

### 5.1 Dynamic Spectrum Scanning
By scanning the 2.4 GHz spectrum during the pairing routine and selecting the quietest channel (e.g., avoiding local WiFi channels), the transceiver pair ensures a clear communication link.

### 5.2 Speed Settings
- **Speed Levels**: Three speed levels are supported:
  - **Low**: 40% PWM duty cycle (Reflected by PA4 ON on Remote)
    - *Startup Torque Note*: If testing reveals the drive motor has a high stall/startup voltage threshold, the firmware should implement a brief "kickstart" pulse (e.g., 100% duty cycle for 15-20 ms on initial movement) to overcome static friction, rather than lowering the low-speed duty cycle.
  - **Medium**: 75% PWM duty cycle (Reflected by PA4 and PA8 ON on Remote)
  - **High**: 100% PWM duty cycle (Reflected by PA4, PA8, and PA9 ON on Remote)
- **Speed Indicator LEDs**: The Remote updates its 3 Status LEDs in a cumulative pattern representing the active speed.
- **Flash Persistence**: The selected speed level is stored in Flash and loaded automatically upon power-up, ensuring the car starts at the user's last preferred speed.

### 5.3 Packet Validation & Deduplication
- **ID Verification**: The car discards all packets whose `remote_id` does not match the paired ID stored in flash.
- **Sequence Verification**: The car checks the `sequence` number. If a packet has a sequence number equal to or less than the last successfully processed sequence number (accounting for wrap-around), it is flagged as a duplicate and ignored.

### 5.4 Failsafe Mechanism
- **Heartbeat Timeout**: The car monitors the interval since the last valid control packet.
- **Failsafe Trigger**: If no valid control packet is received for **500 ms**:
  - All motor PWM outputs are immediately set to **0% duty cycle** (steering centered, drive motors stopped).

---

## 6. LED Status Patterns

| Device | State | LED Pattern | Description |
|---|---|---|---|
| **Remote** | Pairing Mode | **All 3 LEDs: 0.5s ON / 0.5s OFF** | All three LEDs blink in unison |
| | Active Control | **Cumulative Speed Display** | Low: PA4 ON. Med: PA4 & PA8 ON. High: PA4, PA8 & PA9 ON. |

---

## 7. Non-Volatile Memory (Flash) Storage Layout

Both devices allocate a sector in the WCH Data Flash area (EEPROM emulation) to store persistent configurations:

### Car Flash Layout
- `paired_remote_id` (4 bytes)
- `communication_channel` (1 byte)
- `is_paired_flag` (1 byte)

### Remote Flash Layout
- `my_id` (4 bytes)
- `communication_channel` (1 byte)
- `selected_speed_level` (1 byte)
