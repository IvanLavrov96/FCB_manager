#ifndef TESTING_STABS_H
#define TESTING_STABS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool fake_flash_init(uint32_t num_sectors, uint32_t sector_size);
void fake_flash_deinit(void);
uint32_t fake_flash_total_size(void);
uint32_t fake_flash_sector_size(void);
uint32_t fake_flash_num_sectors(void);
uint8_t* fake_flash_sector_ptr(uint32_t index);
bool fake_flash_read(uint32_t offset, uint32_t size, uint8_t* dst);
bool fake_flash_write(uint32_t offset, uint32_t size, const uint8_t* src);
bool fake_flash_erase(uint32_t offset, uint32_t size);

#endif /* TESTING_STABS_H */
