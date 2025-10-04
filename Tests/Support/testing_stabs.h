#ifndef TESTING_STABS_H
#define TESTING_STABS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool fake_flash_init(size_t num_sectors, size_t sector_size);
void fake_flash_deinit(void);
size_t fake_flash_total_size(void);
size_t fake_flash_sector_size(void);
size_t fake_flash_num_sectors(void);
uint8_t* fake_flash_sector_ptr(size_t index);
bool fake_flash_read(uint32_t offset, size_t size, uint8_t* dst);
bool fake_flash_write(uint32_t offset, size_t size, const uint8_t* src);
bool fake_flash_erase(uint32_t offset, size_t size);

#endif /* TESTING_STABS_H */
