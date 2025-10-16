#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdbool.h>

#include "testing_stabs.h"

typedef struct {
    uint8_t  id;
    uint8_t  size;      // payload length (0..255)
    uint8_t* payload;   // malloc'ed SIZE bytes (NULL if size==0)
} ASEL_Event;

ASEL_Event* events = NULL;
uint32_t count = 0;

int parse_asel_events_from_file(const char* path,
                                ASEL_Event** out_events,
                                uint32_t* out_count)
{
    if (!path || !out_events || !out_count) return -1;
    *out_events = NULL;
    *out_count  = 0;

    FILE* f = fopen(path, "rb");
    if (!f) return -2;

    uint32_t cap = 8, n = 0;
    ASEL_Event* ev = (ASEL_Event*)malloc(cap * sizeof(*ev));
    if (!ev) { fclose(f); return -5; }

    for (;;) {
        int c_id = fgetc(f);
        if (c_id == EOF) {
            // EOF exactly at a record boundary → success
            if (feof(f)) break;
            // I/O error (rare)
            for (uint32_t i = 0; i < n; ++i) free(ev[i].payload);
            free(ev); fclose(f); return -3;
        }

        int c_sz = fgetc(f);
        if (c_sz == EOF) {
            // Truncated: we got an ID but no SIZE
            for (uint32_t i = 0; i < n; ++i) free(ev[i].payload);
            free(ev); fclose(f); return -3;
        }

        uint8_t id   = (uint8_t)c_id;
        uint8_t size = (uint8_t)c_sz;

        // Ensure capacity
        if (n == cap) {
            uint32_t new_cap = cap * 2;
            ASEL_Event* tmp = (ASEL_Event*)realloc(ev, new_cap * sizeof(*ev));
            if (!tmp) {
                for (uint32_t i = 0; i < n; ++i) free(ev[i].payload);
                free(ev); fclose(f); return -5;
            }
            ev = tmp; cap = new_cap;
        }

        // Read payload
        uint8_t* payload = NULL;
        if (size > 0) {
            payload = (uint8_t*)malloc(size);
            if (!payload) {
                for (uint32_t i = 0; i < n; ++i) free(ev[i].payload);
                free(ev); fclose(f); return -5;
            }
            uint32_t got = fread(payload, 1, size, f);
            if (got != (uint32_t)size) {
                free(payload);
                for (uint32_t i = 0; i < n; ++i) free(ev[i].payload);
                free(ev); fclose(f); return -4;  // truncated payload
            }
        }

        ev[n].id = id;
        ev[n].size = size;
        ev[n].payload = payload;
        n++;
    }

    fclose(f);
    *out_events = ev;
    *out_count = n;
    return 0;
}


// void load_events_to_ram()
// {
//     int rc = parse_asel_events_from_file("events_to_upload.bin", &events, &count);
//     if (rc != 0) {
//         ASSERT_FAIL();
//     }
//       rc = send_asel_events(events, count, /*stop_on_error=*/1);

// }

static uint8_t  *g_mem        = NULL;  // contiguous fake flash
static uint8_t **g_sector     = NULL;  // sector pointers
static uint32_t    g_num_sectors = 0;
static uint32_t    g_sector_size = 0;
static uint32_t    g_total_size  = 0;


// static volatile uint8_t g_assert_flags[UT_ASSERT_COUNT] = {0};
// static inline void ut_flag_raise(ut_assert_id_t id) { g_assert_flags[id] = 1; }

// void ut_assert_reset_all(void) {
//     for (int i = 0; i < (int)UT_ASSERT_COUNT; ++i) g_assert_flags[i] = 0;
// }

// bool ut_assert_raised_id(ut_assert_id_t id) {
//     return (id >= 0 && id < UT_ASSERT_COUNT) ? (g_assert_flags[id] != 0) : false;
// }

// /* ---- Strong (non-weak) overrides ----
//    These will replace the weak defaults you placed near the macros. */

// void ut_on_assert_fail(bool condition) {
//     (void)condition;                 // ASSERT_FAIL() always triggers this
//     ut_flag_raise(UT_ASSERT_FAIL);
// }

// void ut_assert_true(bool condition) {
//     if (!condition) ut_flag_raise(UT_ASSERT_TRUE);
// }

// void ut_assert_false(bool condition) {
//     if ( condition) ut_flag_raise(UT_ASSERT_FALSE);
// }

// void ut_assert_equal(int expected, int actual) {
//     if (expected != actual) ut_flag_raise(UT_ASSERT_EQUAL);
// }

// void ut_assert_not_null(const void *ptr) {
//     if (ptr == NULL) ut_flag_raise(UT_ASSERT_NOT_NULL);
// }

// void ut_assert_null(const void *ptr) {
//     if (ptr != NULL) ut_flag_raise(UT_ASSERT_NULL);
// }


static inline bool is_inited(void) {
    return (g_mem != NULL) && (g_sector != NULL) &&
           (g_num_sectors > 0) && (g_sector_size > 0);
}

static inline bool range_ok(uint32_t offset, uint32_t size) {
    if (!is_inited()) return false;
    // Prevent overflow in offset + size
    if (size > g_total_size) return false;
    if ((uint64_t)offset + (uint64_t)size > (uint64_t)g_total_size) return false;
    return true;
}


bool fake_flash_init(uint32_t num_sectors, uint32_t sector_size)
{
    if (num_sectors == 0 || sector_size == 0) return false;
    if (is_inited()) return false; // already inited; call deinit first

    // Compute total and check overflow
    uint64_t total64 = (uint64_t)num_sectors * (uint64_t)sector_size;
    if (total64 > SIZE_MAX) return false; // too big for this platform
    g_total_size  = (uint32_t)total64;
    g_num_sectors = num_sectors;
    g_sector_size = sector_size;

    g_mem = (uint8_t*)malloc(g_total_size);
    if (!g_mem) { g_total_size = g_num_sectors = g_sector_size = 0; return false; }
    memset(g_mem, 0xFF, g_total_size);

    g_sector = (uint8_t**)malloc(g_num_sectors * sizeof(uint8_t*));
    if (!g_sector) {
        free(g_mem); g_mem=NULL;
        g_total_size = g_num_sectors = g_sector_size = 0;
        return false;
    }
    for (uint32_t i = 0; i < g_num_sectors; ++i) {
        g_sector[i] = g_mem + i * g_sector_size;
    }
    return true;
}

/** Free all allocations and reset state. */
void fake_flash_deinit(void)
{
    if (g_sector) { free(g_sector); g_sector = NULL; }
    if (g_mem)    { free(g_mem);    g_mem    = NULL; }
    g_num_sectors = 0;
    g_sector_size = 0;
    g_total_size  = 0;
}

/** Optional helpers for tests */
uint32_t fake_flash_total_size(void)     { return g_total_size; }
uint32_t fake_flash_sector_size(void)    { return g_sector_size; }
uint32_t fake_flash_num_sectors(void)    { return g_num_sectors; }
uint8_t* fake_flash_sector_ptr(uint32_t i)
{
    if (!is_inited() || i >= g_num_sectors) return NULL;
    return g_sector[i];
}

/**
 * Read from fake flash into dst.
 * Returns true on success; false if out of range or not initialized.
 */
bool fake_flash_read(uint32_t offset, uint32_t size, uint8_t* dst)
{
    if (!is_inited() || dst == NULL) return false;
    if (!range_ok(offset, size))     return false;

    memcpy(dst, g_mem + offset, size);
    return true;
}

/**
 * Write to fake flash from src.
 * This implementation allows arbitrary writes (no 1->0 rule).
 * Returns true on success; false if out of range or not initialized.
 */
bool fake_flash_write(uint32_t offset, uint32_t size, const uint8_t* src)
{
    if (!is_inited() || src == NULL) return false;
    if (!range_ok(offset, size))     return false;

    memcpy(g_mem + offset, src, size);
    return true;
}

/**
 * Erase a region.
 * - Requires offset and size to be multiples of sector size.
 * - Requires range to be within total size.
 * - Sets the region to 0xFF.
 * Returns true on success.
 */
bool fake_flash_erase(uint32_t offset, uint32_t size)
{
    if (!is_inited()) return false;
    if (g_sector_size == 0) return false;

    // Alignment checks
    if ((offset % g_sector_size) != 0) return false;
    if ((size   % g_sector_size) != 0) return false;

    if (!range_ok(offset, size)) return false;

    memset(g_mem + offset, 0xFF, size);
    return true;
}

void fake_flash_erase_all()
{
    memset(g_mem, 0xFF, g_total_size);
}
