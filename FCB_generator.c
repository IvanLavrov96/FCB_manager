#include "FCB_generator.h"

#include <string.h>

#ifdef FCB_ENABLE_LOGGING
#include <stdio.h>
#endif



static void FCB_error_handler(FCB_status_e status)
{
    (void)status;
}


#define FCB_VALIDATE_NOT_NULL(fc_ptr)                     \
    do                                                    \
    {                                                     \
        if ((fc_ptr) == NULL)                             \
        {                                                 \
            FCB_error_handler(FCB_ERROR_INSTANCE_NULL_PTR);\
        }                                                 \
    } while (0)

#define FCB_VALIDATE_IS_INIT(fc_ptr)                    \
    do                                                  \
    {                                                   \
        if ((fc_ptr) == NULL)                           \
        {                                               \
            FCB_error_handler(FCB_ERROR_INSTANCE_NULL_PTR);\
        }                                               \
        if (!(fc_ptr)->is_initialized)                  \
        {                                               \
            FCB_error_handler(FCB_ERROR_NOT_INITIALIZED);\
        }                                               \
    } while (0)


static bool fcb_add_event_bit_to_the_cache(uint8_t bit_index, uint8_t *bitmap, uint32_t bitmap_num_of_bytes)
{
    if (bitmap == NULL || bit_index / 8 >= bitmap_num_of_bytes)
    {
        ASSERT_FAIL();
        return false;
    }

    // Find byte offset and bit mask
    uint8_t byte_index = bit_index / 8;
    uint8_t bit_mask   = (uint8_t)(1U << (bit_index % 8));

    // Clear the bit (bitmap defaults to all ones meaning "unused")
    bitmap[byte_index] &= (uint8_t)~bit_mask;
    return true;

}

static bool fcb_validate_init_params(const FCB_context_t* fc)
{
    FCB_VALIDATE_NOT_NULL(fc);

    const FCB_storage_params_t* params = &fc->storage_params;
    const FCB_callbacks_t* callbacks = &fc->callbacks;

    if (params->instance_type >= FCB_INSTANCE_MAX)
    {
        return false;
    }
    else if (params->sector_size <= (INFO_TOTAL_SIZE + sizeof(FCB_ASEL_header_t) + FCB_MAX_ASEL_EVENT_SIZE))
    {
        return false;
    }
    else if (params->sector_size > FCB_MAX_SECTOR_SIZE)
    {
        return false;
    }

    else if ((params->intial_offset % params->sector_size) != 0U)
    {
        return false;
    }
    else if (params->total_number_of_sectors < FCB_MIN_NUM_OF_SECTORS)
    {
        return false;
    }

    if (callbacks->read_from_device == NULL ||
        callbacks->write_to_device == NULL ||
        callbacks->erase_sector_on_device == NULL)
    {
        return false;
    }

    if (params->instance_type == FCB_INSTANCE_TYPE_PDL)
    {
        if (params->p_header == NULL)
        {
            return false;
        }

        const FCB_PDL_header_t* pdl_header = (const FCB_PDL_header_t*)params->p_header;
        if (pdl_header->size > FCB_MAX_PDL_EVENT_SIZE)
        {
            return false;
        }
        if (pdl_header->ID >= FCB_PDL_EVENT_MAX)
        {
            return false;
        }
    }

    return true;
}

static void fcb_check_offset_for_asel_event(FCB_context_t* fc, uint32_t payload_size, bool* sector_if_already_full)
{
    FCB_VALIDATE_NOT_NULL(fc);
    FCB_VALIDATE_NOT_NULL(sector_if_already_full);

    *sector_if_already_full = false;

    uint32_t header_new_offset = fc->info.header_offset + sizeof(FCB_ASEL_header_t); 
    if (payload_size > fc->info.payload_offset) 
    { 
        *sector_if_already_full = true;
         return; 
    }

    uint32_t payload_new_offset = fc->info.payload_offset - (uint32_t)payload_size; 
    
    if(header_new_offset >= payload_new_offset)
    {
        *sector_if_already_full = true;
    }

}

static bool fcb_validate_asel_event_params(const FCB_context_t* fc, uint8_t event_id, uint32_t payload_size, const uint8_t* payload)
{
    FCB_VALIDATE_NOT_NULL(fc);

    const FCB_storage_params_t* params = &fc->storage_params;

    if( event_id >= FCB_ASEL_EVENT_MAX)
    {
        FCB_error_handler(FCB_ERROR_INVALID_ARGUMENT);
        return false;
    }

    if (params->instance_type != FCB_INSTANCE_TYPE_ASEL)
    {
        FCB_error_handler(FCB_ERROR_INVALID_ARGUMENT);
        return false;
    }

    if (payload_size > FCB_MAX_ASEL_EVENT_SIZE)
    {
        FCB_error_handler(FCB_ERROR_NO_SPACE);
        return false;
    }

    if (payload_size > 0U && payload == NULL)
    {
        FCB_error_handler(FCB_ERROR_INVALID_ARGUMENT);
        return false;
    }

    return true;
}

static void fcb_record_asel_event_meta(FCB_asel_event_meta_t* table, FCB_ASEL_event_id_e event_id, uint32_t timestamp)
{
    if (table == NULL || event_id >= FCB_ASEL_EVENT_MAX)
    {
        return;
    }

    FCB_asel_event_meta_t* entry = &table[event_id];
    entry->num_of_events++;
    if (entry->num_of_events == 1U || entry->latest_timestamp < timestamp)
    {
        entry->latest_timestamp = timestamp;
    }
}

static bool fcb_write_sector_info(FCB_context_t* fc, bool if_to_close)
{
    FCB_VALIDATE_NOT_NULL(fc);  
    FCB_VALIDATE_IS_INIT(fc);


    const uint32_t sector_address = fc->storage_params.intial_offset + (fc->info.current_sector_idx * fc->storage_params.sector_size);
    const uint32_t footer_address = sector_address + fc->storage_params.sector_size - INFO_TOTAL_SIZE;


    FCB_info_sector_footer_t info_footer;
    memset(&info_footer, 0xFF, sizeof(info_footer));

    info_footer.magic_devider = FCB_MAGIC_INFO_DEVIDER;
    
    if(if_to_close)
    {
        info_footer.control_byte = FCB_CONTROL_BYTE_CLOSED;
        memcpy(&info_footer.id_cache, &fc->info.num_of_events_by_ID, ID_CACHE_SIZE); 
        info_footer.num_events = fc->info.num_of_events_in_sector;
        info_footer.ts_first =  UINT32_MAX; // was written when opened  
        info_footer.ts_last =  0;  
        info_footer.crc = 0;
    }
    else
    {
        info_footer.control_byte = FCB_CONTROL_BYTE_OPENED;
        memset((uint8_t*)&info_footer.id_cache, 0xFF, sizeof(info_footer.id_cache));
        info_footer.num_events = UINT16_MAX; // still unknown
        info_footer.ts_first = 0; 
        info_footer.crc = UINT32_MAX;      

    }

    info_footer.sector_idx = fc->info.running_sector_counter;
    info_footer.instance_type = (uint8_t)fc->storage_params.instance_type;
    

    bool res = fc->callbacks.write_to_device((uint8_t*)&info_footer, footer_address, INFO_TOTAL_SIZE);

    if(!res)
    {
        FCB_error_handler(FCB_ERROR_WRITE);
    }

    return res;

}

static bool fcb_open_new_sector(FCB_context_t* fc)
{
    return fcb_write_sector_info(fc, false);

}

static bool fcb_close_full_sector(FCB_context_t* fc)
{
    return fcb_write_sector_info(fc, true);
}


bool FCB_write_ASEL_event(FCB_context_t* fc, uint8_t event_id, uint32_t payload_size, const uint8_t* payload)
{
    FCB_VALIDATE_IS_INIT(fc);

    if (!fcb_validate_asel_event_params(fc, event_id, payload_size, payload))
    {
        return false;
    }

    bool sector_is_full = false;
    bool res = false;

    fcb_check_offset_for_asel_event(fc, payload_size, &sector_is_full);

    if(sector_is_full)
    {
        /// close the sector - fullfill the info and sign it
        res = fcb_close_full_sector(fc);
        if (!res)
        {
            FCB_error_handler(FCB_ERROR_CLOSE_SECTOR_FAILED);
            return false;
        }
        
        fc->info.header_offset = 0;
        fc->info.payload_offset = fc->storage_params.sector_size - INFO_TOTAL_SIZE;
        fc->info.running_sector_counter++; /// will overlap one day

        uint32_t next_sector_idx = (fc->info.current_sector_idx + 1U) % fc->storage_params.total_number_of_sectors;
        if (next_sector_idx == fc->info.oldest_sector_idx)
        {
            fc->info.oldest_sector_idx = (fc->info.oldest_sector_idx + 1U) % fc->storage_params.total_number_of_sectors;
        }
        fc->info.current_sector_idx = next_sector_idx;

        fc->info.num_of_events_in_sector = 0;
        memset(&fc->info.num_of_events_by_ID, 0xFF, sizeof(fc->info.num_of_events_by_ID));

        //before using the new sector, we need to check if it is empty, if not we need to erase the following sector
        uint32_t sector_address = fc->storage_params.intial_offset + (fc->info.current_sector_idx * fc->storage_params.sector_size);
        res = fc->callbacks.erase_sector_on_device(sector_address, fc->storage_params.sector_size);
        if (!res)
        {
            FCB_error_handler(FCB_ERROR_ERASE);
            return false;
        }

        //open the new sector 
        res = fcb_open_new_sector(fc);
        if (!res)
        {
            FCB_error_handler(FCB_ERROR_OPEN_SECTOR_FAILED);
            return false;
        }
    }
    uint32_t header_write_offset = fc->info.header_offset;
    uint32_t payload_write_offset = fc->info.payload_offset - payload_size;

    FCB_ASEL_header_t event_header = {.ID = (FCB_ASEL_event_id_e)event_id, .size = (uint32_t)payload_size};
    event_header.timestamp = 0; // TO DO - get the timestamp from RTC

    uint32_t address_to_write_header = fc->storage_params.intial_offset +
                                       (fc->info.current_sector_idx * fc->storage_params.sector_size) +
                                       header_write_offset;
    res = fc->callbacks.write_to_device((uint8_t*)&event_header, address_to_write_header, sizeof(FCB_ASEL_header_t));
    if (!res)
    {
        FCB_error_handler(FCB_ERROR_WRITE);
        return false;
    }
    if(payload_size != 0)
    {
        uint32_t address_to_write_payload = fc->storage_params.intial_offset +
                                            (fc->info.current_sector_idx * fc->storage_params.sector_size) +
                                            payload_write_offset;
        res = fc->callbacks.write_to_device((uint8_t*)payload, address_to_write_payload, payload_size);
        if (!res)
        {
            FCB_error_handler(FCB_ERROR_WRITE);
            return false;
        }
    }

    fc->info.num_of_events_in_sector++;
    fc->info.header_offset = header_write_offset + sizeof(FCB_ASEL_header_t);
    fc->info.payload_offset = payload_write_offset;

    fcb_add_event_bit_to_the_cache(event_id, &fc->info.num_of_events_by_ID[0], sizeof(fc->info.num_of_events_by_ID));
    fcb_record_asel_event_meta(fc->info.asel_event_table,
                               (FCB_ASEL_event_id_e)event_id,
                               event_header.timestamp);

    return true;
}

bool FCB_dump_sector(FCB_context_t* fc, uint8_t* dump_buffer, uint32_t buffer_size, uint8_t sector_num)
{
    FCB_VALIDATE_IS_INIT(fc);
    FCB_VALIDATE_NOT_NULL(dump_buffer);

    if (buffer_size < fc->storage_params.sector_size)
    {
        FCB_error_handler(FCB_ERROR_INVALID_ARGUMENT);
        return false;
    }

    if (sector_num >= fc->storage_params.total_number_of_sectors)
    {
        FCB_error_handler(FCB_ERROR_INVALID_ARGUMENT);
        return false;
    }

    const uint32_t sector_address = fc->storage_params.intial_offset + (sector_num * fc->storage_params.sector_size);

    bool res = fc->callbacks.read_from_device(dump_buffer, sector_address, fc->storage_params.sector_size);
    if (!res)
    {
        FCB_error_handler(FCB_ERROR_READ);
        return false;
    }

    return true;
}

FCB_status_e FCB_get_number_of_events_by_ID(FCB_context_t* fc,
                                            uint8_t ID,
                                            bool if_to_count_all,
                                            uint32_t* p_num_of_events)
{
    FCB_VALIDATE_NOT_NULL(fc);
    FCB_VALIDATE_NOT_NULL(p_num_of_events);
    FCB_VALIDATE_IS_INIT(fc);

    FCB_status_e status = FCB_OK;
    *p_num_of_events = 0U;

    if (!if_to_count_all && ID >= FCB_ASEL_EVENT_MAX)
    {
        status = FCB_ERROR_INVALID_ARGUMENT;
        goto exit;
    }

    const uint32_t total_sectors = fc->storage_params.total_number_of_sectors;
    const uint32_t sector_payload_size = fc->storage_params.sector_size - INFO_TOTAL_SIZE;
    if (sector_payload_size > FCB_MAX_SECTOR_SIZE)
    {
        status = FCB_ERROR_INVALID_ARGUMENT;
        goto exit;
    }

    uint8_t sector_buffer[FCB_MAX_SECTOR_SIZE];
    FCB_ASEL_header_t empty_header;
    memset(&empty_header, 0xFF, sizeof(empty_header));

    uint32_t current_idx = fc->info.current_sector_idx;
    uint32_t oldest_idx = fc->info.oldest_sector_idx;
    uint32_t sectors_to_process = 0U;

    if (current_idx >= oldest_idx)
    {
        sectors_to_process = (current_idx - oldest_idx) + 1U;
    }
    else
    {
        sectors_to_process = (total_sectors - oldest_idx) + current_idx + 1U;
    }

    for (uint32_t step = 0; step < sectors_to_process; ++step)
    {
        uint32_t sector_idx = (current_idx + total_sectors - step) % total_sectors;
        uint32_t sector_address = fc->storage_params.intial_offset + (sector_idx * fc->storage_params.sector_size);
        uint32_t footer_address = sector_address + fc->storage_params.sector_size - INFO_TOTAL_SIZE;

        bool sector_is_open = false;
        bool should_parse_sector = false;

        FCB_info_sector_footer_t footer;
        if (!fc->callbacks.read_from_device((uint8_t*)&footer, footer_address, INFO_TOTAL_SIZE))
        {
            status = FCB_ERROR_READ;
            goto exit;
        }

        sector_is_open = (footer.control_byte == FCB_CONTROL_BYTE_OPENED);

        if (!sector_is_open)
        {
            if (!fcb_validate_footer(&footer, fc->storage_params.instance_type))
            {
                status = FCB_ERROR_INVALID_FOOTER;
                goto exit;
            }

            if (if_to_count_all)
            {
                *p_num_of_events += footer.num_events;
                continue;
            }

            uint8_t mask = (uint8_t)(1U << (ID % 8U));
            if ((footer.id_cache[ID / 8U] & mask) == 0U)
            {
                should_parse_sector = true;
            }
        }
        else
        {
            should_parse_sector = true;
            if (!if_to_count_all)
            {
                uint8_t mask = (uint8_t)(1U << (ID % 8U));
                if ((fc->info.num_of_events_by_ID[ID / 8U] & mask) != 0U)
                {
                    // current sector has no such ID yet
                    continue;
                }
            }
        }

        if (!should_parse_sector)
        {
            continue;
        }

        if (!fc->callbacks.read_from_device(sector_buffer, sector_address, sector_payload_size))
        {
            status = FCB_ERROR_READ;
            goto exit;
        }

        uint32_t header_offset = 0U;
        uint32_t payload_offset = sector_payload_size;
        uint32_t header_limit = sector_payload_size;

        if (sector_is_open && sector_idx == current_idx)
        {
            header_limit = fc->info.header_offset;
            if (header_limit > sector_payload_size)
            {
                header_limit = sector_payload_size;
            }
            if (fc->info.payload_offset <= sector_payload_size)
            {
                payload_offset = fc->info.payload_offset;
            }
        }

        while ((header_offset + sizeof(FCB_ASEL_header_t)) <= header_limit &&
               header_offset < payload_offset)
        {
            FCB_ASEL_header_t* event_header = (FCB_ASEL_header_t*)&sector_buffer[header_offset];

            if (memcmp(event_header, &empty_header, sizeof(FCB_ASEL_header_t)) == 0)
            {
                break;
            }

            if (event_header->ID >= FCB_ASEL_EVENT_MAX ||
                event_header->size > FCB_MAX_ASEL_EVENT_SIZE ||
                event_header->size > payload_offset)
            {
                status = FCB_ERROR_INVALID_HEADER;
                goto exit;
            }

            if (if_to_count_all || event_header->ID == ID)
            {
                (*p_num_of_events)++;
            }

            header_offset += sizeof(FCB_ASEL_header_t);
            payload_offset -= event_header->size;
        }
    }

exit:
    if (status != FCB_OK)
    {
        FCB_error_handler(status);
        return status;
    }

    return FCB_OK;
}

FCB_status_e FCB_get_last_events(FCB_context_t* fc,
                                 uint8_t ID,
                                 uint32_t event_size,
                                 uint32_t max_events,
                                 uint32_t* timestamps,
                                 uint32_t timestamps_capacity,
                                 uint8_t* payload_buffer,
                                 uint32_t payload_buffer_size,
                                 uint32_t* p_num_of_events)
{
    FCB_VALIDATE_NOT_NULL(fc);
    FCB_VALIDATE_NOT_NULL(timestamps);
    FCB_VALIDATE_NOT_NULL(payload_buffer);
    FCB_VALIDATE_NOT_NULL(p_num_of_events);
    FCB_VALIDATE_IS_INIT(fc);

    FCB_status_e status = FCB_OK;
    *p_num_of_events = 0U;

    if (ID >= FCB_ASEL_EVENT_MAX || event_size == 0U || event_size > FCB_MAX_ASEL_EVENT_SIZE)
    {
        status = FCB_ERROR_INVALID_ARGUMENT;
        goto exit;
    }

    if (max_events == 0U || timestamps_capacity == 0U)
    {
        goto exit;
    }

    const uint32_t total_sectors = fc->storage_params.total_number_of_sectors;
    if (total_sectors == 0U)
    {
        goto exit;
    }

    const uint32_t sector_payload_size = fc->storage_params.sector_size - INFO_TOTAL_SIZE;
    if (sector_payload_size > FCB_MAX_SECTOR_SIZE)
    {
        status = FCB_ERROR_INVALID_ARGUMENT;
        goto exit;
    }

    uint8_t sector_buffer[FCB_MAX_SECTOR_SIZE];
    FCB_ASEL_header_t empty_header;
    memset(&empty_header, 0xFF, sizeof(empty_header));

    uint32_t current_idx = fc->info.current_sector_idx;
    uint32_t oldest_idx = fc->info.oldest_sector_idx;
    uint32_t sectors_to_process = (current_idx >= oldest_idx)
                                    ? (current_idx - oldest_idx) + 1U
                                    : (total_sectors - oldest_idx) + current_idx + 1U;

    uint32_t events_copied = 0U;
    bool capacity_reached = false;

    for (uint32_t step = 0; step < sectors_to_process; ++step)
    {
        if (events_copied >= max_events || events_copied >= timestamps_capacity)
        {
            break;
        }

        uint32_t sector_idx = (current_idx + total_sectors - step) % total_sectors;
        uint32_t sector_address = fc->storage_params.intial_offset + (sector_idx * fc->storage_params.sector_size);
        uint32_t footer_address = sector_address + fc->storage_params.sector_size - INFO_TOTAL_SIZE;

        FCB_info_sector_footer_t footer;
        if (!fc->callbacks.read_from_device((uint8_t*)&footer, footer_address, INFO_TOTAL_SIZE))
        {
            status = FCB_ERROR_READ;
            goto exit;
        }

        bool sector_is_open = (footer.control_byte == FCB_CONTROL_BYTE_OPENED);
        bool should_parse_sector = false;

        if (!sector_is_open)
        {
            if (!fcb_validate_footer(&footer, fc->storage_params.instance_type))
            {
                status = FCB_ERROR_INVALID_FOOTER;
                goto exit;
            }

            uint8_t mask = (uint8_t)(1U << (ID % 8U));
            if ((footer.id_cache[ID / 8U] & mask) == 0U)
            {
                should_parse_sector = true;
            }
        }
        else
        {
            should_parse_sector = true;
            if (sector_idx == current_idx)
            {
                uint8_t mask = (uint8_t)(1U << (ID % 8U));
                if ((fc->info.num_of_events_by_ID[ID / 8U] & mask) != 0U)
                {
                    continue;
                }
            }
        }

        if (!should_parse_sector)
        {
            continue;
        }

        if (!fc->callbacks.read_from_device(sector_buffer, sector_address, sector_payload_size))
        {
            status = FCB_ERROR_READ;
            goto exit;
        }

        uint32_t match_header_offsets[FCB_MAX_EVENTS_IN_SECTOR];
        uint32_t match_payload_offsets[FCB_MAX_EVENTS_IN_SECTOR];
        uint32_t match_count = 0U;

        uint32_t header_offset = 0U;
        uint32_t payload_cursor = sector_payload_size;
        uint32_t header_limit = sector_payload_size;

        if (sector_is_open && sector_idx == current_idx)
        {
            header_limit = fc->info.header_offset;
            if (header_limit > sector_payload_size)
            {
                header_limit = sector_payload_size;
            }
            if (fc->info.payload_offset <= sector_payload_size)
            {
                payload_cursor = fc->info.payload_offset;
            }
        }

        while ((header_offset + sizeof(FCB_ASEL_header_t)) <= header_limit && header_offset < payload_cursor)
        {
            FCB_ASEL_header_t* event_header = (FCB_ASEL_header_t*)&sector_buffer[header_offset];

            if (memcmp(event_header, &empty_header, sizeof(FCB_ASEL_header_t)) == 0)
            {
                break;
            }

            if (event_header->ID >= FCB_ASEL_EVENT_MAX ||
                event_header->size > FCB_MAX_ASEL_EVENT_SIZE ||
                event_header->size > payload_cursor)
            {
                status = FCB_ERROR_INVALID_HEADER;
                goto exit;
            }

            payload_cursor -= event_header->size;

            if (event_header->ID == ID)
            {
                if (event_header->size != event_size)
                {
                    status = FCB_ERROR_INVALID_HEADER;
                    goto exit;
                }

                if (match_count < FCB_MAX_EVENTS_IN_SECTOR)
                {
                    match_header_offsets[match_count] = header_offset;
                    match_payload_offsets[match_count] = payload_cursor;
                    match_count++;
                }
            }

            header_offset += sizeof(FCB_ASEL_header_t);
        }

        for (int32_t idx = (int32_t)match_count - 1; idx >= 0; --idx)
        {
            if (events_copied >= max_events || events_copied >= timestamps_capacity)
            {
                capacity_reached = true;
                break;
            }

            uint32_t dst_offset = events_copied * event_size;
            if (dst_offset + event_size > payload_buffer_size)
            {
                goto exit;
            }

            FCB_ASEL_header_t* event_header = (FCB_ASEL_header_t*)&sector_buffer[match_header_offsets[idx]];
            timestamps[events_copied] = event_header->timestamp;
            memcpy(&payload_buffer[dst_offset], &sector_buffer[match_payload_offsets[idx]], event_size);
            events_copied++;
        }

        if (capacity_reached)
        {
            break;
        }
    }

exit:
    *p_num_of_events = events_copied;
    if (status != FCB_OK)
    {
        FCB_error_handler(status);
        return status;
    }

    return FCB_OK;
}

bool FCB_erase_all(FCB_context_t* fc)
{
    FCB_VALIDATE_IS_INIT(fc);

    bool res = true;
    for (uint32_t sector = 0; sector < fc->storage_params.total_number_of_sectors; sector++)
    {
        uint32_t sector_address = fc->storage_params.intial_offset + (sector * fc->storage_params.sector_size);
        res = fc->callbacks.erase_sector_on_device(sector_address, fc->storage_params.sector_size);
        if (!res)
        {
            FCB_error_handler(FCB_ERROR_ERASE);
            return false;
        }
    }

    // Reset context info
    memset(&fc->info, 0, sizeof(fc->info));
    memset(fc->info.num_of_events_by_ID, 0xFF, sizeof(fc->info.num_of_events_by_ID));
    fc->info.current_sector_idx = (fc->storage_params.intial_offset / fc->storage_params.sector_size) % fc->storage_params.total_number_of_sectors;
    fc->info.running_sector_counter = 0U;
    fc->info.payload_offset = fc->storage_params.sector_size - INFO_TOTAL_SIZE;
    fc->info.header_offset = 0;
    
    if (!fcb_open_new_sector(fc))
    {
        FCB_error_handler(FCB_ERROR_OPEN_SECTOR_FAILED);
        return false;
    }

    return true;
}

bool FCB_init(FCB_context_t* fc)
{
    
    FCB_VALIDATE_NOT_NULL(fc);

    fc->is_initialized = false;
    memset(&fc->info, 0, sizeof(fc->info));
    memset(fc->info.num_of_events_by_ID, 0xFF, sizeof(fc->info.num_of_events_by_ID));

    if (!fcb_validate_init_params(fc))
    {
        FCB_error_handler(FCB_ERROR_INVALID_ARGUMENT);
        return false;
    }

    if(!FCB_restore_info_from_storage(fc))
    {
        FCB_error_handler(FCB_ERROR_RESTORATION_FAILED);
        return false;
    }

    fc->is_initialized = true;

    return true;
}

static bool fcb_validate_footer(const FCB_info_sector_footer_t* footer, FCB_instance_type_e expected_type)
{
    if (footer == NULL)
    {
        return false;
    }

    if (footer->magic_devider != FCB_MAGIC_INFO_DEVIDER)
    {
        return false;
    }
    if(footer->instance_type != (uint8_t)expected_type)
    {
        // something strange, need to dump the sector for debugging
        ASSERT_FAIL();
    }
    if(footer->ts_last < footer->ts_first && footer->ts_last != 0xFFFFFFFF && footer->ts_first != 0xFFFFFFFF)
    {
        return false;
    }

    return true;
}



bool FCB_restore_info_from_storage(FCB_context_t* fc)
{
    bool res = false;
    FCB_status_e status = FCB_OK;

    uint32_t boundary_first = 0U;
    uint32_t boundary_last = 0U;
    uint32_t num_of_non_empty_sectors = 0U;
    uint8_t latest_max_sector_idx = 0U;
    uint8_t previous_sector_idx = 0U;
    bool wrap_found = false;
    bool last_sector_is_opened = false;

    FCB_info_t temp_info;
    memset(&temp_info, 0, sizeof(temp_info));
    memset(temp_info.num_of_events_by_ID, 0xFF, sizeof(temp_info.num_of_events_by_ID));
    temp_info.payload_offset = fc->storage_params.sector_size - INFO_TOTAL_SIZE;

    FCB_info_sector_footer_t info_footer;
    memset(&info_footer, 0xFF, sizeof(info_footer));

    uint8_t info_empty_buffer[INFO_TOTAL_SIZE];
    memset(info_empty_buffer, 0xFF, sizeof(info_empty_buffer));

    uint8_t sector_buffer[FCB_MAX_SECTOR_SIZE];
    FCB_ASEL_header_t empty_event_header;
    memset(&empty_event_header, 0xFF, sizeof(empty_event_header));

    const uint32_t sector_payload_size = fc->storage_params.sector_size - INFO_TOTAL_SIZE;
    const bool is_asel_instance = (fc->storage_params.instance_type == FCB_INSTANCE_TYPE_ASEL);

    for (uint32_t sector_cnt = 0; sector_cnt < fc->storage_params.total_number_of_sectors; ++sector_cnt)
    {
        uint32_t sector_address = fc->storage_params.intial_offset + (sector_cnt * fc->storage_params.sector_size);
        uint32_t footer_address = sector_address + fc->storage_params.sector_size - INFO_TOTAL_SIZE;

        res = fc->callbacks.read_from_device((uint8_t*)&info_footer, footer_address, INFO_TOTAL_SIZE);
        if (!res)
        {
            status = FCB_ERROR_READ;
            goto exit;
        }

        if (memcmp((uint8_t*)&info_footer, info_empty_buffer, INFO_TOTAL_SIZE) == 0)
        {
            break;
        }

        if (!fcb_validate_footer(&info_footer, fc->storage_params.instance_type))
        {
            status = FCB_ERROR_INVALID_FOOTER;
            goto exit;
        }

        bool sector_is_open = (info_footer.control_byte == FCB_CONTROL_BYTE_OPENED);

        if (last_sector_is_opened)
        {
            status = FCB_ERROR_RESTORATION_FAILED;
            goto exit;
        }

        if (sector_is_open)
        {
            last_sector_is_opened = true;
            memset(temp_info.num_of_events_by_ID, 0xFF, sizeof(temp_info.num_of_events_by_ID));
        }

        uint8_t current_sector_idx = info_footer.sector_idx;
        if (sector_cnt > 0U && !wrap_found)
        {
            if ((uint8_t)(current_sector_idx - previous_sector_idx) != 1U)
            {
                wrap_found = true;
                boundary_first = sector_cnt;
                boundary_last = sector_cnt - 1U;
                latest_max_sector_idx = previous_sector_idx;
            }
        }
        previous_sector_idx = current_sector_idx;
        if (!wrap_found)
        {
            latest_max_sector_idx = current_sector_idx;
        }

        num_of_non_empty_sectors++;

        if (!is_asel_instance)
        {
            continue;
        }

        res = fc->callbacks.read_from_device(sector_buffer, sector_address, sector_payload_size);
        if (!res)
        {
            status = FCB_ERROR_READ;
            goto exit;
        }

        uint32_t header_offset = 0U;
        uint32_t payload_offset = sector_payload_size;
        uint16_t events_in_sector = 0U;

        while ((header_offset + sizeof(FCB_ASEL_header_t)) <= sector_payload_size &&
               header_offset < payload_offset)
        {
            FCB_ASEL_header_t* event_header = (FCB_ASEL_header_t*)&sector_buffer[header_offset];

            if (memcmp(event_header, &empty_event_header, sizeof(FCB_ASEL_header_t)) == 0)
            {
                break;
            }

            if (event_header->ID >= FCB_ASEL_EVENT_MAX ||
                event_header->size > FCB_MAX_ASEL_EVENT_SIZE ||
                event_header->size > payload_offset)
            {
                status = FCB_ERROR_INVALID_HEADER;
                goto exit;
            }

            payload_offset -= event_header->size;

            fcb_record_asel_event_meta(temp_info.asel_event_table,
                                       event_header->ID,
                                       event_header->timestamp);

            if (sector_is_open)
            {
                events_in_sector++;
                fcb_add_event_bit_to_the_cache(event_header->ID,
                                               &temp_info.num_of_events_by_ID[0],
                                               sizeof(temp_info.num_of_events_by_ID));
            }

            header_offset += sizeof(FCB_ASEL_header_t);
        }

        if (sector_is_open)
        {
            temp_info.header_offset = header_offset;
            temp_info.payload_offset = payload_offset;
            temp_info.num_of_events_in_sector = events_in_sector;
        }
    }

    if (wrap_found)
    {
        temp_info.oldest_sector_idx = boundary_first;
        temp_info.current_sector_idx = boundary_last;
        temp_info.running_sector_counter = latest_max_sector_idx;
    }
    else if (num_of_non_empty_sectors > 0U)
    {
        temp_info.oldest_sector_idx = 0U;
        temp_info.current_sector_idx = num_of_non_empty_sectors - 1U;
        temp_info.running_sector_counter = latest_max_sector_idx;
    }
    else
    {
        temp_info.oldest_sector_idx = 0U;
        temp_info.current_sector_idx = 0U;
        temp_info.running_sector_counter = 0U;
    }

    if (last_sector_is_opened)
    {
        memcpy(&fc->info, &temp_info, sizeof(FCB_info_t));
        res = true;
    }
    else
    {
        if (num_of_non_empty_sectors > 0U)
        {
            temp_info.current_sector_idx =
                (temp_info.current_sector_idx + 1U) % fc->storage_params.total_number_of_sectors;
            temp_info.running_sector_counter++;
        }
        else
        {
            temp_info.current_sector_idx = 0U;
            temp_info.running_sector_counter = 0U;
        }

        temp_info.header_offset = 0U;
        temp_info.payload_offset = fc->storage_params.sector_size - INFO_TOTAL_SIZE;
        temp_info.num_of_events_in_sector = 0U;
        memset(temp_info.num_of_events_by_ID, 0xFF, sizeof(temp_info.num_of_events_by_ID));

        memcpy(&fc->info, &temp_info, sizeof(FCB_info_t));

        res = fcb_open_new_sector(fc);
        if (!res)
        {
            status = FCB_ERROR_INIT_NULL_PTR;
            goto exit;
        }
        res = true;
    }

exit:
    if (!res)
    {
        fc->last_error = status;
        FCB_error_handler(status);
        return false;
    }
    fc->last_error = FCB_OK;
    return true;
}
