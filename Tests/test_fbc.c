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

static uint32_t g_event_write_index = 0;

static void reset_flash_and_context(void)
{
    fake_flash_deinit();
    TEST_ASSERT_TRUE(fake_flash_init(TEST_SECTOR_COUNT_4, TEST_SECTOR_SIZE));
    fake_flash_erase_all();
    init_asel_context();
    g_event_write_index = 0;
    TEST_ASSERT_TRUE(FCB_init(&g_ctx));
}

static const ASEL_Event* write_next_event_from_dataset(void)
{
    const ASEL_Event* ev =
        &events_to_upload_unsorted[g_event_write_index % events_to_upload_unsorted_count];
    TEST_ASSERT_TRUE(FCB_write_ASEL_event(&g_ctx, ev->id, ev->size, ev->payload));
    g_event_write_index++;
    return ev;
}

static const ASEL_Event* write_until_closures(uint32_t closures_target)
{
    uint32_t closures = 0;
    uint8_t prev_counter = g_ctx.info.running_sector_counter;
    const ASEL_Event* last_event = NULL;
    while (closures < closures_target)
    {
        last_event = write_next_event_from_dataset();
        uint8_t curr = g_ctx.info.running_sector_counter;
        uint8_t diff = (uint8_t)(curr - prev_counter);
        if (diff != 0)
        {
            closures += diff;
            prev_counter = curr;
        }
    }
    return last_event;
}

static void init_restore_context(FCB_context_t* ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->storage_params = g_ctx.storage_params;
    ctx->callbacks = g_ctx.callbacks;
}

void setUp(void)
{
    //ut_assert_reset_all();
}

void tearDown(void)
{

}

void test_dummy(void)
{
    TEST_ASSERT_TRUE(true);
}

// void test_init_asel_failes_with_assert_on_null(void)
// {
//     bool res;
//     res = FCB_init(NULL);
//     TEST_ASSERT_FALSE(res);

// }

void test_init_asel_fails_on_invalid_params_with_every_possible_parameter(void)
{
    init_asel_context();

    /* Force invalid configuration: insufficient sector count */
    g_ctx.storage_params.total_number_of_sectors = 0U;

    bool res = FCB_init(&g_ctx);

    TEST_ASSERT_FALSE(res);
    TEST_ASSERT_FALSE(g_ctx.is_initialized);
}



void test_init_asel_restore_empty_success(void)
{
    // offsets after init are 0
}

void test_init_asel_restore_5_events_in_one_sector_success(void)
{
    // only one sector is written other empty, metadata is as expected
}

void test_init_asel_restore_one_full_sector_success(void)
{
    // only one sector is written, following sector is opened, metadata is as expected

}

void test_init_asel_restore_one_full_and_one_with_5_events_sector_success(void)
{
    // 1 sector is closed, next sectors is written and opened, metadata is as expected. data is as expected

}

void test_init_asel_restore_all_sectors_are_full_success(void)
{
     // all sector are fully written and closed, offsets points to the 0 sector which will be erased on the next writing
}

void test_init_asel_restore_sectors_overlaps_one_is_opened_success(void)
{
     // all sector are fully written, sector 2 is opened and has an index of 6 (total 4 sectors), metadata is as expected
}

void test_init_asel_restore_sectors_overlaps_all_closed_success(void)
{
      // all sector are fully written, sector 2 is closed and has an index of 6 (total 4 sectors), metadata is as expected
}

void test_init_asel_restore_sectors_overlaps_all_closed_with_wrap_success(void)
{
     // all sector are fully written, sector 0 idx is 254, sector 1 index in info is 255, sector 2 is 0, sector 3 is 1, 4 is 253,
     //sector 3 is closed, all the metadata is as expected: latest sector is 3, oldest is 4
}

void test_init_asel_restore_sectors_overlaps_one_is_opened_with_wrap_success(void)
{
    //same as above but sector 3 is opened
}


void test_write_5_events_to_empty_memory_success(void)
{
    /* Arrange */
    reset_flash_and_context();

    static const ASEL_Event sample_events[5] = {
        { FCB_ASEL_EVENT_TEST_EVENT,       100, payload_test_event_283 },
        { FCB_ASEL_EVENT_CURRENT_SENSE,     15, payload_current_sense_247 },
        { FCB_ASEL_EVENT_HUMIDITY,          44, payload_humidity_057 },
        { FCB_ASEL_EVENT_HUMIDITY,          44, payload_humidity_196 },
        { FCB_ASEL_EVENT_CURRENT_SENSE,     15, payload_current_sense_287 },
    };

    /* Act */
    for (size_t i = 0; i < 5; ++i)
    {
        const ASEL_Event* ev = &sample_events[i];
        TEST_ASSERT_TRUE(FCB_write_ASEL_event(&g_ctx, ev->id, ev->size, ev->payload));
    }

    /* Assert */
    TEST_ASSERT_TRUE(g_ctx.is_initialized);
    TEST_ASSERT_EQUAL_UINT16(5, g_ctx.info.num_of_events_in_sector);
    TEST_ASSERT_EQUAL_UINT32(5 * sizeof(FCB_ASEL_header_t), g_ctx.info.header_offset);

    uint32_t expected_payload_offset = g_ctx.storage_params.sector_size - INFO_TOTAL_SIZE;
    for (size_t i = 0; i < 5; ++i)
    {
        expected_payload_offset -= sample_events[i].size;
    }
    TEST_ASSERT_EQUAL_UINT32(expected_payload_offset, g_ctx.info.payload_offset);
}

void test_write_jump_to_new_sector_success(void)
{
    /* Arrange */
    reset_flash_and_context();

    const uint32_t initial_sector = g_ctx.info.current_sector_idx;
    bool sector_rotated = false;
    uint32_t writes = 0U;
    const ASEL_Event* rotated_event = NULL;

    /* Act: keep writing events until sector rotation occurs */
    while (!sector_rotated)
    {
        rotated_event = write_next_event_from_dataset();
        ++writes;

        if (g_ctx.info.current_sector_idx != initial_sector)
        {
            sector_rotated = true;
            break;
        }

        TEST_ASSERT_LESS_THAN_UINT32_MESSAGE(events_to_upload_unsorted_count * 10U, writes,
                                             "Exceeded expected writes without sector rotation");
    }

    /* Assert rotation happened */
    TEST_ASSERT_TRUE_MESSAGE(sector_rotated, "Sector did not rotate after exhausting capacity");
    TEST_ASSERT_NOT_NULL(rotated_event);

    /* New sector state */
    TEST_ASSERT_EQUAL_UINT32((initial_sector + 1U) % g_ctx.storage_params.total_number_of_sectors,
                             g_ctx.info.current_sector_idx);
    TEST_ASSERT_EQUAL_UINT16(1, g_ctx.info.num_of_events_in_sector);
    TEST_ASSERT_EQUAL_UINT32(sizeof(FCB_ASEL_header_t), g_ctx.info.header_offset);
    TEST_ASSERT_EQUAL_UINT32(g_ctx.storage_params.sector_size - INFO_TOTAL_SIZE - rotated_event->size,
                             g_ctx.info.payload_offset);
    TEST_ASSERT_EQUAL_UINT8(initial_sector, g_ctx.info.oldest_sector_idx);
    TEST_ASSERT_EQUAL_UINT8(1U, g_ctx.info.running_sector_counter);

    /* Closed sector footer validation */
    FCB_info_sector_footer_t footer = {0};
    uint32_t closed_sector_addr =
        g_ctx.storage_params.intial_offset + (initial_sector * g_ctx.storage_params.sector_size);
    uint32_t footer_addr = closed_sector_addr + g_ctx.storage_params.sector_size - INFO_TOTAL_SIZE;
    TEST_ASSERT_TRUE(g_ctx.callbacks.read_from_device((uint8_t*)&footer, footer_addr, INFO_TOTAL_SIZE));
    TEST_ASSERT_EQUAL_UINT8(FCB_CONTROL_BYTE_CLOSED, footer.control_byte);
    TEST_ASSERT_EQUAL_UINT8(initial_sector, footer.sector_idx);
    TEST_ASSERT_NOT_EQUAL(0U, footer.num_events);
}


void test_write_overlap_to_the_0_sector_success(void)
{
    reset_flash_and_context();

    const uint8_t total_sectors = g_ctx.storage_params.total_number_of_sectors;
    const uint32_t initial_sector = g_ctx.info.current_sector_idx;

    const ASEL_Event* last_event = write_until_closures(total_sectors);

    TEST_ASSERT_NOT_NULL(last_event);
    TEST_ASSERT_EQUAL_UINT32(initial_sector, g_ctx.info.current_sector_idx);
    TEST_ASSERT_EQUAL_UINT16(1, g_ctx.info.num_of_events_in_sector);
    TEST_ASSERT_EQUAL_UINT32(sizeof(FCB_ASEL_header_t), g_ctx.info.header_offset);
    TEST_ASSERT_EQUAL_UINT32(g_ctx.storage_params.sector_size - INFO_TOTAL_SIZE - last_event->size,
                             g_ctx.info.payload_offset);
    TEST_ASSERT_EQUAL_UINT8((initial_sector + 1U) % total_sectors, g_ctx.info.oldest_sector_idx);
    TEST_ASSERT_EQUAL_UINT8(total_sectors, g_ctx.info.running_sector_counter);

    FCB_ASEL_header_t header;
    uint32_t sector_addr = g_ctx.storage_params.intial_offset +
                           (g_ctx.info.current_sector_idx * g_ctx.storage_params.sector_size);
    TEST_ASSERT_TRUE(g_ctx.callbacks.read_from_device((uint8_t*)&header, sector_addr, sizeof(header)));
    TEST_ASSERT_EQUAL_UINT8(last_event->id, header.ID);
    TEST_ASSERT_EQUAL_UINT32(last_event->size, header.size);
}

void test_write_asel_sectors_overlaps_one_is_opened_success(void)
{
    reset_flash_and_context();

    const uint8_t total_sectors = g_ctx.storage_params.total_number_of_sectors;
    const ASEL_Event* last_closed_event = write_until_closures(total_sectors);
    TEST_ASSERT_NOT_NULL(last_closed_event);
    const ASEL_Event* final_event = write_until_closures(2U);
    TEST_ASSERT_NOT_NULL(final_event);

    FCB_info_t expected_info = g_ctx.info;

    FCB_context_t restored;
    init_restore_context(&restored);
    TEST_ASSERT_TRUE(FCB_init(&restored));
    TEST_ASSERT_TRUE(restored.is_initialized);

    printf("expected: curr=%u oldest=%u header=%u payload=%u events=%u running=%u\n",
           (unsigned)expected_info.current_sector_idx,
           (unsigned)expected_info.oldest_sector_idx,
           (unsigned)expected_info.header_offset,
           (unsigned)expected_info.payload_offset,
           (unsigned)expected_info.num_of_events_in_sector,
           (unsigned)expected_info.running_sector_counter);
    printf("restored: curr=%u oldest=%u header=%u payload=%u events=%u running=%u\n",
           (unsigned)restored.info.current_sector_idx,
           (unsigned)restored.info.oldest_sector_idx,
           (unsigned)restored.info.header_offset,
           (unsigned)restored.info.payload_offset,
           (unsigned)restored.info.num_of_events_in_sector,
           (unsigned)restored.info.running_sector_counter);
    printf("expected cache[0]=0x%02X restored cache[0]=0x%02X\n",
           (unsigned)expected_info.num_of_events_by_ID[0],
           (unsigned)restored.info.num_of_events_by_ID[0]);
    printf("expected table[0].num=%u restored num=%u\n",
           (unsigned)expected_info.asel_event_table[0].num_of_events,
           (unsigned)restored.info.asel_event_table[0].num_of_events);
    for (uint32_t id = 0; id < FCB_ASEL_EVENT_MAX; ++id)
    {
        printf("ID%u expected=%u restored=%u\n",
               (unsigned)id,
               (unsigned)expected_info.asel_event_table[id].num_of_events,
               (unsigned)restored.info.asel_event_table[id].num_of_events);
    }
    {
        uint8_t dump[128];
        uint32_t sector_addr = g_ctx.storage_params.intial_offset +
                               (expected_info.current_sector_idx * g_ctx.storage_params.sector_size);
        TEST_ASSERT_TRUE(g_ctx.callbacks.read_from_device(dump, sector_addr, sizeof(dump)));
        printf("sector dump:");
        for (size_t i = 0; i < sizeof(dump); ++i)
        {
            printf(" %02X", dump[i]);
        }
        printf("\n");
    }

    TEST_ASSERT_EQUAL_UINT32(expected_info.current_sector_idx, restored.info.current_sector_idx);
    TEST_ASSERT_EQUAL_UINT32(expected_info.oldest_sector_idx, restored.info.oldest_sector_idx);
    TEST_ASSERT_EQUAL_UINT32(expected_info.header_offset, restored.info.header_offset);
    TEST_ASSERT_EQUAL_UINT32(expected_info.payload_offset, restored.info.payload_offset);
    TEST_ASSERT_EQUAL_UINT16(expected_info.num_of_events_in_sector, restored.info.num_of_events_in_sector);
    TEST_ASSERT_EQUAL_UINT8(expected_info.running_sector_counter, restored.info.running_sector_counter);
    TEST_ASSERT_EQUAL_MEMORY(expected_info.num_of_events_by_ID, restored.info.num_of_events_by_ID, ID_CACHE_SIZE);
    TEST_ASSERT_EQUAL_MEMORY(expected_info.asel_event_table, restored.info.asel_event_table,
                            sizeof(expected_info.asel_event_table));
}

void test_write_asel_sectors_overlaps_all_closed_success(void)
{
    reset_flash_and_context();

    const uint8_t total_sectors = g_ctx.storage_params.total_number_of_sectors;
    const FCB_info_t snapshot_after_full = g_ctx.info;
    const ASEL_Event* last_closed_event = write_until_closures(total_sectors);
    TEST_ASSERT_NOT_NULL(last_closed_event);

    TEST_ASSERT_EQUAL_UINT32((snapshot_after_full.current_sector_idx + 1U) % total_sectors,
                             g_ctx.info.current_sector_idx);
    TEST_ASSERT_EQUAL_UINT16(0, g_ctx.info.num_of_events_in_sector);
    TEST_ASSERT_EQUAL_UINT32(0U, g_ctx.info.header_offset);
    TEST_ASSERT_EQUAL_UINT32(g_ctx.storage_params.sector_size - INFO_TOTAL_SIZE, g_ctx.info.payload_offset);
    TEST_ASSERT_EQUAL_UINT8(snapshot_after_full.oldest_sector_idx, g_ctx.info.oldest_sector_idx);
    TEST_ASSERT_EQUAL_UINT8((uint8_t)(snapshot_after_full.running_sector_counter + 1U),
                            g_ctx.info.running_sector_counter);
}

void test_write_asel_sectors_overlaps_all_closed_with_wrap_success(void)
{
    reset_flash_and_context();

    const uint8_t total_sectors = g_ctx.storage_params.total_number_of_sectors;
    write_until_closures(256U + total_sectors);
    const FCB_info_t snapshot_after_full = g_ctx.info;
    write_until_closures(1U);

    const FCB_info_t snapshot_before_restore = g_ctx.info;

    FCB_context_t restored;
    init_restore_context(&restored);
    TEST_ASSERT_TRUE(FCB_init(&restored));
    TEST_ASSERT_TRUE(restored.is_initialized);

    TEST_ASSERT_EQUAL_UINT32((snapshot_before_restore.current_sector_idx + 1U) % total_sectors,
                             restored.info.current_sector_idx);
    TEST_ASSERT_EQUAL_UINT16(0, restored.info.num_of_events_in_sector);
    TEST_ASSERT_EQUAL_UINT32(0U, restored.info.header_offset);
    TEST_ASSERT_EQUAL_UINT32(restored.storage_params.sector_size - INFO_TOTAL_SIZE, restored.info.payload_offset);
    TEST_ASSERT_EQUAL_UINT8(snapshot_after_full.oldest_sector_idx, restored.info.oldest_sector_idx);
    TEST_ASSERT_EQUAL_UINT8((uint8_t)(snapshot_before_restore.running_sector_counter + 1U),
                            restored.info.running_sector_counter);
}

void test_write_asel_sectors_overlaps_one_is_opened_with_wrap_success(void)
{
    reset_flash_and_context();

    const uint8_t total_sectors = g_ctx.storage_params.total_number_of_sectors;
    write_until_closures(256U + total_sectors);
    for (uint32_t i = 0; i < 5; ++i)
    {
        write_next_event_from_dataset();
    }

    uint8_t expected_counter = (uint8_t)((256U + total_sectors) & 0xFFU);
    TEST_ASSERT_EQUAL_UINT8(expected_counter, g_ctx.info.running_sector_counter);
    TEST_ASSERT_TRUE(g_ctx.info.num_of_events_in_sector > 0);

    FCB_info_t expected_info = g_ctx.info;

    FCB_context_t restored;
    init_restore_context(&restored);
    TEST_ASSERT_TRUE(FCB_init(&restored));
    TEST_ASSERT_TRUE(restored.is_initialized);

    TEST_ASSERT_EQUAL_UINT32(expected_info.current_sector_idx, restored.info.current_sector_idx);
    TEST_ASSERT_EQUAL_UINT32(expected_info.oldest_sector_idx, restored.info.oldest_sector_idx);
    TEST_ASSERT_EQUAL_UINT32(expected_info.header_offset, restored.info.header_offset);
    TEST_ASSERT_EQUAL_UINT32(expected_info.payload_offset, restored.info.payload_offset);
    TEST_ASSERT_EQUAL_UINT16(expected_info.num_of_events_in_sector, restored.info.num_of_events_in_sector);
    TEST_ASSERT_EQUAL_UINT8(expected_info.running_sector_counter, restored.info.running_sector_counter);
    TEST_ASSERT_EQUAL_MEMORY(expected_info.num_of_events_by_ID, restored.info.num_of_events_by_ID, ID_CACHE_SIZE);
    TEST_ASSERT_EQUAL_MEMORY(expected_info.asel_event_table, restored.info.asel_event_table,
                            sizeof(expected_info.asel_event_table));
}




    for (uint32_t id = 0; id < FCB_ASEL_EVENT_MAX; ++id) { printf(\ ID%u expected=%u restored=%u\\n\, (unsigned)id, (unsigned)expected_info.asel_event_table[id].num_of_events, (unsigned)restored.info.asel_event_table[id].num_of_events); }
