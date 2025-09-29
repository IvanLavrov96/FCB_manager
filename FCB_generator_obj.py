import random

# Defines
SECTOR_SIZE = 4096
ID_CACHE_SIZE = 16
ASEL_HEADER_SIZE = 7
INFO_SIZE = 33  # bytes (without ID cache)
INFO_TOTAL_SIZE = INFO_SIZE + ID_CACHE_SIZE  # 49 bytes

# Instance Types
ASEL = 0
PDL = 1

# Default ID Dictionary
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


def generate_random_payload(size):
    return bytes([random.randint(0, 255) for _ in range(size)])


class FGC_generator:
    def __init__(self, total_num_of_sectors, num_of_sectors_to_fill, type_of_instance, id_dict=None):
        
        self.total_num_of_sectors = total_num_of_sectors
        self.num_of_sectors_to_fill = num_of_sectors_to_fill

        if type_of_instance not in (ASEL, PDL):
            raise ValueError("type_of_instance must be ASEL (0) or PDL (1)")

        self.type_of_instance = type_of_instance
        self.id_dict = id_dict if id_dict is not None else id_size_dict

        # Allocate N sector_dicts
        self.sector_dict = []
        for idx in range(self.total_num_of_sectors):
            sector_dict = {
                "headers": [],   # list of dicts {"ID": {}, "size": {}, "timestamp": {}}
                "payloads": [],  # list of data blocks
                "metadata": {},
                "info_dict": {
                    "control": {},
                    "instance_type": {},
                    "id_cache": {},
                    "sector_index": idx,
                    "num_events": {},
                    "ts_first": {},
                    "ts_last": {},
                    "crc": {},
                },
            }

            # Example: pre-fill headers list with one empty header dict if you want
            # sector_dict["headers"].append({"ID": {}, "size": {}, "timestamp": {}})

            self.sector_dict.append(sector_dict)

    def display_config(self):
        type_str = "ASEL" if self.type_of_instance == ASEL else "PDL"
        return (
            f"FGC_generator instance -> Total Sectors: {self.total_num_of_sectors}, \n"
            f"Sectors to Fill: {self.num_of_sectors_to_fill}, \n"
            f"Type: {type_str}, \n"
            f"ID List: {self.id_dict}, \n"
            f"Allocated Sectors: {len(self.sector_dict)}"
        )

    def generate_events(self, num_zero_sized_events):
        total_payload_length = max(self.num_of_sectors_to_fill, self.total_num_of_sectors) * SECTOR_SIZE
        events = []

        # Separate IDs
        zero_ids    = [i for i, s in self.id_dict.items() if s == 0]
        nonzero_ids = [i for i, s in self.id_dict.items() if s > 0]

        # Add requested zero-sized events
        for _ in range(num_zero_sized_events):
            if not zero_ids:
                print("Warning: Not enough zero-sized IDs available")
                break
            zid = random.choice(zero_ids)
            events.append({"ID": zid, "payload": b""})

        # Keep adding payload events until we go *over* the budget
        accumulated = 0
        while accumulated <= total_payload_length and nonzero_ids:
            eid = random.choice(nonzero_ids)
            size = self.id_dict[eid]
            payload = generate_random_payload(size)
            events.append({"ID": eid, "payload": payload})
            accumulated += size

        # Randomize final event order
        random.shuffle(events)

        print(f"Events Target payload length: {total_payload_length}")
        print(f"Events Reached payload length: {accumulated}")
        return events


    def fullfill_1_sector(self, sector_index, leave_opened, events):
        # Validate index
        if sector_index < 0 or sector_index >= len(self.sector_dict):
            print("Invalid sector index")
            return 0

        sector = self.sector_dict[sector_index]

        # Ensure the containers exist per your spec
        if "headers" not in sector or not isinstance(sector["headers"], list):
            sector["headers"] = []
        if "payloads" not in sector or not isinstance(sector["payloads"], list):
            sector["payloads"] = []
        if "infos" not in sector or not isinstance(sector["infos"], dict):
            sector["infos"] = {}
        if "info_dict" not in sector or not isinstance(sector["info_dict"], dict):
            sector["info_dict"] = {}
        # If you want to follow earlier spec strictly, use "metadatas"
        if "metadatas" not in sector or not isinstance(sector["metadatas"], dict):
            sector["metadatas"] = {}

        # Total data capacity (bytes) available for headers+payloads in a sector
        full_capacity = SECTOR_SIZE - INFO_TOTAL_SIZE
        # If leave_opened, only allow about half to be filled this time
        capacity_limit = full_capacity if not leave_opened else full_capacity // 2

        # Track space usage: headers + payloads must fit within capacity_limit
        def used_header_bytes():
            return len(sector["headers"]) * ASEL_HEADER_SIZE

        def used_payload_bytes():
            total = 0
            for p in sector["payloads"]:
                total += len(p)
            return total

        def available_bytes():
            return capacity_limit - used_header_bytes() - used_payload_bytes()

        written_events = 0
        ts_first = None
        ts_last = None

        for event in events:
            payload = event["payload"]
            event_size = len(payload)
            event_id = event["ID"]
            timestamp = 0

            required_space = ASEL_HEADER_SIZE + event_size
            if available_bytes() < required_space:
                break

            # Work on sector["headers"][written_events][...]
            sector["headers"].append({"ID": None, "size": None, "timestamp": None})
            sector["headers"][written_events]["ID"] = event_id
            sector["headers"][written_events]["size"] = event_size
            sector["headers"][written_events]["timestamp"] = timestamp

            sector["payloads"].append(payload)

            written_events += 1
            ts_last = timestamp
            if ts_first is None:
                ts_first = timestamp

        # Open/close flag
        sector["infos"]["open"] = bool(leave_opened)

        # Update info_dict
        info = sector["info_dict"]
        info["control"] = 0x00 if leave_opened else 0xFF
        info["instance_type"] = self.type_of_instance
        info["id_cache"] = 0xAABB
        info["sector_index"] = sector_index
        info["num_events"] = len(sector["headers"])
        info["ts_first"] = ts_first
        info["ts_last"] = ts_last

        return written_events

    def fullfill_all(self, events, leave_last_opened=False):
        """
        Fill sectors according to num_of_sectors_to_fill.
        - If num_of_sectors_to_fill <= total_num_of_sectors: fill sequentially (0..N-1).
        - If num_of_sectors_to_fill > total_num_of_sectors: act as a ring buffer.
        When we wrap, we clear the target sector before writing to it.

        Args:
            events (list): list of event dicts {"ID": ..., "payload": ..., "timestamp": ...}
            leave_last_opened (bool): whether to leave the LAST written sector open (half-filled).

        Returns:
            dict: mapping {sector_index: number_of_events_written} for the FINAL state.
        """
        results = {}
        event_pointer = 0
        total = self.total_num_of_sectors
        writes_needed = self.num_of_sectors_to_fill

        if total <= 0 or writes_needed <= 0:
            return results

        for i in range(writes_needed):
            sector_index = i % total
            is_last_write = (i == writes_needed - 1)
            sector_leave_opened = bool(leave_last_opened and is_last_write)

            # If we've wrapped at least once, clear the sector before reusing
            if i >= total:
                self.clear_sector(sector_index)

            # Slice remaining events for this sector
            remaining_events = events[event_pointer:]
            written = self.fullfill_1_sector(sector_index, sector_leave_opened, remaining_events)
            results[sector_index] = written  # store what ended up in this sector in the final pass

            # Advance pointer
            event_pointer += written

            # Safety check: we expect enough events to fill all requested sectors
            # (You said it's assumed, but we'll warn loudly if not.)
            if event_pointer >= len(events) and i < writes_needed - 1:
                print(f"⚠️ Warning: Ran out of events at sector {sector_index}, "
                    f"but still {writes_needed - i - 1} sector writes left in plan.")
                break

        return results

    

    def clear_sector(self, sector_index):
        """
        Clear all data from a given sector and reset it to an empty state.

        Args:
            sector_index (int): index of the sector to clear

        Returns:
            bool: True if cleared successfully, False if index invalid
        """
        if sector_index < 0 or sector_index >= len(self.sector_dict):
            print("Invalid sector index")
            return False

        # Reset the sector structure
        self.sector_dict[sector_index] = {
            "headers": [],
            "payloads": [],
            "infos": {},
            "metadatas": {},
            "info_dict": {
                "control": {},
                "instance_type": {},
                "id_cache": {},
                "sector_index": sector_index,
                "num_events": {},
                "ts_first": {},
                "ts_last": {},
                "crc": {},
            },
        }
        return True
    
    def clear_all(self):
        """
        Clear all sectors and reset them to empty state.

        Returns:
            None
        """
        for sector_index in range(len(self.sector_dict)):
            self.clear_sector(sector_index)

# Example usage
if __name__ == "__main__":
    total_sectors = 10
    sectors_to_fill = 12
    generator_asel = FGC_generator(total_sectors, sectors_to_fill, ASEL, id_size_dict)
    print(generator_asel.display_config())
    print("\n")

    events = generator_asel.generate_events(500)
    print(f"Number of generated events: {len(events)}")
    print("\n")

    results = generator_asel.fullfill_all(events, leave_last_opened=True)
    print(f"Fullfill all sectors results: {results}\n")


