#include "FCB_generator.h"

#include <string.h>

#ifdef FCB_ENABLE_LOGGING
#include <stdio.h>
#endif



static void FCB_error_handler(FCB_status_t status)
{
    (void)status;
}


static uint32_t b;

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
        return false;
    }

    // Find byte offset and bit mask
    uint8_t byte_index = bit_index / 8;
    uint8_t bit_mask   = (uint8_t)(1U << (bit_index % 8));

    // Set the bit
    bitmap[byte_index] |= bit_mask;
    return true;

}

static bool validate_init_params(const FCB_context_t* fc)
{
    FCB_VALIDATE_NOT_NULL(fc);

    const FCB_storage_params_t* params = &fc->storage_params;
    const FCB_callbacks_t* callbacks = &fc->callbacks;

    if (params->total_number_of_sectors == 0U ||
        params->sector_size <= (INFO_TOTAL_SIZE + sizeof(FCB_ASEL_header_t)))
    {
        return false;
    }

    if ((params->intial_offset % params->sector_size) != 0U)
    {
        return false;
    }

    if (params->instance_type >= FCB_INSTANCE_MAX)
    {
        return false;
    }

    if (callbacks->read_from_device == NULL ||
        callbacks->write_to_device == NULL ||
        callbacks->erase_sector_on_device == NULL ||
        callbacks->open_device == NULL ||
        callbacks->close_device == NULL)
    {
        return false;
    }

    if (params->p_header == NULL)
    {
        return false;
    }

    if (params->instance_type == FCB_INSTANCE_TYPE_PDL)
    {
        const FCB_PDL_header_t* pdl_header = (const FCB_PDL_header_t*)params->p_header;
        if (pdl_header->size > FCB_MAX_ASEL_EVENT_SIZE)
        {
            return false;
        }
        if (pdl_header->ID >= FCB_ASEL_EVENT_MAX)
        {
            return false;
        }
    }

    return true;
}

static void fcb_handle_offset_for_asel_event(FCB_context_t* fc, size_t payload_size, bool* sector_if_already_full)
{
    FCB_VALIDATE_NOT_NULL(fc);
    FCB_VALIDATE_NOT_NULL(sector_if_already_full);

    *sector_if_already_full = false;

    const uint32_t usable_bytes = fc->storage_params.sector_size - INFO_TOTAL_SIZE;

    uint32_t header_new_offset = fc->info.header_offset + sizeof(FCB_ASEL_header_t); 
    uint32_t payload_new_offset = fc->info.payload_offset - (uint32_t)payload_size; 
    
    if(header_new_offset >= payload_new_offset)
    {
        fc->info.header_offset = 0;
        fc->info.payload_offset = fc->storage_params.sector_size - INFO_TOTAL_SIZE;

        /// will overlap one day
        fc->info.running_sector_counter = (uint8_t)(fc->info.running_sector_counter + 1);
        
        fc->info.current_sector = (fc->info.current_sector + 1U) % fc->storage_params.total_number_of_sectors;
        *sector_if_already_full = true;
    }
    else
    {
        fc->info.header_offset = header_new_offset;
        fc->info.payload_offset = payload_new_offset;
    }
}

static bool fcb_validate_asel_event_params(const FCB_context_t* fc, uint8_t event_id, size_t payload_size, const uint8_t* payload)
{
    FCB_VALIDATE_NOT_NULL(fc);

    const FCB_storage_params_t* params = &fc->storage_params;

    if (params->instance_type != FCB_INSTANCE_TYPE_ASEL)
    {
        FCB_error_handler(FCB_ERROR_INVALID_ARGUMENT);
        return false;
    }

    if (event_id >= FCB_ASEL_EVENT_MAX)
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

    if (params->sector_size <= (INFO_TOTAL_SIZE + sizeof(FCB_ASEL_header_t)))
    {
        FCB_error_handler(FCB_ERROR_NO_SPACE);
        return false;
    }

    if (payload_size + sizeof(FCB_ASEL_header_t) > (params->sector_size - INFO_TOTAL_SIZE))
    {
        FCB_error_handler(FCB_ERROR_NO_SPACE);
        return false;
    }

    if (payload_size + sizeof(FCB_ASEL_header_t) > (fc->storage_params.sector_size - INFO_TOTAL_SIZE))
    {
        FCB_error_handler(FCB_ERROR_NO_SPACE);
        return false;
    }

    return true;
}

static bool fcb_write_sector_info(FCB_context_t* fc)
{
    FCB_VALIDATE_NOT_NULL(fc);  
    FCB_VALIDATE_IS_INIT(fc);


    const uint32_t sector_address = fc->storage_params.intial_offset + (fc->info.current_sector * fc->storage_params.sector_size);
    const uint32_t footer_address = sector_address + fc->storage_params.sector_size - INFO_TOTAL_SIZE;


    FCB_info_sector_footer_t info_footer;
    memset(&info_footer, 0xFF, sizeof(info_footer));

    info_footer.magic_devider = FCB_MAGIC_INFO_DEVIDER;
    info_footer.control_byte = FCB_CONTROL_BYTE_CLOSED;
    memcpy(&info_footer.id_cache, &fc->info.num_of_events_by_ID, ID_CACHE_SIZE);

    info_footer.instance_type = (uint8_t)fc->storage_params.instance_type;
    info_footer.sector_idx = fc->info.running_sector_counter;
    info_footer.num_events = fc->info.num_of_events_sector;
    info_footer.ts_first = 0; //TODO: to fill
    info_footer.ts_last = 0;  //TODO: to fill
    info_footer.crc = 0;      //TODO: to fill

    bool res = fc->callbacks.write_to_device((uint8_t*)&info_footer, footer_address, INFO_TOTAL_SIZE);

    if(!res)
    {
        FCB_error_handler(FCB_ERROR_WRITE);
    }

    return res;

}

bool FCB_write_ASEL_event(FCB_context_t* fc, uint8_t event_id, size_t payload_size, const uint8_t* payload)
{
    FCB_VALIDATE_IS_INIT(fc);

    if (!fcb_validate_asel_event_params(fc, event_id, payload_size, payload))
    {
        return false;
    }

    bool sector_is_full = false;
    bool res = false;
    fcb_handle_offset_for_asel_event(fc, payload_size, &sector_is_full);

    if(sector_is_full)
    {
        /// close the sector - fullfill the info and sign it
        fcb_write_sector_info(fc);
        //erase the following sector
        uint32_t sector_address = fc->storage_params.intial_offset + (fc->info.current_sector * fc->storage_params.sector_size);
        res = fc->callbacks.erase_sector_on_device(sector_address, fc->storage_params.sector_size);
        if (!res)
        {
            FCB_error_handler(FCB_ERROR_ERASE);
            return false;
        }

        //reset the info data
         fc->info.num_of_events_sector = 0;
         memset(&fc->info.num_of_events_by_ID, 0xFF, sizeof(fc->info.num_of_events_by_ID));
    }

    uint32_t address_to_write_header = fc->storage_params.intial_offset + (fc->info.current_sector * fc->storage_params.sector_size) + fc->info.header_offset;
    res = fc->callbacks.write_to_device((uint8_t*)payload, address_to_write_header, payload_size);
    if (!res)
    {
        FCB_error_handler(FCB_ERROR_WRITE);
        return false;
    }
    if(payload_size != 0)
    {
        uint32_t address_to_write_payload = fc->storage_params.intial_offset + (fc->info.current_sector * fc->storage_params.sector_size) + fc->info.payload_offset;
        res = fc->callbacks.write_to_device((uint8_t*)payload, address_to_write_payload, payload_size);
        if (!res)
        {
            FCB_error_handler(FCB_ERROR_WRITE);
            return false;
        }
    }

    fc->info.num_of_events_sector++;
    fc->info.num_of_events_total++;
    fcb_add_event_bit_to_the_cache(event_id, &fc->info.num_of_events_by_ID[0], sizeof(fc->info.num_of_events_by_ID));

    return true;
}

bool FCB_dump_sector(FCB_context_t* fc, uint8_t* dump_buffer, size_t buffer_size, uint8_t sector_num)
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
    fc->info.current_sector = (fc->storage_params.intial_offset / fc->storage_params.sector_size) % fc->storage_params.total_number_of_sectors;
    fc->info.running_sector_counter = 0U;
    

    return true;
}

bool FCB_init(FCB_context_t* fc)
{
    if (fc == NULL)
    {
        FCB_error_handler(FCB_ERROR_INIT_NULL_PTR);
        return false;
    }

    fc->is_initialized = false;

    if (!validate_init_params(fc))
    {
        FCB_error_handler(FCB_ERROR_INVALID_ARGUMENT);
        return false;
    }

    if (fc->callbacks.open_device != NULL)
    {
        if (!fc->callbacks.open_device())
        {
            FCB_error_handler(FCB_ERROR);
            return false;
        }
    }

    memset(&fc->info, 0, sizeof(fc->info));


    if (fc->storage_params.sector_size != 0U && fc->storage_params.total_number_of_sectors != 0U)
    {
        fc->info.current_sector = (fc->storage_params.intial_offset / fc->storage_params.sector_size) % fc->storage_params.total_number_of_sectors;
    }
    else
    {
        fc->info.current_sector = 0U;
    }

    fc->info.running_sector_counter = 0U;
    fc->is_initialized = true;

    return true;
}
