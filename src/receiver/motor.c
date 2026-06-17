#include "CH57x_common.h"
#include "motor.h"

// Volatile state variables accessed by both main loop and timer interrupt
static volatile DriveDir_t g_drive_dir = DRIVE_STOP;
static volatile uint8_t g_drive_duty_cycle_steps = 0; // 0 to 10
static volatile uint32_t g_kickstart_ticks = 0;       // Decrements at 160 kHz
volatile uint32_t g_ms_ticks = 0;              // Tracks system time in ms

// Rock mode state
static DriveDir_t g_rock_dir = DRIVE_FORWARD;
static uint32_t g_last_rock_switch_ms = 0;

void Motor_Init(void) {
    // 1. Configure GPIO Pin modes
    // PA2: Hardware PWM (Drive Forward)
    GPIOA_ModeCfg(GPIO_Pin_2, GPIO_ModeOut_PP_5mA);
    
    // PA7 (Steer Left) and PA10 (Steer Right): Standard GPIO push-pull
    GPIOA_ModeCfg(GPIO_Pin_7, GPIO_ModeOut_PP_5mA);
    GPIOA_ModeCfg(GPIO_Pin_10, GPIO_ModeOut_PP_5mA);
    
    // PA11 (Drive Backward): Standard GPIO push-pull (Software PWM driven)
    GPIOA_ModeCfg(GPIO_Pin_11, GPIO_ModeOut_PP_5mA);

    // 2. Set all outputs to initial Low state
    GPIOA_ResetBits(GPIO_Pin_2 | GPIO_Pin_7 | GPIO_Pin_10 | GPIO_Pin_11);

    // 3. Configure Hardware PWM for CH_PWM2 (PA2)
    // Clock prescaler = 15. For 60MHz SysClock: 60MHz / 15 = 4MHz PWM clock.
    // Cycle = 256. Frequency = 4MHz / 256 = 15.625 kHz (near-ultrasonic).
    PWMX_CLKCfg(15);
    PWMX_CycleCfg(PWMX_Cycle_256);
    PWMX_ACTOUT(CH_PWM2, 0, Low_Level, DISABLE);

    // 4. Configure Timer (TMR) for Software PWM on PA11
    // Runs at 160 kHz to provide 10 duty cycle steps at 16 kHz software PWM frequency.
    TMR_TimerInit(GetSysClock() / 160000);
    TMR_ITCfg(ENABLE, TMR_IT_CYC_END);
    PFIC_EnableIRQ(TMR_IRQn);
}

void Motor_SetOutputs(SteerDir_t steering, DriveDir_t drive, SpeedLevel_t speed_lvl,
                      uint8_t control_flags) {
    
    // 1. Resolve driving command and priority
    DriveDir_t target_drive = DRIVE_STOP;
    SpeedLevel_t target_speed = speed_lvl;
    
    if (control_flags & MOTOR_FLAG_REMOTE_STOP) {
        // Emergency Stop override
        target_drive = DRIVE_STOP;
    } else if (drive != DRIVE_STOP) {
        // Remote driving overrides accelerator pedal & rock switch
        target_drive = drive;
    } else if (control_flags & MOTOR_FLAG_ROCK_ENGAGED) {
        // Rocking mode active (alternates Low speed forward/backward)
        target_drive = g_rock_dir;
        target_speed = SPEED_LOW;
    } else if (control_flags & MOTOR_FLAG_PEDAL_FWD) {
        // Accelerator Pedal Forward
        target_drive = DRIVE_FORWARD;
    } else if (control_flags & MOTOR_FLAG_PEDAL_REV) {
        // Accelerator Pedal Backward
        target_drive = DRIVE_REVERSE;
    }

    // 2. Trigger Kickstart Pulse on transition from Stop to Motion
    if (g_drive_dir == DRIVE_STOP && target_drive != DRIVE_STOP) {
        // Kickstart pulse of 20 ms (20 * 160 ticks/ms = 3200 ticks at 160 kHz)
        g_kickstart_ticks = 3200;
    }

    // Update current drive direction
    g_drive_dir = target_drive;

    // 3. Set Duty Cycle Steps and Hardware PWM value
    uint8_t sw_steps = 0;
    uint16_t hw_val = 0;
    
    switch (target_speed) {
        case SPEED_LOW:
            sw_steps = 4;   // 40% duty cycle
            hw_val = 102;   // 256 * 0.40
            break;
        case SPEED_MEDIUM:
            sw_steps = 8;   // 80% duty cycle (mapped close to 75% requirements)
            hw_val = 192;   // 256 * 0.75
            break;
        case SPEED_HIGH:
            sw_steps = 10;  // 100% duty cycle
            hw_val = 255;   // 255 max for uint8_t
            break;
        default:
            break;
    }
    
    g_drive_duty_cycle_steps = sw_steps;

    // 4. Write output to Forward (PA2) and Backward (PA11)
    if (g_drive_dir == DRIVE_FORWARD) {
        // Disable backward software PWM pin
        // Forward Hardware PWM is managed dynamically in TMR handler during kickstart,
        // or set directly here if kickstart is done or inactive.
        if (g_kickstart_ticks == 0) {
            PWMX_ACTOUT(CH_PWM2, hw_val, Low_Level, ENABLE);
        }
    } else if (g_drive_dir == DRIVE_REVERSE) {
        // Disable forward Hardware PWM
        PWMX_ACTOUT(CH_PWM2, 0, Low_Level, DISABLE);
        // Backward Software PWM pin state is managed dynamically in TMR interrupt handler
    } else {
        // Stop
        PWMX_ACTOUT(CH_PWM2, 0, Low_Level, DISABLE);
    }

    // 5. Write steering outputs to PA7 (Left) and PA10 (Right)
    if (control_flags & MOTOR_FLAG_REMOTE_STOP) {
        GPIOA_ResetBits(GPIO_Pin_7 | GPIO_Pin_10);
    } else {
        switch (steering) {
            case STEER_LEFT:
                GPIOA_SetBits(GPIO_Pin_7);
                GPIOA_ResetBits(GPIO_Pin_10);
                break;
            case STEER_RIGHT:
                GPIOA_ResetBits(GPIO_Pin_7);
                GPIOA_SetBits(GPIO_Pin_10);
                break;
            case STEER_CENTER:
            default:
                GPIOA_ResetBits(GPIO_Pin_7 | GPIO_Pin_10);
                break;
        }
    }
}

void Motor_EmergencyStop(void) {
    g_drive_dir = DRIVE_STOP;
    g_drive_duty_cycle_steps = 0;
    g_kickstart_ticks = 0;
    PWMX_ACTOUT(CH_PWM2, 0, Low_Level, DISABLE);
    GPIOA_ResetBits(GPIO_Pin_7 | GPIO_Pin_10 | GPIO_Pin_11);
}

void Motor_UpdateRockCycle(void) {
    if (g_last_rock_switch_ms == 0) {
        g_last_rock_switch_ms = g_ms_ticks;
    }
    
    if (g_ms_ticks - g_last_rock_switch_ms >= 1000) {
        g_last_rock_switch_ms = g_ms_ticks;
        g_rock_dir = (g_rock_dir == DRIVE_FORWARD) ? DRIVE_REVERSE : DRIVE_FORWARD;
    }
}

// 160 kHz timer interrupt handler for Software PWM and ms timing tick
__INTERRUPT
__HIGH_CODE
void TMR_IRQHandler(void) {
    if (TMR_GetITFlag(TMR_IT_CYC_END)) {
        TMR_ClearITFlag(TMR_IT_CYC_END);

        // 1. Maintain millisecond timing tick
        static uint16_t ms_prescaler = 0;
        ms_prescaler++;
        if (ms_prescaler >= 160) {
            ms_prescaler = 0;
            g_ms_ticks++;
        }

        // 2. Decrement kickstart ticks
        bool in_kickstart = false;
        if (g_kickstart_ticks > 0) {
            g_kickstart_ticks--;
            in_kickstart = true;
        }

        // 3. Software PWM counter (0 to 9)
        static uint8_t sw_pwm_counter = 0;
        sw_pwm_counter = (sw_pwm_counter + 1) % 10;

        // 4. Output generation with kickstart override
        if (in_kickstart) {
            if (g_drive_dir == DRIVE_FORWARD) {
                // Force 100% duty cycle on hardware PWM
                PWMX_ACTOUT(CH_PWM2, 255, Low_Level, ENABLE);
                GPIOA_ResetBits(GPIO_Pin_11);
            } else if (g_drive_dir == DRIVE_REVERSE) {
                // Force 100% duty cycle (always High) on software PWM pin PA11
                GPIOA_SetBits(GPIO_Pin_11);
                PWMX_ACTOUT(CH_PWM2, 0, Low_Level, DISABLE);
            } else {
                GPIOA_ResetBits(GPIO_Pin_11);
            }
        } else {
            // Normal software PWM duty cycle execution
            if (g_drive_dir == DRIVE_REVERSE) {
                if (sw_pwm_counter < g_drive_duty_cycle_steps) {
                    GPIOA_SetBits(GPIO_Pin_11);
                } else {
                    GPIOA_ResetBits(GPIO_Pin_11);
                }
            } else {
                // Pin is kept Low if not driving in reverse
                GPIOA_ResetBits(GPIO_Pin_11);
            }
        }
    }
}
