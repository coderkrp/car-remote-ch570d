#include "CH57x_common.h"
#include "flash_store.h"
#include <string.h>

bool Flash_Init(void) {
    // CH570D Flash does not require special library initialization,
    // as it is memory-mapped for reads and uses standard ISP command interface for writes.
    return true;
}

void Flash_LoadCarConfig(CarConfig_t *config) {
    if (config == NULL) return;
    
    // Read directly from memory-mapped Flash address
    FLASH_ROM_READ(FLASH_STORE_ADDR, config, sizeof(CarConfig_t));
}

void Flash_SaveCarConfig(const CarConfig_t *config) {
    if (config == NULL) return;

    // Erase the 4KB flash block at Sector 60 before writing
    FLASH_ROM_ERASE(FLASH_STORE_ADDR, 4096);

    // Program the data block (must be double-word aligned, which is guaranteed by structure design)
    FLASH_ROM_WRITE(FLASH_STORE_ADDR, (void *)config, sizeof(CarConfig_t));
}

void Flash_LoadRemoteConfig(RemoteConfig_t *config) {
    if (config == NULL) return;
    
    // Read directly from memory-mapped Flash address
    FLASH_ROM_READ(FLASH_STORE_ADDR, config, sizeof(RemoteConfig_t));
}

void Flash_SaveRemoteConfig(const RemoteConfig_t *config) {
    if (config == NULL) return;

    // Erase the 4KB flash block at Sector 60 before writing
    FLASH_ROM_ERASE(FLASH_STORE_ADDR, 4096);

    // Program the data block (must be double-word aligned)
    FLASH_ROM_WRITE(FLASH_STORE_ADDR, (void *)config, sizeof(RemoteConfig_t));
}
