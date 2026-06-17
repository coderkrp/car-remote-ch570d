#ifndef FLASH_STORE_H
#define FLASH_STORE_H

#include <stdint.h>
#include <stdbool.h>

// User-writable Data Flash address corresponding to Sector 60
#define FLASH_STORE_ADDR  0x0003C000

typedef struct {
    uint32_t paired_remote_id;
    uint8_t communication_channel;
    uint8_t is_paired;     // 0xA5 = Paired, other = Unpaired
    uint8_t padding[2];    // Pad to 8 bytes for double-word (4-byte) alignment
} CarConfig_t;

typedef struct {
    uint32_t my_id;
    uint8_t communication_channel;
    uint8_t selected_speed_level;
    uint8_t padding[2];    // Pad to 8 bytes for double-word (4-byte) alignment
} RemoteConfig_t;

// Initialize Flash/EEPROM emulation library (shared across both roles)
bool Flash_Init(void);

// Load settings into car configuration struct
void Flash_LoadCarConfig(CarConfig_t *config);

// Write active settings back to flash (erases sector first)
void Flash_SaveCarConfig(const CarConfig_t *config);

// Load settings into remote configuration struct
void Flash_LoadRemoteConfig(RemoteConfig_t *config);

// Write active settings back to flash (erases sector first)
void Flash_SaveRemoteConfig(const RemoteConfig_t *config);

#endif // FLASH_STORE_H
