import random
import struct
import zlib
from datetime import datetime
from pathlib import Path


# Defines
SECTOR_SIZE = 4096
ID_CACHE_SIZE = 16
ASEL_HEADER_SIZE = 7
INFO_TOTAL_SIZE = 35  # bytes in footer (including ID block)
MAGIC_NUM = 0xAABB

# Instance Types
ASEL = 0
PDL = 1

# Default ID Dictionary
ASEL_id_dict = {
    1: 0,
    2: 128,
    3: 0,
    4: 0,
    5: 32,
    6: 64,
    7: 0,
    8: 22,
    9: 15,
    10: 19,
    11: 13,
    12: 0,
}


def generate_random_payload(size):
    return bytes([random.randint(0, 255) for _ in range(size)])

def print_bytes(data: bytes, prefix: str = ""):
    hex_str = " ".join(f"{b:02X}" for b in data)
    print(f"{prefix}{hex_str}")


def parse_id_suffix(raw_id):
    """Extract trailing numeric component from IDs like 'PDL_ID_4'."""
    if raw_id is None:
        return 0
    if isinstance(raw_id, int):
        return raw_id
    try:
        text = str(raw_id).strip()
    except Exception:
        return 0
    if not text:
        return 0
    try:
        return int(text.split('_')[-1])
    except ValueError:
        return 0


class FGC_generator:
    def __init__(self, total_num_of_sectors, num_of_sectors_to_fill, type_of_instance, id_dict=None):
        self.total_num_of_sectors = total_num_of_sectors
        self.num_of_sectors_to_fill = num_of_sectors_to_fill

        if type_of_instance not in (ASEL, PDL):
            raise ValueError("type_of_instance must be ASEL (0) or PDL (1)")

        self.type_of_instance = type_of_instance
        self.pdl_header = id_dict if type_of_instance == PDL else None
        self.asel_id_dict = id_dict if type_of_instance == ASEL else None
        self._timestamp_cursor = int(datetime(2020, 1, 1).timestamp())

        # --- Allocate raw byte arrays for each sector (all 0xFF) ---
        self.sector_bytes = [bytearray([0xFF] * SECTOR_SIZE) for _ in range(total_num_of_sectors)]

        # --- Allocate sector dicts ---
        self.sector_dict = []
        for idx in range(self.total_num_of_sectors):
            info_dict = {
                "magic": {},
                "control": {},
                "instance_type": self.type_of_instance,
                "id_cache": {} if self.type_of_instance == ASEL else None,
                "id_info": {"id": None, "size": None} if self.type_of_instance == PDL else None,
                "sector_index": idx,
                "num_events": {},
                "ts_first": {},
                "ts_last": {},
                "crc": {},
            }
            sector_dict = {
                "headers": [],
                "payloads": [],
                "metadatas": {},
                "info_dict": info_dict,
            }
            self.sector_dict.append(sector_dict)

        # Ensure they all start erased
        self.clear_all()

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
            raw_id = self.pdl_header["id"] if self.pdl_header else 0
            eid = str(parse_id_suffix(raw_id)) if self.pdl_header else '0'
            size = int(self.pdl_header["size"]) if self.pdl_header else 0
            accumulated = 0
            while accumulated <= total_payload_length and size > 0:
                payload = generate_random_payload(size)
                events.append({"ID": eid, "size": str(size), "payload": payload})
                accumulated += size
            print(f"[PDL] Events Target payload length: {total_payload_length}")
            print(f"[PDL] Events Reached payload length: {accumulated}")
            return events

        # --- ASEL path ---
        zero_ids = [i for i, s in self.asel_id_dict.items() if s == 0]
        nonzero_ids = [i for i, s in self.asel_id_dict.items() if isinstance(s, int) and s > 0]

        for _ in range(num_zero_sized_events):
            if not zero_ids:
                print("Warning: Not enough zero-sized IDs available")
                break
            zid = random.choice(zero_ids)
            events.append({"ID": str(zid), "size": '0', "payload": b''})

        accumulated = 0
        while accumulated <= total_payload_length and nonzero_ids:
            eid = random.choice(nonzero_ids)
            size = int(self.asel_id_dict[eid])
            payload = generate_random_payload(size)
            events.append({"ID": str(eid), "size": str(size), "payload": payload})
            accumulated += size

        random.shuffle(events)
        print(f"Events Target payload length: {total_payload_length}")
        print(f"Events Reached payload length: {accumulated}")
        return events

    def generate_event_structs(self, events, struct_name="event_t"):
        """
        Generate C code for an array of structs with payload pointers.
        :param events: list of dicts like {"ID": "1", "size": "3", "payload": [0xAA, 0xBB]}
        :param struct_name: name of the typedef'd struct
        :return: string containing C code
        """

        # --- Subfunction: normalize dict values ---
        def normalize_event(e):
            def to_u8_list(lst):
                return [int(v, 0) if isinstance(v, str) else int(v) for v in lst]

            eid = int(e["ID"], 0) if isinstance(e["ID"], str) else int(e["ID"])
            payload = to_u8_list(e["payload"])
            size = int(e["size"], 0) if isinstance(e["size"], str) else int(e["size"])
            if size != len(payload):
                size = len(payload)  # trust payload length
            return {"id": eid, "size": size, "payload": payload}

        # --- Normalize all events ---
        norm = [normalize_event(e) for e in events]

        # --- Build C code ---
        lines = []
        lines.append('#include <stdint.h>')
        lines.append('')
        for i, e in enumerate(norm):
            bytes_hex = ", ".join(f"0x{b:02X}" for b in e["payload"])
            lines.append(f"static const uint8_t payload_{i}[] = {{ {bytes_hex} }};")

        lines.append('')
        lines.append(f"const {struct_name} events[] = {{")
        for i, e in enumerate(norm):
            lines.append(f"    {{ .id = {e['id']}, .size = {e['size']}, .payload = (uint8_t*)payload_{i} }},")
        lines.append("};")
        lines.append(f"const size_t events_count = sizeof(events)/sizeof(events[0]);")

        return "\n".join(lines)









    def export_events_header(self, events, filepath):
        """Write events into a C header file containing ASEL_Event definitions."""
        filepath = Path(filepath)
        filepath.parent.mkdir(parents=True, exist_ok=True)
        guard = filepath.stem.upper() + '_H'

        def normalise_payload(payload, declared_size):
            data = payload or b''
            if not isinstance(data, (bytes, bytearray)):
                data = bytes(data)
            data = bytes(data)
            if len(data) > declared_size:
                return data[:declared_size]
            if len(data) < declared_size:
                return data + bytes([0xFF]) * (declared_size - len(data))
            return data

        id_set = set(int(key) for key in self.asel_id_dict.keys())
        for ev in events:
            parsed_id = parse_id_suffix(ev.get('ID'))
            if parsed_id:
                id_set.add(int(parsed_id))

        enum_lines = [f"    ASEL_ID_{key} = {key}," for key in sorted(id_set)]

        payload_blocks = []
        event_lines = []
        for idx, ev in enumerate(events):
            event_id = parse_id_suffix(ev.get('ID')) or 0

            size = int(ev.get('size') or 0)
            payload = normalise_payload(ev.get('payload'), size)
            if size == 0:
                payload_name = 'NULL'
            else:
                payload_name = f'payload_{idx}'
                bytes_list = ', '.join(f'0x{byte:02X}' for byte in payload)
                payload_blocks.append(f'static uint8_t {payload_name}[] = {{{bytes_list}}};')
            enum_name = f'ASEL_ID_{event_id}' if event_id in id_set else str(event_id)
            event_lines.append(f'    {{ {enum_name}, {size}, {payload_name} }},')

        header_lines = [
            f'#ifndef {guard}',
            f'#define {guard}',
            '',
            '#include <stdint.h>',
            '#include <stddef.h>',
            '',
            'typedef struct {',
            '    uint8_t  id;',
            '    uint8_t  size;',
            '    uint8_t* payload;',
            '} ASEL_Event;',
            '',
            'typedef enum {',
        ]
        header_lines.extend(enum_lines)
        header_lines.append('} ASEL_Id;')
        header_lines.append('')
        header_lines.extend(payload_blocks)
        if payload_blocks:
            header_lines.append('')
        header_lines.append('static const ASEL_Event events_to_upload[] = {')
        header_lines.extend(event_lines)
        header_lines.append('};')
        header_lines.append('')
        header_lines.append('static const size_t events_to_upload_count = sizeof(events_to_upload) / sizeof(events_to_upload[0]);')
        header_lines.append('')
        header_lines.append(f'#endif /* {guard} */')
        filepath.write_text("\n".join(header_lines) + "\n", encoding='utf-8')



    # ---------- Helpers ----------


    # ---------- Sector Fillers ----------
    def fullfill_1_sector_ASEL(self, sector_index, conc_sector_index, leave_opened, events):
        if sector_index < 0 or sector_index >= len(self.sector_dict):
            return 0
        sector = self.sector_dict[sector_index]
        sector.setdefault('headers', [])
        sector.setdefault('payloads', [])
        sector.setdefault('metadatas', {})
        sector.setdefault('info_dict', {})

        # Capacity for headers + payloads (info footer is reserved)
        full_capacity = SECTOR_SIZE - INFO_TOTAL_SIZE
        capacity_limit = full_capacity if not leave_opened else full_capacity // 2

        def used_header_bytes():
            return len(sector['headers']) * ASEL_HEADER_SIZE

        def used_payload_bytes():
            return sum(len(p) for p in sector['payloads'])

        def available_bytes():
            return capacity_limit - used_header_bytes() - used_payload_bytes()

        def compute_id_cache(headers):
            cache = bytearray([0xFF] * ID_CACHE_SIZE)
            for hdr in headers:
                raw_id = hdr.get('ID') if isinstance(hdr, dict) else None
                idx = parse_id_suffix(raw_id)
                if 0 <= idx < ID_CACHE_SIZE * 8:
                    byte = idx // 8
                    bit = idx % 8
                    cache[byte] &= ~(1 << bit)
            return bytes(cache)

        def get_random_timestamp():
            increment = random.randint(1, 10 * 24 * 60 * 60)
            self._timestamp_cursor = (self._timestamp_cursor + increment) & 0xFFFFFFFF
            return self._timestamp_cursor

        written, ts_first, ts_last = 0, None, None
        for ev in events:
            payload = ev.get('payload', b'')
            if not isinstance(payload, (bytes, bytearray)):
                payload = bytes(payload)
            declared_size = int(ev.get('size', len(payload)) or 0)
            if len(payload) > declared_size:
                payload = payload[:declared_size]
            elif len(payload) < declared_size:
                payload = payload + b'\xFF' * (declared_size - len(payload))

            need = ASEL_HEADER_SIZE + declared_size
            if available_bytes() < need:
                break

            timestamp = get_random_timestamp()
            hdr = {
                'ID': str(ev.get('ID')),
                'size': declared_size,
                'timestamp': timestamp,
            }
            sector['headers'].append(hdr)
            sector['payloads'].append(payload)
            written += 1
            ts_last = timestamp
            if ts_first is None:
                ts_first = timestamp

        info = sector['info_dict']
        info['magic'] = MAGIC_NUM
        info['control'] = 0x00 if leave_opened else 0xFF
        info['instance_type'] = ASEL
        info['id_cache'] = compute_id_cache(sector['headers'])
        info['sector_index'] = conc_sector_index
        info['num_events'] = len(sector['headers'])
        info['ts_first'] = ts_first
        info['ts_last'] = ts_last
        info['crc'] = 0
        return written


    def fullfill_1_sector_PDL(self, sector_index, conc_sector_index, leave_opened, events):
        if sector_index < 0 or sector_index >= len(self.sector_dict):
            return 0
        sector = self.sector_dict[sector_index]
        sector.setdefault('headers', [])   # unused in PDL, kept for symmetry
        sector.setdefault('payloads', [])
        sector.setdefault('metadatas', {})
        sector.setdefault('info_dict', {})

        # Capacity for payloads only (no headers in PDL)
        full_capacity = SECTOR_SIZE - INFO_TOTAL_SIZE
        capacity_limit = full_capacity if not leave_opened else full_capacity // 2

        def used_payload_bytes():
            return sum(len(p) for p in sector['payloads'])

        def available_bytes():
            return capacity_limit - used_payload_bytes()

        def get_random_timestamp():
            increment = random.randint(1, 10 * 24 * 60 * 60)
            self._timestamp_cursor = (self._timestamp_cursor + increment) & 0xFFFFFFFF
            return self._timestamp_cursor

        written, ts_first, ts_last = 0, None, None
        ids_in_sector = []
        for ev in events:
            payload = ev.get('payload', b'')
            if not isinstance(payload, (bytes, bytearray)):
                payload = bytes(payload)
            declared_size = int(ev.get('size', len(payload)) or 0)
            if available_bytes() < declared_size:
                break
            if len(payload) > declared_size:
                payload = payload[:declared_size]
            elif len(payload) < declared_size:
                payload = payload + b'\xFF' * (declared_size - len(payload))
            sector['payloads'].append(payload)
            ids_in_sector.append(str(ev.get('ID')))
            written += 1
            ts_last = get_random_timestamp()
            if ts_first is None:
                ts_first = ts_last

        info = sector['info_dict']
        info['magic'] = MAGIC_NUM
        info['control'] = 0x00 if leave_opened else 0xFF
        info['instance_type'] = PDL
        info['id_info']['id'] = parse_id_suffix(self.pdl_header['id']) if self.pdl_header else 0
        info['id_info']['size'] = int(self.pdl_header['size']) if self.pdl_header else 0
        info['sector_index'] = conc_sector_index
        info['num_events'] = len(sector['payloads'])
        info['ts_first'] = ts_first
        info['ts_last'] = ts_last
        info['crc'] = 0
        return written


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
            index_to_write = i & 0xFF
            is_last_write = (i == writes_needed - 1)
            sector_leave_opened = bool(leave_last_opened and is_last_write)

            # If we've wrapped at least once, clear the sector before reusing
            if i >= total:
                self.clear_sector(sector_index)

            # Slice remaining events for this sector
            remaining_events = events[event_pointer:]
            written = fill_fn(sector_index,index_to_write, sector_leave_opened, remaining_events)
            results[sector_index] = written

            # Advance pointer
            event_pointer += written

            if event_pointer >= len(events) and i < writes_needed - 1:
                print(f"⚠️ Warning: Ran out of events at sector {sector_index}, "
                      f"but still {writes_needed - i - 1} sector writes left in plan.")
                break

        return results

    def fill_ASEL(self):
        """Flatten all ASEL sectors and validate layout."""
        if self.type_of_instance != ASEL:
            raise ValueError("fill_ASEL is only valid for ASEL type")

        results = {}
        for sector_index in range(min(self.total_num_of_sectors,self.num_of_sectors_to_fill)):
            remaining, ok = self.generate_flat_sector_ASEL(sector_index)
            results[sector_index] = (remaining, ok)
            if not ok:
                print(f"⚠️ Overlap detected in ASEL sector {sector_index}")
        return results

    def fill_PDL(self):
        """
        Flatten all PDL sectors into self.sector_bytes using generate_flat_sector_PDL.
        Calls generate_flat_sector_PDL() for each sector and checks that
        payloads and footer do not overlap.

        Returns:
            dict: mapping {sector_index: (remaining_bytes, ok_no_overlap)}
                where ok_no_overlap is True if the sector was flattened
                correctly with no overlap, False otherwise.
        """
        if self.type_of_instance != PDL:
            raise ValueError("fill_PDL is only valid for PDL type")

        results = {}
        for sector_index in range(min(self.total_num_of_sectors,self.num_of_sectors_to_fill)):
            remaining, ok = self.generate_flat_sector_PDL(sector_index)
            results[sector_index] = (remaining, ok)
            if not ok:
                print(f"⚠️ Overlap detected in sector {sector_index}")
        return results

    def generate_flat_sector_ASEL(self, sector_index):
        """Flatten a single ASEL sector into raw bytes with headers and payloads."""
        if self.type_of_instance != ASEL:
            raise ValueError("generate_flat_sector_ASEL is only valid for ASEL type")
        if sector_index < 0 or sector_index >= self.total_num_of_sectors:
            print("Invalid sector index")
            return SECTOR_SIZE, False

        # Erase sector
        self.sector_bytes[sector_index][:] = b"\xFF" * SECTOR_SIZE

        # Reserve footer
        if not self.write_info_footer(sector_index):
            return SECTOR_SIZE, False

        footer_base = SECTOR_SIZE - INFO_TOTAL_SIZE
        header_offset = 0
        payload_cursor = footer_base
        overlapped = False

        sector = self.sector_dict[sector_index]
        headers = sector.get("headers", [])
        payloads = sector.get("payloads", [])

        if len(headers) != len(payloads):
            print(f"⚠️ Header/payload mismatch in sector {sector_index}")
            overlapped = True

        pair_count = min(len(headers), len(payloads))
        for idx in range(pair_count):
            hdr = headers[idx] or {}
            raw_payload = payloads[idx] or b""

            mod_id = parse_id_suffix(hdr.get("ID")) & 0xFF
            declared_size = int(hdr.get("size", len(raw_payload)) or 0) & 0xFFFF
            timestamp = int(hdr.get("timestamp", 0) or 0) & 0xFFFFFFFF

            header_bytes = struct.pack("<BHI", mod_id, declared_size, timestamp)

            if header_offset + ASEL_HEADER_SIZE > payload_cursor:
                overlapped = True
                break

            self.sector_bytes[sector_index][header_offset:header_offset + ASEL_HEADER_SIZE] = header_bytes
            header_offset += ASEL_HEADER_SIZE

            payload_bytes = bytes(raw_payload)
            if len(payload_bytes) < declared_size:
                payload_bytes = payload_bytes + b"\xFF" * (declared_size - len(payload_bytes))
            elif len(payload_bytes) > declared_size:
                payload_bytes = payload_bytes[:declared_size]

            start = payload_cursor - declared_size
            if start < header_offset:
                overlapped = True
                break

            self.sector_bytes[sector_index][start:payload_cursor] = payload_bytes
            payloads[idx] = payload_bytes
            payload_cursor = start

        if header_offset > payload_cursor:
            overlapped = True

        remaining = max(0, payload_cursor - header_offset)
        info_dict = self.sector_dict[sector_index].get("info_dict", {})
        if isinstance(info_dict, dict) and info_dict.get("control") != 0x00:
            self.update_sector_crc(sector_index)
        else:
            # Open sector -> leave CRC as 0xFFFFFFFF
            self.sector_bytes[sector_index][SECTOR_SIZE - 4:SECTOR_SIZE] = b"\xFF" * 4
            if isinstance(info_dict, dict):
                info_dict["crc"] = None
        return remaining, not overlapped

    def generate_flat_sector_PDL(self, sector_index):
        """
        Flatten a PDL sector into self.sector_bytes[sector_index]:
        1) Write footer at SECTOR_SIZE - INFO_TOTAL_SIZE
        2) Write payloads from offset 0, back-to-back
        3) Validate no overlap with footer

        Returns:
            (int, bool): (remaining_bytes_before_footer, ok_no_overlap)
        """
        if self.type_of_instance != PDL:
            raise ValueError("generate_flat_sector_PDL is only valid for PDL type")
        if sector_index < 0 or sector_index >= self.total_num_of_sectors:
            print("Invalid sector index")
            return SECTOR_SIZE, False

        # Erase whole sector
        self.sector_bytes[sector_index][:] = b"\xFF" * SECTOR_SIZE

        # 1) Write footer first
        footer_ok = self.write_info_footer(sector_index)
        if not footer_ok:
            # Footer must occupy exactly INFO_TOTAL_SIZE
            return SECTOR_SIZE, False

        footer_base = SECTOR_SIZE - INFO_TOTAL_SIZE
        offset = 0
        overlapped = False

        # 2) Write payloads sequentially from 0 (no headers in PDL)
        for idx, payload in enumerate(self.sector_dict[sector_index]["payloads"]):
            payload_bytes = bytes(payload)
            size = len(payload_bytes)
            # Would this payload overlap the footer?
            if offset + size > footer_base:
                overlapped = True
                break
            self.sector_bytes[sector_index][offset:offset + size] = payload_bytes
            self.sector_dict[sector_index]["payloads"][idx] = payload_bytes
            offset += size

        # 3) Validate / compute remaining
        remaining = max(0, footer_base - offset)
        ok = (not overlapped)
        info_dict = self.sector_dict[sector_index].get("info_dict", {})
        if isinstance(info_dict, dict) and info_dict.get("control") != 0x00:
            self.update_sector_crc(sector_index)
        else:
            self.sector_bytes[sector_index][SECTOR_SIZE - 4:SECTOR_SIZE] = b"\xFF" * 4
            if isinstance(info_dict, dict):
                info_dict["crc"] = None
        return remaining, ok


    def write_info_footer(self, sector_index):
        """
        Serialize info_dict into self.sector_bytes[sector_index] starting at
        offset SECTOR_SIZE - INFO_TOTAL_SIZE in this exact order/sizes (LE):
        magic devider:  2 byte
        control:        1 byte
        instance_type:  1 byte
        id_cache/id_info:  16 bytes (ASEL: id_cache; PDL: id_info [ID + size + padding])
        sector_index:   1 byte
        num_events:     2 bytes
        ts_first:       4 bytes
        ts_last:        4 bytes
        crc:            4 bytes
        Total:          35 bytes
        
        Returns:
            bool: True if all INFO_TOTAL_SIZE bytes were written, False otherwise.
        """
        if sector_index < 0 or sector_index >= self.total_num_of_sectors:
            raise IndexError("sector_index out of range")

        buf = self.sector_bytes[sector_index]
        base = SECTOR_SIZE - INFO_TOTAL_SIZE
        # Erase footer region first
        buf[base:SECTOR_SIZE] = b"\xFF" * INFO_TOTAL_SIZE

        info = self.sector_dict[sector_index]["info_dict"]

        magic          = int(info.get("magic", 0)) & 0xFFFF
        control        = int(info.get("control", 0xFF)) & 0xFF
        instance_type  = int(info.get("instance_type", self.type_of_instance)) & 0xFF

        id_field = bytearray([0xFF] * ID_CACHE_SIZE)
        if self.type_of_instance == ASEL:
            id_cache = info.get("id_cache")
            if isinstance(id_cache, (bytes, bytearray)):
                length = min(len(id_cache), ID_CACHE_SIZE)
                id_field[:length] = id_cache[:length]
            elif isinstance(id_cache, int):
                id_field[:2] = struct.pack("<H", id_cache & 0xFFFF)
            elif isinstance(id_cache, str):
                try:
                    raw = bytes.fromhex(id_cache)
                    length = min(len(raw), ID_CACHE_SIZE)
                    id_field[:length] = raw[:length]
                except ValueError:
                    pass
        else:  # PDL
            id_info = info.get("id_info") or {}
            pdl_id = parse_id_suffix(id_info.get("id")) & 0xFF
            pdl_size = int(id_info.get("size", 0) or 0) & 0xFFFF
            id_field[0] = pdl_id
            id_field[1:3] = struct.pack("<H", pdl_size)
        id_field = bytes(id_field)

        sector_idx     = int(info.get("sector_index", sector_index)) & 0xFF
        num_events     = int(info.get("num_events", 0)) & 0xFFFF
        ts_first       = int(info.get("ts_first", 0) or 0) & 0xFFFFFFFF
        ts_last        = int(info.get("ts_last", 0) or 0) & 0xFFFFFFFF
        crc            = int(info.get("crc", 0)) & 0xFFFFFFFF

        # Pack in order (little-endian)
        payload = bytearray()
        payload += struct.pack("<H", magic)
        payload += struct.pack("<B", control)
        payload += struct.pack("<B", instance_type)
        payload += id_field
        payload += struct.pack("<B", sector_idx)
        payload += struct.pack("<H", num_events)
        payload += struct.pack("<I", ts_first)
        payload += struct.pack("<I", ts_last)
        payload += struct.pack("<I", crc)

        # Validate payload size to occupy the reserved footer area exactly
        if len(payload) != INFO_TOTAL_SIZE:
            return False

        # Write into footer region
        buf[base:base + INFO_TOTAL_SIZE] = payload
        return True


    # ---------- Maintenance ----------
    def clear_sector(self, sector_index):
        if sector_index < 0 or sector_index >= len(self.sector_dict):
            print("Invalid sector index")
            return False

        # Reset raw bytes to 0xFF
        self.sector_bytes[sector_index][:] = [0xFF] * SECTOR_SIZE

        # Reset dict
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

    def build_binary_image(self):
        """Return a copy of the current sectors concatenated into a bytes image."""
        return b"".join(bytes(sector) for sector in self.sector_bytes)

    def update_sector_crc(self, sector_index):
        if sector_index < 0 or sector_index >= self.total_num_of_sectors:
            raise IndexError("sector_index out of range")
        sector = self.sector_bytes[sector_index]
        crc = zlib.crc32(sector[:-4]) & 0xFFFFFFFF
        struct.pack_into("<I", sector, SECTOR_SIZE - 4, crc)
        info = self.sector_dict[sector_index].get("info_dict", {})
        if isinstance(info, dict):
            info["crc"] = crc
        return crc


