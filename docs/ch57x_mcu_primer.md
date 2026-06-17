# WCH CH57x series MCU Development Primer

This document serves as an implementation guide for developers transitioning to the WCH CH57x series (including CH570, CH571, CH572, and CH573) RISC-V microcontrollers using the `noneos-sdk`. It covers the hardware specifics, registers, and programming gotchas unique to this class of MCUs.

---

## 1. Safe Access Registers (WA / RWA)

### The Concept
To prevent accidental modification of critical system hardware (such as clock configurations, sleep settings, and physical layer biases), WCH places these registers under a **Safe Access** lock. 

To write to protected registers (prefixed as `WA` or `RWA` in datasheets, such as `R32_MISC_CTRL` or `R8_SAFE_ACCESS_SIG`), you must write signature keys in a precise two-step sequence to `R8_SAFE_ACCESS_SIG` (`0x57` followed by `0xA8`).

### The SDK Macro Gotcha
The WCH SDK provides two helper macros to manage this state:
* `sys_safe_access_enable()`
* `sys_safe_access_disable()`

> [!IMPORTANT]
> **Syntax Constraint**: In the WCH SDK, these macros are defined to expand into a single split `do { ... } while(0)` block.
> * `sys_safe_access_enable()` starts the `do { ...` block and disables interrupts.
> * `sys_safe_access_disable()` closes the `... } while(0)` block and restores interrupts.
>
> Therefore, **they MUST always be used in matched pairs within the same local scope**. Mismatched calls or wrapping only one in a conditional statement will cause compiler syntax errors due to unmatched curly braces.

#### Correct Usage:
```c
void configure_sys(void) {
    sys_safe_access_enable();
    // Modify WA/RWA registers here
    R32_MISC_CTRL = (R32_MISC_CTRL & (~(0x3f << 24))) | (0xe << 24);
    sys_safe_access_disable(); // compiler will complain if this is missing or in a different scope
}
```

* **Source reference**: Defined in the SDK system header [CH57x_sys.h L170-L182](file:///home/kaspar/.platformio/packages/framework-wch-noneos-sdk/Peripheral/ch572/inc/CH57x_sys.h#L170-L182).

---

## 2. GPIO Gotchas & Interrupts

### Reading Pins
Unlike most microcontrollers where pin read functions return a simple boolean `0` or `1`, the WCH SDK GPIO reads return a **bitmask** matching the pin number.

* API: `GPIOA_ReadPortPin(GPIO_Pin_X)`
* Returns: `0` (if pin is LOW) or `GPIO_Pin_X` (if pin is HIGH).

> [!WARNING]
> If you write `if (GPIOA_ReadPortPin(GPIO_Pin_4) == 1)`, this check will **fail** when the pin is HIGH because `GPIO_Pin_4` expands to `0x00000010` (16), not `1`.

#### Correct Way:
```c
bool is_pedal_pressed = (GPIOA_ReadPortPin(GPIO_Pin_4) != 0); // Always evaluate against 0
```

* **Source reference**: Defined in the GPIO header [CH57x_gpio.h](file:///home/kaspar/.platformio/packages/framework-wch-noneos-sdk/Peripheral/ch572/inc/CH57x_gpio.h) and register file [CH572SFR.h](file:///home/kaspar/.platformio/packages/framework-wch-noneos-sdk/Peripheral/ch572/inc/CH572SFR.h).

### Interrupt Management
Configuring edge-triggered pins and clearing flags must be done using specific helper APIs rather than writing directly to standard registers:

```c
// 1. Configure active-low buttons with internal pull-up
GPIOA_ModeCfg(GPIO_Pin_2, GPIO_ModeIN_PU);

// 2. Set edge-trigger mode
GPIOA_ITModeCfg(GPIO_Pin_2, GPIO_ITMode_FallEdge);

// 3. Clear pending interrupts (usually inside ISR or prior to sleep)
// Note: Accepts ORed pin masks
GPIOA_ClearITFlagBit(GPIO_Pin_2 | GPIO_Pin_3); 
```

* **Source reference**: Declared in [CH57x_gpio.h](file:///home/kaspar/.platformio/packages/framework-wch-noneos-sdk/Peripheral/ch572/inc/CH57x_gpio.h).

---

## 3. Power Management & Wakeup

The CH57x features aggressive low-power sleep modes. Staging sleep and wakeup involves the following peculiarities:

### Retention and Sleep Modes
* The core supports multiple standby levels. Standard sleep or shutdown modes retain the SRAM content so the application state isn't lost on wake.
* Wakeup is configured via `PWR_PeriphWakeUpCfg` using `RB_SLP_GPIO_WAKE` to trigger from GPIO pin interrupts.

### Stabilization Delay
Upon waking up, the MCU takes a few cycles for the internal clock trees and voltage regulator (LDO) to settle. 

* The third parameter of `PWR_PeriphWakeUpCfg(ENABLE, mode, delay)` defines the stabilization delay.
* You **must** use WCH's predefined delay constants, such as `Fsys_Delay_3584`. Other arbitrary integer settings will lead to clock glitching, causing the MCU to hang immediately upon waking.

#### Correct Wakeup Config:
```c
// Configure sleep: wake on GPIO edge interrupt, with a 3584-cycle PLL stabilization delay
PWR_PeriphWakeUpCfg(ENABLE, RB_SLP_GPIO_WAKE, Fsys_Delay_3584);
```

* **Source reference**: System power configuration registers and definitions are located in the SDK power control header [CH57x_pwr.h](file:///home/kaspar/.platformio/packages/framework-wch-noneos-sdk/Peripheral/ch572/inc/CH57x_pwr.h) and system configuration header [CH57x_sys.h](file:///home/kaspar/.platformio/packages/framework-wch-noneos-sdk/Peripheral/ch572/inc/CH57x_sys.h).

---

## 4. Proprietary 2.4 GHz RF Demodulator Calibration

When using the raw RF transceiver stack (`libCH57xRF.a` or `CH572rf.h`) for custom GFSK modes instead of standard BLE, the hardware requires undocumented registers configuration to maintain connection stability.

### 1. Analog Front-End Tuning (`R32_MISC_CTRL`)
The analog LNA/PA biases and internal signal routings are managed by bits `24:29` of `R32_MISC_CTRL`.
* You must configure this register under a Safe Access block during initialization:
```c
sys_safe_access_enable();
R32_MISC_CTRL = (R32_MISC_CTRL & (~(0x3f << 24))) | (0xe << 24);
sys_safe_access_disable();
```
* **Why**: Without this calibration, RF signal integrity drops drastically, resulting in a communication range of just a few centimeters.

### 2. Correlation Window (`PKT_DET_CFG3`)
The correlator synchronization window for incoming packet Access Addresses must be tuned to match the packet rate and sync address length.
* Macros write directly to address `0x4000C11C`.
* **Configurations**:
  * **2 Mbps Mode**: 
    * 4 or 5-byte Access Address: Set correlation window to **160** (`PKT_DET_CFG3(160)`).
    * 3-byte Access Address: Set correlation window to **128** (`PKT_DET_CFG3(128)`).
  * **1 Mbps Mode**:
    * 4 or 5-byte Access Address: Set correlation window to **156** (`PKT_DET_CFG3(156)`).
    * 3-byte Access Address: Set correlation window to **124** (`PKT_DET_CFG3(124)`).

### 3. Sensitivity Optimization (`PKT_DET_CFG4`)
The demodulator settings at address `0x4000C120` must be set to `0x78` (`PKT_DET_CFG4(0x78)`) to improve frequency offset tolerance and track signal drift.

* **Source reference**: Discovered in the official WCH EVT proprietary RF application examples:
  * [RF_extend.h L83-L84](https://github.com/openwch/ch570/blob/main/EVT/EXAM/RF/RF_Extend/APP/include/RF_extend.h#L83-L84) (macros definitions mapping to `0x4000C11C` and `0x4000C120`).
  * [RF_extend.c](https://github.com/openwch/ch570/blob/main/EVT/EXAM/RF/RF_Extend/APP/RF_extend.c) (safe access modifications of `R32_MISC_CTRL` and calls to `PKT_DET_CFG` inside `RFRole_Init`).

---

## 5. DMA Alignment Constraints

The WCH RF physical layer and full-speed USB engine use Direct Memory Access (DMA) to copy packets directly to/from RAM.

> [!CAUTION]
> **4-Byte Alignment Requirement**: Any buffer passed as a DMA target (such as `txDMA` or `rxDMA` in the RF structures) **MUST** be aligned on a 32-bit (4-byte) boundary.
>
> Failing to align these buffers will result in hardware misalignment traps, causing the radio engine to crash, corruption of neighboring variables, or silent packet drops.

#### Correct Buffer Declaration:
```c
// Force 4-byte alignment using compiler attributes
static uint8_t s_tx_buf[32] __attribute__((aligned(4)));
static uint8_t s_rx_buf[64] __attribute__((aligned(4)));
```

* **Source reference**: Layout definitions in physical layer driver header [CH572rf.h](file:///home/kaspar/Code/car_remote/include/CH572rf.h).

---

## 6. Interrupt Handler Setup

The WCH `noneos-sdk` relies on weak interrupt vector mappings. To route hardware events (like LLE RF or Baseband interrupts) correctly, you must override these weak handlers using the exact attributes defined by the toolchain:

* `__INTERRUPT`: Tells the GCC compiler to generate the correct interrupt entry/exit code (saving/restoring registers).
* `__HIGH_CODE`: Instructs the linker to place the handler code in **SRAM** rather than Flash. Because running code from SRAM is significantly faster than Flash, this is mandatory for high-frequency interrupts (like the 160 kHz software PWM timer or baseband radio handlers).

#### Correct ISR Declaration:
```c
__INTERRUPT
__HIGH_CODE
void LLE_IRQHandler(void) {
    LLE_LibIRQHandler(); // Call library internal handler
}
```

* **Source reference**: System configuration and framework weak interrupt declarations are found in the framework common header [CH57x_common.h](file:///home/kaspar/.platformio/packages/framework-wch-noneos-sdk/Peripheral/ch572/inc/CH57x_common.h).
