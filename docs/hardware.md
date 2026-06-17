# Toy Car Controller Hardware Documentation

This document describes the hardware component selections, wiring connections, and electrical guidelines for the CH570D Transmitter (Remote) and Receiver (Car).

---

## 1. Component Choices

### 1.1 Microcontroller: WCH CH570D (QFN20 Package)
- **Why**: 32-bit RISC-V core with built-in 2.4GHz GFSK proprietary radio, extremely low cost, 12 available GPIOs (PA0 to PA11), and low power sleep modes.
- **Form Factor**: QFN20 is selected for its ultra-compact 3x3mm footprint.

### 1.2 Motor Driver (Car): MX1508 Dual H-Bridge (or TC1508S)
- **Why**: A highly compact, low-cost dual H-bridge driver designed for battery-powered toy cars (operating range 2V - 10V).
- **Operation**: Supports up to two DC brushed motors. We require two MX1508 modules (or one 4-channel equivalent) to control all 4 actuator lines (Left/Right steering motors, Front/Back drive motors).
- **Current Limits & Safety**: The MX1508 is rated for up to 1.5A peak and 0.8A - 1A continuous per channel. Ensure the chosen DC motor's peak stall current under max load does not exceed these thresholds. If a larger, higher-draw motor is used, consider a pin-compatible or beefier driver (e.g., TB6612FNG or TB6645).

### 1.3 Power Supply
- **Transmitter**: Powered by 2x AAA batteries (3V nominal) or a single-cell LiPo (3.7V nominal), regulated down to 3.0V or 3.3V for the CH570D using a low-dropout (LDO) regulator (e.g., XC6206P302MR or XC6206P332MR).
- **Receiver**: Powered by a 3.7V LiPo battery (1S) or 4x AA batteries (6V nominal), regulated down to 3.3V for the CH570D using an LDO regulator (e.g., XC6206P332MR), while the motors run directly off raw battery voltage for maximum torque.

---

## 2. Wiring Diagram & Connections

### 2.1 Transmitter (Remote) Schematic

```text
               WCH CH570D (QFN20)
             +---------------------+
   GND <---->| GND             VCC |<----> +3V Battery
             |                     |
   PA0 (SWD)<|--[ SWDIO Reserved ] |
   PA1 (SWD)<|--[ SWCLK Reserved ] |
   PA2 (Fwd) <|--[ Button (Fwd) ]---|---> GND
   PA3 (Stp) <|--[ Button (Stop) ]--|---> GND
   PA5 (Rev) <|--[ Button (Rev) ]---|---> GND
   PA6 (Lft) <|--[ Button (Lft) ]---|---> GND
   PA7 (Rgt) <|--[ Button (Rgt) ]---|---> GND
  PA10 (Spd) <|--[ Button (Spd) ]---|---> GND
  PA11 (Par) <|--[ Button (Par) ]---|---> GND
             |                     |
   PA4 (LED) |--->[ Resistor 330R ]-+--->[ LED 1 ]---> GND
   PA8 (LED) |--->[ Resistor 330R ]-+--->[ LED 2 ]---> GND
   PA9 (LED) |--->[ Resistor 330R ]-+--->[ LED 3 ]---> GND
             +---------------------+
```

### 2.2 Receiver (Car) Schematic

```text
                                WCH CH570D (QFN20)
                              +---------------------+
                    GND <---->| GND             VCC |<----> +3.3V LDO Output
                              |                     |
        PA0 (SWDIO)       <|--[ SWDIO Reserved ]
        PA1 (SWCLK)       <|--[ SWCLK Reserved ]
        PA3 (Unused)      <|--[ Unconnected ]
                               |                     |
       PA7 (Steer Left PWM)  --->[ IN1 TC118SS Driver ] (Steers Left)
      PA10 (Steer Right PWM) --->[ IN2 TC118SS Driver ] (Steers Right)
       PA2 (Forward Motor PWM)-->[ IN1 Motor Driver B ] (Drives Forward)
      PA11 (Back Motor PWM)  --->[ IN2 Motor Driver B ] (Drives Backward)
                              |                     |
     PA4 (Pedal Fwd Input) <---|--[ Switch (Fwd) ]---|---> VCC
     PA5 (Pedal Rev Input) <---|--[ Switch (Rev) ]---|---> VCC
     PA6 (ROCK Input)      <---|--[ Switch (Rock) ]--|---> VCC
                              |                     |
       PA8 (Unused)       <|--[ Unconnected ]
       PA9 (Unused)       <|--[ Unconnected ]
                              +---------------------+
```

---

## 3. Physical Pinout Tables

### 3.1 Transmitter Connection Table
All buttons use the internal MCU pull-up resistors, eliminating the need for external pull-up resistors.

| CH570D Pin | Connection / Component | Active State | Notes |
|---|---|---|---|
| **PA0** | SWDIO (Programming Pin) | - | Reserved for SWD programming and debug |
| **PA1** | SWCLK (Programming Pin) | - | Reserved for SWD programming and debug |
| **PA2** | Forward Button | Low (0V) | Internal Pull-Up enabled |
| **PA3** | Stop Button | Low (0V) | Internal Pull-Up enabled (Halts all movement) |
| **PA4** | Status LED 1 | High (3V) | Low Speed (cumulative) / Pairing indicator (resistor 330Ω). Note: Independently mapped from receiver's PA4 switch input. |
| **PA5** | Backward Button | Low (0V) | Internal Pull-Up enabled |
| **PA6** | Left Button | Low (0V) | Internal Pull-Up enabled |
| **PA7** | Right Button | Low (0V) | Internal Pull-Up enabled |
| **PA8** | Status LED 2 | High (3V) | Medium Speed (cumulative) / Pairing indicator (resistor 330Ω) |
| **PA9** | Status LED 3 | High (3V) | High Speed (cumulative) / Pairing indicator (resistor 330Ω) |
| **PA10** | Speed Button | Low (0V) | Internal Pull-Up enabled |
| **PA11** | Pair Button | Low (0V) | Internal Pull-Up enabled |
| **VCC** | Battery Positive | - | 2.0V to 3.6V supply range |
| **GND** | Battery Negative | - | System Common Ground |

### 3.2 Receiver Connection Table
The H-bridge logic inputs are driven by the CH570D's PWM pins. Active-high inputs from switches require pull-down configurations (internal or external).

| CH570D Pin | Alt Function | Connection / Component | Action / Description |
|---|---|---|---|
| **PA0** | SWDIO | Programming Pin | Reserved for SWD programming and debug |
| **PA1** | SWCLK | Programming Pin | Reserved for SWD programming and debug |
| **PA2** | PWM | MX1508-B IN1 | Logic High/PWM -> Drive motor moves Forward |
| **PA3** | - | Unused | No Connection |
| **PA4** | GPIO Input | Accelerator Fwd Switch | Logic High (3.3V) when accelerator pedal pressed Forward. Note: Independently mapped from transmitter's PA4 LED output. |
| **PA5** | GPIO Input | Accelerator Rev Switch | Logic High (3.3V) when accelerator pedal pressed Backward |
| **PA6** | GPIO Input | ROCK Switch | Logic High (3.3V) when ROCK switch is engaged |
| **PA7** | PWM/GPIO | TC118SS IN1 | Logic High/PWM -> Steers Left |
| **PA8** | - | Unused | No Connection |
| **PA9** | - | Unused | No Connection |
| **PA10** | PWM/GPIO | TC118SS IN2 | Logic High/PWM -> Steers Right |
| **PA11** | PWM | MX1508-B IN2 | Logic High/PWM -> Drive motor moves Backward |
| **VCC** | 3.3V Output | LDO Regulator Out | Power supply for CH570D |
| **GND** | Ground | Ground Plane | Common ground for LDO, Driver, and MCU |

---

## 4. Electrical Considerations & Best Practices

### 4.1 Motor Noise Suppression (Critical for RF)
Brushed DC motors produce significant electromagnetic interference (EMI) due to brush sparking, which can desensitize the 2.4GHz receiver and cause packet drops or failsafe triggering.
- **Solution**: Solder a **0.1µF (100nF) ceramic capacitor** directly across the terminals of each motor.
- **Optional**: Connect a **0.01µF capacitor** from each terminal of the motor to the metal motor casing.

### 4.2 Power Decoupling
The 2.4GHz RF radio draws burst currents during transmission and reception.
- Place a **10µF tantalum or electrolytic capacitor** and a **100nF ceramic capacitor** as close as possible to the CH570D `VCC` and `GND` pins to stabilize the power rail.

### 4.3 H-Bridge Power Path
- Do **not** power the motors through the 3.3V LDO regulator.
- Connect the motor driver `V+` (Motor Supply) pin directly to the raw battery voltage (e.g., LiPo `VBAT`). Connect the driver `GND` directly to the battery negative terminal with thick traces.
