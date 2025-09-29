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
ASEL_id_dict = {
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
        self.pdl_header = id_dict if type_of_instance == PDL else None
        self.asel_id_dict = id_dict if type_of_instance == ASEL else None
        # Allocate N sector_dicts
        self.sector_dict = []
        for idx in range(self.total_num_of_sectors):
            info_dict = {
                "control": {},
                "instance_type": self.type_of_instance,
                # ASEL uses id_cache; PDL uses id_info
                "id_cache": {} if self.type_of_instance == ASEL else None,
                "id_info": {"id": None, "size": None} if self.type_of_instance == PDL else None,
                "sector_index": idx,
                "num_events": {},
                "ts_first": {},
                "ts_last": {},
                "crc": {},
            }

            sector_dict = {
                "headers": [],    # unused for PDL
                "payloads": [],
                "metadatas": {},
                "info_dict": info_dict,
            }
            self.sector_dict.append(sector_dict)

    def display_config(self):
        type_str = "ASEL" if self.type_of_instance == ASEL else "PDL"
        lines = [
            f"FGC_generator instance -> Total Sectors: {self.total_num_of_sectors}",
            f"Sectors to Fill: {self.num_of_sectors_to_fill}",
            f"Type: {type_str}",
        ]
        if self.type_of_instance == ASEL:
            lines.append(f"ID List: {self.asel_id_dict}")
        else:
            hdr = self.pdl_header or {}
            lines.append(f"ID info: id={hdr.get('id')}, size={hdr.get('size')}")
        lines.append(f"Allocated Sectors: {len(self.sector_dict)}")
        return "\n".join(lines)

    def generate_events(self, num_zero_sized_events):
        total_payload_length = max(self.num_of_sectors_to_fill, self.total_num_of_sectors) * SECTOR_SIZE
        events = []

        # --- PDL path: fixed ID/size from header; ignore num_zero_sized_events ---
        if self.type_of_instance == PDL:
            eid = self.pdl_header["id"]
            size = int(self.pdl_header["size"]) if self.pdl_header else 0
            accumulated = 0
            while accumulated <= total_payload_length and size > 0:
                payload = generate_random_payload(size)
                events.append({"ID": eid, "payload": payload})
                accumulated += size
            print(f"[PDL] Events Target payload length: {total_payload_length}")
            print(f"[PDL] Events Reached payload length: {accumulated}")
            return events

        # --- ASEL path (original behavior) ---
        zero_ids    = [i for i, s in self.asel_id_dict.items() if s == 0]
        nonzero_ids = [i for i, s in self.asel_id_dict.items() if isinstance(s, int) and s > 0]

        for _ in range(num_zero_sized_events):
            if not zero_ids:
                print("Warning: Not enough zero-sized IDs available")
                break
            zid = random.choice(zero_ids)
            events.append({"ID": zid, "payload": b""})

        accumulated = 0
        while accumulated <= total_payload_length and nonzero_ids:
            eid = random.choice(nonzero_ids)
            size = int(self.asel_id_dict[eid])
            payload = generate_random_payload(size)
            events.append({"ID": eid, "payload": payload})
            accumulated += size

        random.shuffle(events)
        print(f"Events Target payload length: {total_payload_length}")
        print(f"Events Reached payload length: {accumulated}")
        return events

    # ---------- Helpers ----------


    # ---------- Sector Fillers ----------
    def fullfill_1_sector_ASEL(self, sector_index, leave_opened, events):
        if sector_index < 0 or sector_index >= len(self.sector_dict):
            return 0
        sector = self.sector_dict[sector_index]
        sector.setdefault("headers", [])
        sector.setdefault("payloads", [])
        sector.setdefault("metadatas", {})
        sector.setdefault("info_dict", {})

        # Capacity for headers + payloads (info footer is reserved)
        full_capacity = SECTOR_SIZE - INFO_TOTAL_SIZE
        capacity_limit = full_capacity if not leave_opened else full_capacity // 2

        def used_header_bytes():
            return len(sector["headers"]) * ASEL_HEADER_SIZE

        def used_payload_bytes():
            return sum(len(p) for p in sector["payloads"])

        def available_bytes():
            return capacity_limit - used_header_bytes() - used_payload_bytes()

        written, ts_first, ts_last = 0, None, None
        for ev in events:
            payload = ev["payload"]
            need = ASEL_HEADER_SIZE + len(payload)
            if available_bytes() < need:
                break
            hdr = {"ID": ev["ID"], "size": len(payload), "timestamp": 0}
            sector["headers"].append(hdr)
            sector["payloads"].append(payload)
            written += 1
            ts_last = 0
            if ts_first is None:
                ts_first = 0

        info = sector["info_dict"]
        info["control"] = 0x00 if leave_opened else 0xFF
        info["instance_type"] = ASEL
        info["id_cache"] = 0xAABB
        info["sector_index"] = sector_index
        info["num_events"] = len(sector["headers"])
        info["ts_first"] = ts_first
        info["ts_last"] = ts_last
        return written

    def fullfill_1_sector_PDL(self, sector_index, leave_opened, events):
        if sector_index < 0 or sector_index >= len(self.sector_dict):
            return 0
        sector = self.sector_dict[sector_index]
        sector.setdefault("headers", [])   # unused in PDL, kept for symmetry
        sector.setdefault("payloads", [])
        sector.setdefault("metadatas", {})
        sector.setdefault("info_dict", {})

        # Capacity for payloads only (no headers in PDL)
        full_capacity = SECTOR_SIZE - INFO_TOTAL_SIZE
        capacity_limit = full_capacity if not leave_opened else full_capacity // 2

        def used_payload_bytes():
            return sum(len(p) for p in sector["payloads"])

        def available_bytes():
            return capacity_limit - used_payload_bytes()

        written, ts_first, ts_last = 0, None, None
        ids_in_sector = []
        for ev in events:
            payload = ev["payload"]
            if available_bytes() < len(payload):
                break
            sector["payloads"].append(payload)
            ids_in_sector.append(ev["ID"])
            written += 1
            ts_last = 0
            if ts_first is None:
                ts_first = 0

        info = sector["info_dict"]
        info["control"] = 0x00 if leave_opened else 0xFF
        info["instance_type"] = PDL
        info["id_info"]["id"] = self.pdl_header["id"]
        info["id_info"]["size"] = self.pdl_header["size"]
        info["sector_index"] = sector_index
        info["num_events"] = len(sector["payloads"])
        info["ts_first"] = ts_first
        info["ts_last"] = ts_last
        return written

    # ---------- Orchestrator ----------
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

        fill_fn = self.fullfill_1_sector_ASEL if self.type_of_instance == ASEL else self.fullfill_1_sector_PDL

        for i in range(writes_needed):
            sector_index = i % total
            is_last_write = (i == writes_needed - 1)
            sector_leave_opened = bool(leave_last_opened and is_last_write)

            # If we've wrapped at least once, clear the sector before reusing
            if i >= total:
                self.clear_sector(sector_index)

            # Slice remaining events for this sector
            remaining_events = events[event_pointer:]
            written = fill_fn(sector_index, sector_leave_opened, remaining_events)
            results[sector_index] = written

            # Advance pointer
            event_pointer += written

            if event_pointer >= len(events) and i < writes_needed - 1:
                print(f"⚠️ Warning: Ran out of events at sector {sector_index}, "
                      f"but still {writes_needed - i - 1} sector writes left in plan.")
                break

        return results

    # ---------- Maintenance ----------
    def clear_sector(self, sector_index):
        """Clear all data from a given sector and reset it to an empty state."""
        if sector_index < 0 or sector_index >= len(self.sector_dict):
            print("Invalid sector index")
            return False

        self.sector_dict[sector_index] = {
            "headers": [],
            "payloads": [],
            "metadatas": {},
            "info_dict": {
                "control": {},
                "instance_type": self.type_of_instance,
                "id_cache": {} if self.type_of_instance == ASEL else None,
                "id_info": {"id": None, "size": None} if self.type_of_instance == PDL else None,
                "sector_index": sector_index,
                "num_events": {},
                "ts_first": {},
                "ts_last": {},
                "crc": {},
            },
        }
        return True

    def clear_all(self):
        for sector_index in range(len(self.sector_dict)):
            self.clear_sector(sector_index)


# Example usage
if __name__ == "__main__":
    total_sectors = 10
    sectors_to_fill = 12

    # ASEL example
    generator_asel = FGC_generator(total_sectors, sectors_to_fill, ASEL, ASEL_id_dict)
    print(generator_asel.display_config())
    events = generator_asel.generate_events(500)
    print(f"Number of generated events: {len(events)}")
    results = generator_asel.fullfill_all(events, leave_last_opened=True)
    print(f"Fullfill all sectors results (ASEL): {results}\n")

    # PDL example
    PDL_header = {"id": "PDL_ID", "size": 55}
    generator_pdl = FGC_generator(total_sectors, sectors_to_fill, PDL, PDL_header)
    print(generator_pdl.display_config())
    events = generator_pdl.generate_events(500)  # num_zero_sized_events ignored for PDL
    print(f"Number of generated events: {len(events)}")
    results = generator_pdl.fullfill_all(events, leave_last_opened=True)
    print(f"Fullfill all sectors results (PDL): {results}")


