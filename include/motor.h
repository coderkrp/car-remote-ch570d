#ifndef MOTOR_H
#define MOTOR_H

#include <stdint.h>
#include <stdbool.h>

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

// Control flags bitmask
#define MOTOR_FLAG_REMOTE_STOP  (1 << 0)
#define MOTOR_FLAG_PEDAL_FWD    (1 << 1)
#define MOTOR_FLAG_PEDAL_REV    (1 << 2)
#define MOTOR_FLAG_ROCK_ENGAGED (1 << 3)

// Initialize Motor pins (PWM and GPIO outputs) on the car
void Motor_Init(void);

// Set motor directions and speeds based on steering, drive, and speed level inputs
void Motor_SetOutputs(SteerDir_t steering, DriveDir_t drive, SpeedLevel_t speed_lvl,
                      uint8_t control_flags);

// Force all outputs to STOP/Low immediately
void Motor_EmergencyStop(void);

// Update the rocking motion cycle state (called periodically, e.g., in main loop)
void Motor_UpdateRockCycle(void);

#endif // MOTOR_H
