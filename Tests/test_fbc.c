#include "ut_std_includes.h"
#include "unity.h"

#include "FCB_generator.h"
#include "events_to_upload.h"
#include "testing_stabs.h"

#include <string.h>

#define TEST_SECTOR_COUNT_1 1U
#define TEST_SECTOR_COUNT_4 4U
#define TEST_SECTOR_SIZE  4096U

static FCB_context_t g_ctx;

static bool stub_open_device(void)
{
    return true;
}

static bool stub_close_device(void)
{
    return true;
}

static bool stub_read_from_flash(uint8_t* data, uint32_t address, uint32_t size)
{
    return fake_flash_read(address, size, data);
}

static bool stub_write_to_flash(const uint8_t* data, uint32_t address, uint32_t size)
{
    return fake_flash_write(address, size, data);
}

static bool stub_erase_sector(uint32_t address, uint32_t size)
{
    return fake_flash_erase(address, size);
}

static void init_asel_context(void)
{
    memset(&g_ctx, 0, sizeof(g_ctx));

    g_ctx.storage_params.instance_type = FCB_INSTANCE_TYPE_ASEL;
    g_ctx.storage_params.intial_offset = 0U;
    g_ctx.storage_params.total_number_of_sectors = TEST_SECTOR_COUNT_4;
    g_ctx.storage_params.sector_size = TEST_SECTOR_SIZE;
    g_ctx.storage_params.p_header = NULL;

    g_ctx.callbacks.read_from_device = stub_read_from_flash;
    g_ctx.callbacks.write_to_device = stub_write_to_flash;
    g_ctx.callbacks.erase_sector_on_device = stub_erase_sector;

}

void setUp(void)
{
    init_asel_context();
}

void tearDown(void)
{

}
void test_dummy(void)
{
    TEST_ASSERT_TRUE(true);
}

void test_init_asel_success(void)
{
    bool res = FCB_init(&g_ctx);
    TEST_ASSERT_TRUE(res);
    TEST_ASSERT_TRUE(g_ctx.is_initialized);
    TEST_ASSERT_EQUAL_UINT32(0U, g_ctx.info.current_sector_idx);
    TEST_ASSERT_EQUAL_UINT8(0U, g_ctx.info.running_sector_counter);
    TEST_ASSERT_EQUAL_UINT32(TEST_SECTOR_SIZE - INFO_TOTAL_SIZE, g_ctx.info.payload_offset);
    TEST_ASSERT_EQUAL_UINT32(sizeof(FCB_ASEL_header_t), g_ctx.info.header_offset);
    for (uint32_t i = 0; i < ID_CACHE_SIZE; i++)
    {
        TEST_ASSERT_EQUAL_UINT8(0xFF, g_ctx.info.num_of_events_by_ID[i]);
    }
}


