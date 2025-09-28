import random
import time
import datetime
import struct
import zlib

SECTOR_SIZE = 4096
INFO_SIZE = 33  # bytes (without ID cache)
ID_CACHE_SIZE = 16
INFO_TOTAL_SIZE = INFO_SIZE + ID_CACHE_SIZE # 49 bytes
ASEL_HEADER_SIZE = 7  # id(1) + size(2) + ts(4)

def generate_timestamp(last_timestamp):
    """
    Generates a new timestamp based on the last timestamp,
    with a random addition of 10 seconds to 10 days.

    Args:
        last_timestamp (int): The last timestamp in seconds since epoch.

    Returns:
        int: A new timestamp in seconds since epoch.
    """
    # Calculate the maximum addition in seconds (10 days)
    max_addition = 10 * 24 * 60 * 60  # 10 days in seconds

    # Generate a random addition between 10 seconds and 10 days
    addition = random.randint(10, max_addition)

    # Calculate the new timestamp
    new_timestamp = last_timestamp + addition

    return new_timestamp

def generate_events(id_size_dict, num_zero_sized_events, total_payload_length):
    """
    Generates a list of events with IDs and payloads.

    Args:
        id_size_dict (dict): Dictionary with IDs as keys and sizes as values.
        num_zero_sized_events (int): Number of events with zero-length payloads.
        total_payload_length (int): Total length of all non-zero payloads.

    Returns:
        list: A list of dictionaries, where each dictionary represents an event
              and contains the "ID" and "payload".
    """

    events = []
    available_ids = list(id_size_dict.keys())
    payload_ids = [id for id in available_ids if id_size_dict[id] > 0]
    zero_sized_ids = [id for id in available_ids if id_size_dict[id] == 0]

    # Generate zero-sized events
    for _ in range(num_zero_sized_events):
        if not zero_sized_ids:
            print("Warning: Not enough zero-sized IDs to fulfill the request.")
            break
        id = random.choice(zero_sized_ids)
        events.append({"ID": id, "payload": b""})

    # Generate events with payloads
    remaining_payload_length = total_payload_length
    while remaining_payload_length > 0 and payload_ids:
        id = random.choice(payload_ids)
        max_size = id_size_dict[id]
        size = min(random.randint(1, max_size), remaining_payload_length)  # Ensure size doesn't exceed remaining length or max_size
        payload = generate_random_payload(size)
        events.append({"ID": id, "payload": payload})
        remaining_payload_length -= size

    if remaining_payload_length > 0:
        print("Warning: Could not generate enough payloads to reach the total_payload_length.")

    random.shuffle(events) # Randomly sort the events

    return events

def generate_random_payload(size):
    """
    Generates a random byte array of the specified size.

    Args:
        size (int): The size of the payload to generate (in bytes).

    Returns:
        bytes: A byte array containing random data.
    """
    return bytes([random.randint(0, 255) for _ in range(size)])

def write_events_to_sectors(events, id_size_dict, num_of_sectors_to_fill, total_number_of_sectors, base_timestamp):
    """
    Writes events to sectors, filling each sector completely.

    Args:
        events (list): List of events to write.
        id_size_dict (dict): Dictionary with IDs as keys and sizes as values.
        num_of_sectors_to_fill (int): Number of sectors to fill.
        total_number_of_sectors (int): Total number of sectors.
        base_timestamp (int): Base timestamp for the first sector.

    Returns:
        list: A list of byte arrays, where each byte array represents a filled sector.

    Raises:
        Exception: If there is not enough data to fill all sectors.
    """

    if num_of_sectors_to_fill > total_number_of_sectors:
        raise ValueError("num_of_sectors_to_fill cannot be greater than total_number_of_sectors")

    sectors = []
    event_index = 0
    current_sector_num = 0
    current_timestamp = base_timestamp

    while current_sector_num < num_of_sectors_to_fill:
        sector_data = bytearray([0xFF] * SECTOR_SIZE)
        header_offset = 0
        payload_offset = SECTOR_SIZE - INFO_TOTAL_SIZE
        headers = []

        while header_offset + ASEL_HEADER_SIZE < payload_offset and event_index < len(events):
            event = events[event_index]
            id = event["ID"]
            size = len(event["payload"])

            if header_offset + ASEL_HEADER_SIZE + size > payload_offset:
                break  # Not enough space in the sector for this event

            # Generate header
            mod_id = int(id.split('_')[-1]) % 256
            current_timestamp = generate_timestamp(current_timestamp)
            header_ts = current_timestamp
            header = struct.pack("<BHI", mod_id, size, header_ts)
            sector_data[header_offset:header_offset + ASEL_HEADER_SIZE] = header
            headers.append({"id": mod_id, "size": size, "ts": header_ts, "hdr_off": header_offset})
            header_offset += ASEL_HEADER_SIZE

            # Generate payload
            payload = event["payload"]
            sector_data[payload_offset:payload_offset + size] = payload
            payload_offset -= size

            event_index += 1

        # Check if sector is full
        # If there is leftover space, just continue without raising an exception
        # This allows sectors to be partially filled if not enough data is available

        # Generate sector info
        instance_type = 1
        num_events = len(headers)
        ctrl = 0x00  # Closed sector
        crc = 0  # Placeholder, will be calculated later
        ts_first = base_timestamp
        ts_last = current_timestamp
        id_cache = bytes([random.randint(0, 255) for _ in range(ID_CACHE_SIZE)])

        info = struct.pack("<BII{}sBHHBI".format(ID_CACHE_SIZE),
                           instance_type, ts_first, ts_last, id_cache, current_sector_num, num_events, ctrl, 0, crc)

        sector_data[-INFO_TOTAL_SIZE:] = info
        
        # Ensure sector_data is exactly SECTOR_SIZE bytes before calculating CRC
        sector_data = sector_data[:SECTOR_SIZE]  # Truncate if it's larger
        if len(sector_data) < SECTOR_SIZE:
            sector_data += b'\xff' * (SECTOR_SIZE - len(sector_data))  # Pad if it's smaller
        
        crc = zlib.crc32(sector_data[:-4]) & 0xFFFFFFFF
        try:
            struct.pack_into("<I", sector_data, SECTOR_SIZE - 4, crc)

        except struct.error as e:
            print(f"Error packing CRC: {e}")
            print(f"Sector Size: {len(sector_data)}, CRC Offset: {SECTOR_SIZE-4}, CRC Value: {crc}")
            raise

        sectors.append(bytes(sector_data))
        current_sector_num += 1
        base_timestamp = current_timestamp # Update base timestamp for the next sector

    return sectors

if __name__ == '__main__':
    # Example Usage
    id_size_dict = {
        'ASEL_ID_1': 0,
        'ASEL_ID_2': 128,
        'ASEL_ID_3': 0,
        'ASEL_ID_4': 0,
        'ASEL_ID_5': 32,
        'ASEL_ID_6': 64,
        'ASEL_ID_7': 0,
        'ASEL_ID_8': 22,
        'ASEL_ID_9': 15,
        'ASEL_ID_10': 19,
    }
    
    num_zero_sized_events = 500
    num_of_sectors_to_fill = 2
    total_number_of_sectors = 10

    total_payload_length = SECTOR_SIZE * num_of_sectors_to_fill # Make sure we have enough data

    if(num_of_sectors_to_fill > total_number_of_sectors):
        total_payload_length += num_of_sectors_to_fill * SECTOR_SIZE


    base_timestamp = int(time.mktime(datetime.datetime(2020, 1, 1, 0, 0).timetuple()))

    events = generate_events(id_size_dict, num_zero_sized_events, total_payload_length)

    try:
        sectors = write_events_to_sectors(events, id_size_dict, num_of_sectors_to_fill, total_number_of_sectors, base_timestamp)

        for i, sector in enumerate(sectors):
            with open(f"sector_{i}.bin", "wb") as f:
                f.write(sector)
            print(f"Sector {i} saved to sector_{i}.bin")

    except Exception as e:
        print(f"Error: {e}")