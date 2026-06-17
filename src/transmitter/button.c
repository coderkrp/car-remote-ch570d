#include "CH57x_common.h"
#include "button.h"

// Maps Button_t enumeration to the physical GPIO pins on the transmitter
static const uint32_t s_btn_pins[BTN_COUNT] = {
    [BTN_FORWARD]  = GPIO_Pin_2,
    [BTN_BACKWARD] = GPIO_Pin_5,
    [BTN_LEFT]     = GPIO_Pin_6,
    [BTN_RIGHT]    = GPIO_Pin_7,
    [BTN_SPEED]    = GPIO_Pin_10,
    [BTN_PAIR]     = GPIO_Pin_11,
    [BTN_STOP]     = GPIO_Pin_3
};

// State tracking variables
static ButtonState_t s_btn_states[BTN_COUNT] = { BTN_STATE_RELEASED };
static uint8_t s_debounce_counters[BTN_COUNT] = { 0 };
static uint16_t s_hold_counters[BTN_COUNT] = { 0 };

#define DEBOUNCE_THRESHOLD  4 // 4 samples * 5 ms = 20 ms debounce time
#define HOLD_THRESHOLD_TICKS (BTN_HOLD_TIME_MS / 5) // 3000 ms / 5 ms = 600 ticks

void Button_Init(void) {
    // Enable internal pull-ups for all button pins (active-low switches)
    uint32_t all_pins = 0;
    for (int i = 0; i < BTN_COUNT; i++) {
        all_pins |= s_btn_pins[i];
    }
    GPIOA_ModeCfg(all_pins, GPIO_ModeIN_PU);

    // Initialize states
    for (int i = 0; i < BTN_COUNT; i++) {
        s_btn_states[i] = BTN_STATE_RELEASED;
        s_debounce_counters[i] = 0;
        s_hold_counters[i] = 0;
    }
}

void Button_Process(void) {
    for (int i = 0; i < BTN_COUNT; i++) {
        // Read input pin. Low (0) means pressed, High (1) means released.
        bool physical_pressed = !(GPIOA_ReadPortPin(s_btn_pins[i]));

        if (physical_pressed) {
            // Button is pressed
            if (s_debounce_counters[i] < DEBOUNCE_THRESHOLD) {
                s_debounce_counters[i]++;
            } else {
                // Debounce threshold reached, confirm pressed state
                if (s_btn_states[i] == BTN_STATE_RELEASED) {
                    s_btn_states[i] = BTN_STATE_PRESSED;
                    s_hold_counters[i] = 0;
                } else if (s_btn_states[i] == BTN_STATE_PRESSED) {
                    // Track hold duration
                    if (s_hold_counters[i] < HOLD_THRESHOLD_TICKS) {
                        s_hold_counters[i]++;
                        if (s_hold_counters[i] >= HOLD_THRESHOLD_TICKS) {
                            s_btn_states[i] = BTN_STATE_HELD;
                        }
                    }
                }
            }
        } else {
            // Button is released
            if (s_debounce_counters[i] > 0) {
                s_debounce_counters[i]--;
            } else {
                // Debounce threshold reached, confirm released state
                s_btn_states[i] = BTN_STATE_RELEASED;
                s_hold_counters[i] = 0;
            }
        }
    }
}

ButtonState_t Button_GetState(Button_t btn) {
    if (btn < BTN_COUNT) {
        return s_btn_states[btn];
    }
    return BTN_STATE_RELEASED;
}

void Button_ResetFlags(Button_t btn) {
    if (btn < BTN_COUNT) {
        s_hold_counters[btn] = 0;
        // If it was HELD, reset back to PRESSED or RELEASED based on current debounce
        if (s_btn_states[btn] == BTN_STATE_HELD) {
            s_btn_states[btn] = BTN_STATE_PRESSED;
        }
    }
}
