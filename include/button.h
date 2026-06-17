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

// Reset held/pressed status flags
void Button_ResetFlags(Button_t btn);

#endif // BUTTON_H
