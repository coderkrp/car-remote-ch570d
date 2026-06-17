# Building and Flashing the CH570D Toy Car Controller Firmware

This guide explains how to set up the build environment, compile, and flash the firmware for the **Transmitter (Remote)** and **Receiver (Car)** using PlatformIO.

---

## 1. Prerequisites

1. **PlatformIO CLI or VS Code Extension**: Install VS Code and the official **PlatformIO IDE** extension, or install the PlatformIO Core CLI.
2. **Hardware Programmer**: A **WCH-LinkE** programmer/debugger is highly recommended for flashing via SWD (PA0/PA1 pins). Alternatively, a USB-to-UART module or direct USB ISP programming can be used via WCHISPTool.

---

## 2. Platform & Toolchain Setup

The project uses the community-maintained WCH RISC-V platform for PlatformIO. All dependencies, including the RISC-V GCC toolchain and OpenOCD package for WCH, are automatically downloaded by PlatformIO when compiling for the first time.

The `platformio.ini` file specifies:
- **Platform**: `https://github.com/Community-PIO-CH32V/platform-ch32v.git`
- **Board**: `genericCH570D`
- **Framework**: `noneos-sdk` (bare-metal WCH SDK)

---

## 3. Building the Firmware

Open a terminal in the project directory:

### Build Both Environments
```bash
pio run
```

### Build Transmitter Only
```bash
pio run -e transmitter
```

### Build Receiver Only
```bash
pio run -e receiver
```

Compiled binaries (`.elf`, `.bin`, `.hex`) will be located in the `.pio/build/<env>/` directories.

---

## 4. Flashing / Uploading the Firmware

### Option A: Using SWD (WCH-LinkE) - Recommended
Connect the WCH-LinkE programmer to the MCU's programming pins:
- **GND** <----> **GND**
- **SWDIO** <----> **PA0**
- **SWCLK** <----> **PA1**
- **3.3V** <----> **VCC** (Ensure correct voltage logic matches your MCU/LDO configuration)

Configure the upload protocol in `platformio.ini` by adding the following line to the target environment block:
```ini
upload_protocol = wch-link
```

Run the upload command:

#### Flash Transmitter
```bash
pio run -e transmitter -t upload
```

#### Flash Receiver
```bash
pio run -e receiver -t upload
```

### Option B: USB ISP (Bootloader)
WCH chips feature a built-in bootloader that can flash the device via USB.
1. Ground the bootloader entry pin if applicable, or power cycle while holding the bootloader pin low.
2. Connect the CH570D USB pins (if routed) to your PC.
3. Open **WCHISPTool** (Windows application provided by WCH).
4. Select the target MCU series (**CH57x**).
5. Load the compiled `.hex` or `.bin` file from `.pio/build/<env>/firmware.hex`.
6. Click **Download**.

---

## 5. Serial Monitoring
To monitor debug messages via the UART TX pin (if routed/broken out; note that PA9 is used for LED 3 on the transmitter and is unconnected on the receiver):
```bash
pio device monitor
```
