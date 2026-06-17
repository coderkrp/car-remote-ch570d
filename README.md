# CH570D Based Toy Car Controller Firmware

An advanced, bare-metal firmware system for a remote-controlled toy car based on the **WCH CH570D** 32-bit RISC-V microcontroller (QFN20 Package). This repository contains the code for both the **Transmitter (Remote Control)** and the **Receiver (Toy Car)**, utilizing a proprietary 2.4 GHz GFSK radio protocol for communication.

---

## 🚀 Key Technical Features

- **Proprietary 2.4 GHz RF Protocol**: Implements a high-speed GFSK modulation link running at **2 Mbps** default data rate (configurable to 1 Mbps for longer range) powered by the precompiled WCH RF Basic Library (`libCH57xRF.a`). Integrated with hardware-level CRC-16 for frame validation.
- **Dynamic Spectrum Scan & Pairing**: Operates on a safe "Pair-on-Boot" protocol. When pairing is triggered, the receiver performs an RSSI scan across 68 channels (channels 11–78) to identify the quietest frequency (lowest noise floor) before establishing a simplex communication link to minimize interference from local Wi-Fi networks.
- **Ultrasonic PWM Motor Control**: Drives H-Bridge controllers (TC118SS for steering, MX1508 for drive motors) using a near-ultrasonic **16 kHz PWM frequency** to eliminate high-pitched audible motor whine.
- **Dual Control Input Resolution**: Smart control logic on the receiver arbitrates between wireless remote commands, local physical accelerator pedal switches (forward/backward), and an on-car "ROCK" switch (for rocking mode simulation).
- **Failsafe Watchdog**: A built-in software heartbeat timer triggers an emergency halt (0% duty cycle on all motor outputs and centers steering) if no valid control packet is received for **500 ms**.
- **Low-Power Deep Sleep**: The transmitter automatically enters low-power sleep mode if no buttons are pressed for 5 seconds, waking up via GPIO edge-triggered interrupts on any of the control buttons.
- **Flash Configuration Persistence**: Important parameters (paired remote IDs, negotiated channel indexes, active speed levels) are persisted in non-volatile data flash (EEPROM emulation) at Sector 60 (`0x0003C000`).
- **High-torque Kickstart Pulse**: Overcomes static friction on low speed (40% PWM duty cycle) by supplying a brief 15–20 ms 100% duty cycle pulse when initial movement is commanded.

---

## 📂 Repository Structure

The project is structured for building with **PlatformIO** using the community-maintained WCH RISC-V platform:

```text
├── .gitignore
├── platformio.ini         # PlatformIO environment config
├── BUILD.md               # Compilation and flashing guide
├── include/               # System and API header definitions
│   ├── button.h           # Debounce & hold button interface
│   ├── flash_store.h      # EEPROM emulation configuration storage API
│   ├── motor.h            # PWM speed/steering driver interface
│   ├── rf_protocol.h      # Radio packet definitions and protocol driver API
│   └── CH572rf.h          # WCH RF Basic Library SDK wrapper
├── lib/
│   └── libCH57xRF.a       # Vendor precompiled RF basic library (link target)
├── src/
│   ├── transmitter/       # Transmitter (Remote Control) source files
│   │   ├── main.c         # Transmitter execution flow & sleep management
│   │   └── button.c       # Debounced button input tracking
│   ├── receiver/          # Receiver (Toy Car) source files
│   │   ├── main.c         # Receiver execution flow & failsafe logic
│   │   └── motor.c        # PWM generation & priority resolution
│   └── shared/            # Common drivers compiled into both targets
│       ├── flash_store.c  # Configuration storage backend
│       └── rf_protocol.c  # RF protocol state machine and transceiver driver
└── docs/                  # In-depth architectural & hardware documentations
    ├── architecture.md    # API descriptions, loops, timing, and state machines
    ├── hardware.md        # Schematics, BOM, wiring guidelines, and pin tables
    ├── requirements.md    # Specifications, packet design, and pairing sequences
    └── ch57x_mcu_primer.md# WCH CH57x family registers and programming primer
```

### Key Source Files & Configs
* ⚙️ **Build Environment:** [platformio.ini](file:///home/kaspar/Code/car_remote/platformio.ini)
* 📡 **Radio & Framing:** [rf_protocol.c](file:///home/kaspar/Code/car_remote/src/shared/rf_protocol.c) | [rf_protocol.h](file:///home/kaspar/Code/car_remote/include/rf_protocol.h)
* 🚗 **Motor Control & Logic:** [motor.c](file:///home/kaspar/Code/car_remote/src/receiver/motor.c) | [motor.h](file:///home/kaspar/Code/car_remote/include/motor.h)
* 🖲️ **Button Handling:** [button.c](file:///home/kaspar/Code/car_remote/src/transmitter/button.c) | [button.h](file:///home/kaspar/Code/car_remote/include/button.h)
* 💾 **Data Persistence:** [flash_store.c](file:///home/kaspar/Code/car_remote/src/shared/flash_store.c) | [flash_store.h](file:///home/kaspar/Code/car_remote/include/flash_store.h)
* 🛫 **Transmitter Core:** [src/transmitter/main.c](file:///home/kaspar/Code/car_remote/src/transmitter/main.c)
* 🛬 **Receiver Core:** [src/receiver/main.c](file:///home/kaspar/Code/car_remote/src/receiver/main.c)

---

## ⚡ Hardware Connections & Pin Mapping

### 🎮 Transmitter (Remote) Pinout
All buttons use the CH570D's internal GPIO pull-up resistors (active low inputs).

| GPIO Pin | Function | Active State / Description |
|:---:|---|---|
| **PA0** | SWDIO | SWD Programming Interface (Reserved) |
| **PA1** | SWCLK | SWD Programming Interface (Reserved) |
| **PA2** | Forward Button | Active Low (Internal Pull-Up) |
| **PA3** | Stop Button | Active Low (Internal Pull-Up) - Stops all motors immediately |
| **PA4** | Status LED 1 | Active High (Low Speed / Pairing indicator, via 330Ω) |
| **PA5** | Backward Button | Active Low (Internal Pull-Up) |
| **PA6** | Left Button | Active Low (Internal Pull-Up) |
| **PA7** | Right Button | Active Low (Internal Pull-Up) |
| **PA8** | Status LED 2 | Active High (Medium Speed / Pairing indicator, via 330Ω) |
| **PA9** | Status LED 3 | Active High (High Speed / Pairing indicator, via 330Ω) |
| **PA10**| Speed Button | Active Low (Internal Pull-Up) - Cycles Speed Levels |
| **PA11**| Pair Button | Active Low (Internal Pull-Up) - Long press (3s) triggers pairing |

### 🏎️ Receiver (Car) Pinout
H-Bridge drivers require complementary PWM/GPIO control logic. External/internal pull-downs should be configured on the active-high input switches.

| GPIO Pin | Mode | Connection Target | Description |
|:---:|:---:|---|---|
| **PA0** | - | SWDIO | SWD Programming Interface (Reserved) |
| **PA1** | - | SWCLK | SWD Programming Interface (Reserved) |
| **PA2** | PWM | Forward Drive (MX1508-B IN1) | Drives Car Forward |
| **PA3** | - | Unused | No connection |
| **PA4** | GPIO In | Accelerator Forward Switch | Active High input from foot pedal |
| **PA5** | GPIO In | Accelerator Backward Switch | Active High input from foot pedal |
| **PA6** | GPIO In | ROCK Mode Switch | Active High input; triggers auto-rocking cycle |
| **PA7** | PWM/GPIO| Steer Left (TC118SS IN1) | Controls Left Steering |
| **PA8** | - | Unused | No connection |
| **PA9** | - | Unused | No connection |
| **PA10**| PWM/GPIO| Steer Right (TC118SS IN2) | Controls Right Steering |
| **PA11**| PWM | Backward Drive (MX1508-B IN2) | Drives Car Backward (Reverse) |

> [!IMPORTANT]
> To prevent excessive electrical noise from desensitizing the 2.4 GHz radio receiver, solder a **0.1µF ceramic capacitor** directly across the terminals of all brushed DC motors.

---

## 📶 Pairing & Dynamic Spectrum Protocol

The system utilizes an advanced frequency negotiations handshake sequence on startup:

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

For detailed specifications on multi-device handling, packet integrity verification, and dynamic scanning logic, refer to [docs/requirements.md](file:///home/kaspar/Code/car_remote/docs/requirements.md#L105-L163).

---

## 🛠️ Build and Flash Environment

The firmware utilizes PlatformIO CLI or PlatformIO IDE in VS Code. All compiler tools (RISC-V GCC) and framework targets are fetched automatically on first compile.

### 📦 Quick Compilation

1. Build both transmitter and receiver configurations:
   ```bash
   pio run
   ```
2. Build specific environment targets:
   ```bash
   # Build Transmitter Only
   pio run -e transmitter

   # Build Receiver Only
   pio run -e receiver
   ```

### ⚡ Flashing the Firmware

Connect a **WCH-LinkE** programmer to the target's programming pins (VCC, GND, PA0/SWDIO, PA1/SWCLK) and execute:

```bash
# Flash Transmitter
pio run -e transmitter -t upload

# Flash Receiver
pio run -e receiver -t upload
```

For alternative flashing protocols (such as USB ISP bootloader) or deep configuration steps, please consult the complete [BUILD.md](file:///home/kaspar/Code/car_remote/BUILD.md) documentation.

---

## 🧠 SDK Implementation Quirks & Adjustments

During target hardware driver implementation, some undocumented properties of the WCH `noneos-sdk` framework and the proprietary radio registers were integrated to ensure robustness:

1. **RF Analog Bias (`R32_MISC_CTRL`)**: The proprietary 2.4G physical transceiver requires manual tuning of internal analog amplifiers and bias registers. To enable radio operation, the safe access register must be configured on boot:
   ```c
   sys_safe_access_enable();
   R32_MISC_CTRL = (R32_MISC_CTRL & (~(0x3f << 24))) | (0xe << 24);
   sys_safe_access_disable();
   ```
2. **Access Address Correlation Window (`PKT_DET_CFG3`)**: Set to **160** to allow correct synchronization delay matching for 2 Mbps GFSK packets containing a 4-byte Access Address.
3. **GPIO Framework Constraints**: The framework lacks standard GPIO read-pin functions (e.g. `GPIOA_ReadInputPins`). Readings must be done directly via `GPIOA_ReadPortPin(GPIO_Pin_X)` (which returns a bitwise mask rather than boolean values) and edge flags must be configured via `GPIOA_ITModeCfg`.
4. **Sleep Wakeup Timing**: Deep sleep retention requires the use of the `Fsys_Delay_3584` stabilization parameter to prevent system clock hanging or boot failure upon wake.

For a full breakdown of low-level constraints, state machine loops, and hardware registers, read [docs/architecture.md](file:///home/kaspar/Code/car_remote/docs/architecture.md#L426-L443).
