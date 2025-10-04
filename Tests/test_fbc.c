#include "ut_std_includes.h"
#include "unity.h"

#include "FCB_generator.h"
#include "events_to_upload.h"
#include "testing_stabs.h"

#include <string.h>

#define TEST_SECTOR_COUNT 1U
#define TEST_SECTOR_SIZE  4096U
#define TEST_EVENT_COUNT  3U

static FCB_context_t g_ctx;

static bool stub_open_device(void)
{
    return fake_flash_init(TEST_SECTOR_COUNT, TEST_SECTOR_SIZE);
}

static bool stub_close_device(void)
{
    fake_flash_deinit();
    return true;
}

static bool stub_read_from_flash(uint8_t* data, uint32_t address, size_t size)
{
    return fake_flash_read(address, size, data);
}

static bool stub_write_to_flash(const uint8_t* data, uint32_t address, size_t size)
{
    return fake_flash_write(address, size, data);
}

static bool stub_erase_sector(uint32_t address, size_t size)
{
    return fake_flash_erase(address, size);
}

static void init_asel_context(void)
{
    memset(&g_ctx, 0, sizeof(g_ctx));

    g_ctx.storage_params.instance_type = FCB_INSTANCE_TYPE_ASEL;
    g_ctx.storage_params.intial_offset = 0U;
    g_ctx.storage_params.total_number_of_sectors = TEST_SECTOR_COUNT;
    g_ctx.storage_params.sector_size = TEST_SECTOR_SIZE;
    g_ctx.storage_params.p_header = NULL;

    g_ctx.callbacks.read_from_device = stub_read_from_flash;
    g_ctx.callbacks.write_to_device = stub_write_to_flash;
    g_ctx.callbacks.erase_sector_on_device = stub_erase_sector;
    g_ctx.callbacks.open_device = stub_open_device;
    g_ctx.callbacks.close_device = stub_close_device;

    TEST_ASSERT_TRUE(FCB_init(&g_ctx));

    g_ctx.info.header_offset = 0U;
    g_ctx.info.payload_offset = g_ctx.storage_params.sector_size - INFO_TOTAL_SIZE;
    memset(&g_ctx.info.num_of_events_by_ID[0], 0x00, sizeof(g_ctx.info.num_of_events_by_ID));
}

void setUp(void)
{
    init_asel_context();
}

void tearDown(void)
{
    if (g_ctx.callbacks.close_device != NULL)
    {
        g_ctx.callbacks.close_device();
    }
}
void test_dummy(void)
{
    TEST_ASSERT_TRUE(true);
}

void test_fill_three_events_and_dump_sector(void)
{
    uint32_t payload_offsets[TEST_EVENT_COUNT] = {0};

    for (size_t idx = 0; idx < TEST_EVENT_COUNT; ++idx)
    {
        const ASEL_Event* event = &events_to_upload[idx];
        TEST_ASSERT_LESS_OR_EQUAL_UINT8((uint8_t)(FCB_ASEL_EVENT_MAX - 1U), event->id);
        TEST_ASSERT_TRUE(FCB_write_ASEL_event(&g_ctx, event->id, event->size, event->payload));
        payload_offsets[idx] = g_ctx.info.payload_offset;
    }

    TEST_ASSERT_EQUAL_UINT16(TEST_EVENT_COUNT, g_ctx.info.num_of_events_sector);

    uint8_t dump_buffer[TEST_SECTOR_SIZE];
    memset(dump_buffer, 0, sizeof(dump_buffer));
    TEST_ASSERT_TRUE(FCB_dump_sector(&g_ctx, dump_buffer, sizeof(dump_buffer), g_ctx.info.current_sector));

    for (size_t idx = 0; idx < TEST_EVENT_COUNT; ++idx)
    {
        const ASEL_Event* event = &events_to_upload[idx];
        const uint32_t start = payload_offsets[idx];
        TEST_ASSERT_TRUE(start + event->size <= TEST_SECTOR_SIZE);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(event->payload, &dump_buffer[start], event->size);
    }
}


