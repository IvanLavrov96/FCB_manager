#ifndef EVENTS_TO_UPLOAD_H
#define EVENTS_TO_UPLOAD_H

#include <stddef.h>
#include <stdint.h>

#include "FCB_generator.h"

typedef struct
{
    uint8_t id;
    uint8_t size;
    const uint8_t* payload;
} ASEL_Event;

static const uint8_t payload_current_sense[] = {
    0xAA, 0x55, 0xAA, 0x55, 0x10, 0x20, 0x30, 0x40
};

static const uint8_t payload_humidity[] = {
    0x01, 0x10, 0x02, 0x20, 0x03, 0x30, 0x04, 0x40,
    0x05, 0x50, 0x06, 0x60
};

static const uint8_t payload_test_event[] = {
    0xFF, 0xEE, 0xDD, 0xCC, 0xBA, 0x98, 0x76, 0x54,
    0x32, 0x10, 0x00, 0x11, 0x22, 0x33, 0x44, 0x55
};

static const ASEL_Event events_to_upload[] = {
    { FCB_ASEL_EVENT_CURRENT_SENSE, (uint8_t)sizeof(payload_current_sense), payload_current_sense },
    { FCB_ASEL_EVENT_HUMIDITY,      (uint8_t)sizeof(payload_humidity),      payload_humidity },
    { FCB_ASEL_EVENT_TEST_EVENT,    (uint8_t)sizeof(payload_test_event),    payload_test_event },
};

static const uint32_t events_to_upload_count = sizeof(events_to_upload) / sizeof(events_to_upload[0]);

#endif /* EVENTS_TO_UPLOAD_H */
