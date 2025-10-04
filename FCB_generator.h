#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define INFO_TOTAL_SIZE 35U
#define ID_CACHE_SIZE 16U // 16 bytes will represetn bitmask of 1 byte enumerator - 128 events

#define FCB_MAX_ASEL_EVENT_SIZE 128U
#define FCB_MAGIC_INFO_DEVIDER 0xAABB 
#define FCB_CONTROL_BYTE_CLOSED 0x00


typedef bool (*FCB_cb_read_from_device)(uint8_t* data, uint32_t address, size_t size);
typedef bool (*FCB_cb_write_to_device)(const uint8_t* data, uint32_t address, size_t size);
typedef bool (*FCB_cb_erase_sector_on_device)(uint32_t address, size_t size);
typedef bool (*FCB_cb_open_device)(void);
typedef bool (*FCB_cb_close_device)(void);

typedef enum
{
    FCB_OK = 0,
    FCB_ERROR,
    FCB_ERROR_NO_MEMORY,
    FCB_ERROR_NOT_INITIALIZED,
    FCB_ERROR_READ,
    FCB_ERROR_WRITE,
    FCB_ERROR_ERASE,
    FCB_ERROR_NO_SPACE,
    FCB_ERROR_INVALID_ARGUMENT,
    FCB_ERROR_INIT_NULL_PTR,
    FCB_ERROR_INSTANCE_NULL_PTR,
    FCB_ERROR_END_OF_FILE
} FCB_status_t;

typedef enum
{
    FCB_INSTANCE_TYPE_ASEL = 0,
    FCB_INSTANCE_TYPE_PDL,
    FCB_INSTANCE_MAX
} FCB_instance_type_t;

typedef enum
{
    FCB_ASEL_EVENT_CURRENT_SENSE = 0,
    FCB_ASEL_EVENT_HUMIDITY,
    FCB_ASEL_EVENT_TEST_EVENT,
    FCB_ASEL_EVENT_MAX 
} FCB_ASEL_event_id_t;

typedef enum
{
    FCB_PDL_EVENT_MAX = 0
} FCB_PDL_event_id_t;

typedef struct
{
    FCB_ASEL_event_id_t ID;
    uint32_t            size;
    uint32_t            timestamp;
} FCB_ASEL_header_t;

typedef struct
{
    FCB_ASEL_event_id_t ID;
    uint32_t            size;
    uint16_t            tbr;
} FCB_PDL_header_t;

typedef struct
{
    uint16_t magic_devider;
    uint8_t  control_byte;
    uint8_t  instance_type;
    uint8_t  id_cache[ID_CACHE_SIZE];
    uint8_t  sector_idx;
    uint16_t num_events;
    uint32_t ts_first;
    uint32_t ts_last;
    uint32_t crc;
} FCB_info_sector_footer_t;

typedef struct
{
    FCB_instance_type_t instance_type;
    uint32_t            intial_offset;
    uint32_t            total_number_of_sectors;
    uint32_t            sector_size;
    void*               p_header;
} FCB_storage_params_t;

typedef struct
{
    FCB_cb_read_from_device       read_from_device;
    FCB_cb_write_to_device        write_to_device;
    FCB_cb_erase_sector_on_device erase_sector_on_device;
    FCB_cb_open_device            open_device;
    FCB_cb_close_device           close_device;
} FCB_callbacks_t;

typedef struct
{
    uint32_t current_sector;
    uint32_t header_offset;
    uint32_t payload_offset;
    uint8_t running_sector_counter;

    uint16_t num_of_events_sector;
    uint32_t num_of_events_total;
    uint8_t num_of_events_by_ID[ID_CACHE_SIZE];
} FCB_info_t;

typedef struct
{
    FCB_storage_params_t storage_params;
    FCB_callbacks_t      callbacks;
    FCB_info_t           info;
    bool                 is_initialized;
    FCB_status_t         last_error;
} FCB_context_t;

bool FCB_init(FCB_context_t* fc);

FCB_status_t FCB_fetch_info_from_storage(FCB_context_t* fc);

FCB_status_t FCB_backup_context(FCB_context_t* fc);

FCB_status_t FCB_restore_context(FCB_context_t* fc);

bool FCB_erase_all(FCB_context_t* fc);

bool FCB_write_ASEL_event(FCB_context_t* fc, uint8_t event_id, size_t payload_size, const uint8_t* payload);

bool FCB_dump_sector(FCB_context_t* fc, uint8_t* dump_buffer, size_t buffer_size, uint8_t sector_num);

FCB_status_t FCB_get_number_of_events_by_ID(FCB_context_t* fc, uint8_t ID);

FCB_status_t FCB_get_ASEL_num_of_events_by_ID(FCB_context_t* fc, uint8_t ID, uint32_t p_num_of_events);

FCB_status_t FCB_get_ASEL_num_of_events_total(FCB_context_t* fc, uint8_t ID, uint32_t p_num_of_events);

FCB_status_t FCB_get_ASEL_events_headers_by_ID(FCB_context_t* fc, uint8_t ID);
