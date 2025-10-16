"""Object-oriented FCB parser skeleton.

This module mirrors the generator's responsibilities in reverse, providing
deterministic validation and rich error reporting for both ASEL and PDL
sectors. All parsing logic is intentionally left unimplemented for now, so the
structure can be reviewed and agreed upon before filling in the details.
"""

from __future__ import annotations

import enum
from dataclasses import dataclass
from typing import Dict, List, Optional, Sequence, Tuple, Union
import struct
import zlib


# Shared constants (kept aligned with generator definitions)
SECTOR_SIZE = 4096
ID_CACHE_SIZE = 16
INFO_TOTAL_SIZE = 39
ASEL_HEADER_SIZE = 12

# Instance types
ASEL = 0
PDL = 1


class ParserErrorCode(enum.Enum):
    """Enumerates the validation issues the parser can flag."""

    OK = 0
    SECTOR_SIZE_MISMATCH = enum.auto()
    STRUTURE_EMPTY_SECTOR_MISSMATCH= enum.auto()
    STRUCTURE_SECTOR_INDEX_MISSMATCH= enum.auto()
    INFO_REGION_OVERFLOW = enum.auto()
    INFO_REGION_UNDERSIZED = enum.auto()
    INFO_CHECKSUM_INVALID = enum.auto()
    INFO_CTRL_INVALID = enum.auto()
    INFO_INSTANCE_MISMATCH = enum.auto()
    INFO_IDCACHE_FORBIDDEN = enum.auto()
    INFO_IDINFO_INCOMPLETE = enum.auto()
    INFO_TIMESTAMP_ORDER = enum.auto()
    INFO_NUM_EVENTS_MISMATCH = enum.auto()
    HEADER_PAYLOAD_OVERLAP = enum.auto()
    HEADER_ALIGNMENT_ERROR = enum.auto()
    HEADER_ID_OUT_OF_RANGE = enum.auto()
    HEADER_SIZE_INVALID = enum.auto()
    PAYLOAD_OUT_OF_RANGE = enum.auto()
    PAYLOAD_GAP_CORRUPTED = enum.auto()
    PAYLOAD_OVERLAP = enum.auto()
    PDL_PAYLOAD_OVERFLOW = enum.auto()
    PDL_PAYLOAD_UNDERFLOW = enum.auto()
    PDL_ID_MISMATCH = enum.auto()
    RESERVED_FIELD_NON_FF = enum.auto()
    EMPTY_SECTOR_SEQUENCE_ERROR = enum.auto()
    EMPTY_SECTOR_UNEXPECTED_DATA = enum.auto()
    UNKNOWN_ERROR = enum.auto()


@dataclass
class ParserFinding:
    code: ParserErrorCode
    message: str
    detail: Optional[Dict[str, Union[int, str]]] = None


class FCBParser:
    """High-level parser facade mirroring generator outputs."""

    def __init__(self, sector_size: int = SECTOR_SIZE):
        self.sector_size = sector_size
        self._reference_dict_list: Optional[List[Dict[str, object]]] = None
        self._reference_events: Optional[List[Dict[str, object]]] = None
        self._sectors: List[bytes] = []
        self._total_num_sectors: int = 0
        self._num_active_sectors: int = 0
        self._parsed_sectors: List[Dict[str, object]] = []
        self.findings: List[ParserFinding] = []
        self.first_sector: Optional[int] = None
        self.last_sector: Optional[int] = None


    
    def check_empty_sectors(self) -> None:

        res = True

        def footer_is_empty(sector: bytes) -> bool:
            return sector.endswith(b'\xFF' * INFO_TOTAL_SIZE)

        for idx, sector in enumerate(self._sectors):
            if footer_is_empty(sector):
                # Found first empty sector
                for j in range(idx + 1, self._total_num_sectors):
                    if not footer_is_empty(self._sectors[j]):
                        res = False
                        self.findings[j].append(
                            ParserFinding(
                                ParserErrorCode.STRUTURE_EMPTY_SECTOR_MISSMATCH,
                                "Found a sector that is not empty after an empty sector"
                            )
                        )
                return idx, res  # return first empty index - 1

            # If we never hit an empty footer → all are active
        return self._total_num_sectors, res

    def _record_sector_finding(self, sector_index: int, finding: ParserFinding) -> None:
        """Append a finding to the sector-specific bucket, falling back to global list."""

        target: Optional[Sequence[ParserFinding]]
        try:
            target = self.findings[sector_index]
        except (IndexError, TypeError):
            target = None
        if isinstance(target, list):
            target.append(finding)
        else:
            self.findings.append(finding)

    # ------------------------------------------------------------------
    # Primary parsing entrypoints (implementation intentionally deferred)
    # ------------------------------------------------------------------

    def _create_sector_shell(
        self, idx: int, instance_type: Optional[int]
    ) -> Dict[str, object]:
        info_dict = {
            "control": {},
            "instance_type": instance_type,
            "id_cache": {},
            "id_info": {"id": None, "size": None},
            "sector_index": idx,
            "num_events": {},
            "ts_first": {},
            "ts_last": {},
            "crc": {},
        }
        return {
            "headers": [],
            "payloads": [],
            "metadatas": {},
            "info_dict": info_dict,
        }
    def parse_info(
        self,
        sector: bytes,
        sector_index: int,
        info_dict: Dict[str, object],
        instance_hint: Optional[int] = None,
    ) -> None:
        """Extract and validate the info/footer block for a sector."""
    
        findings = self.findings

        # Basic size checks
        actual_len = len(sector)
        if actual_len != self.sector_size:
            findings.append(
                ParserFinding(
                    ParserErrorCode.SECTOR_SIZE_MISMATCH,
                    "Sector length differs from configured size",
                    {"expected": self.sector_size, "actual": actual_len},
                )
            )

        if actual_len < INFO_TOTAL_SIZE:
            findings.append(
                ParserFinding(
                    ParserErrorCode.INFO_REGION_UNDERSIZED,
                    "Sector too small to contain info footer",
                    {"sector_length": actual_len},
                )
            )
            return

        footer = sector[-INFO_TOTAL_SIZE:]

        # Parse fixed layout
        idx_offset = 4 + ID_CACHE_SIZE

        magic_devider = struct.unpack_from("<H", footer, 0)[0]
        control = footer[2]
        instance_type_raw = footer[3]
        id_block = footer[4 : 4 + ID_CACHE_SIZE]
        sector_idx = footer[idx_offset]
        num_events_raw = struct.unpack_from("<H", footer, idx_offset + 1)[0]
        payload_offset = struct.unpack_from("<I", footer, idx_offset + 3)[0]
        ts_first = struct.unpack_from("<I", footer, idx_offset + 7)[0]
        ts_last = struct.unpack_from("<I", footer, idx_offset + 11)[0]
        crc = struct.unpack_from("<I", footer, idx_offset + 15)[0]

        instance_type = instance_type_raw
        if instance_type not in (ASEL, PDL) and instance_hint in (ASEL, PDL):
            instance_type = instance_hint

        info_dict["magic"] = magic_devider
        info_dict["control"] = control
        info_dict["instance_type"] = instance_type
        info_dict["sector_index"] = sector_idx
        info_dict["payload_offset"] = payload_offset
        info_dict["num_events"] = (
            None if num_events_raw in (0xFFFF, 0xFFFFFFFF) else num_events_raw
        )
        info_dict["ts_first"] = ts_first if ts_first != 0 else None
        info_dict["ts_last"] = ts_last if ts_last != 0 else None
        info_dict["crc"] = crc

        # Instance/type specific handling
        if instance_type == 0:  # ASEL
            info_dict["id_cache"] = bytes(id_block)
            info_dict["id_info"] = None
        elif instance_type == 1:  # PDL
            pdl_id = id_block[0]
            pdl_size = struct.unpack_from("<H", id_block, 1)[0]
            info_dict["id_cache"] = None
            info_dict["id_info"] = {"id": pdl_id, "size": pdl_size}
            reserved = id_block[4:]
            if any(b != 0xFF for b in reserved):
                findings.append(
                    ParserFinding(
                        ParserErrorCode.RESERVED_FIELD_NON_FF,
                        "PDL ID info reserved bytes not erased",
                        {"offset": idx_offset - ID_CACHE_SIZE + 3},
                    )
                )
        else:
            findings.append(
                ParserFinding(
                    ParserErrorCode.INFO_INSTANCE_MISMATCH,
                    "Unknown instance_type in footer",
                    {"value": instance_type_raw},
                )
            )

        # Validate timestamps ordering when available
        ts_first_val = info_dict.get("ts_first")
        ts_last_val = info_dict.get("ts_last")
        if (
            ts_first_val is not None
            and ts_last_val is not None
            and ts_last_val < ts_first_val
        ):
            findings.append(
                ParserFinding(
                    ParserErrorCode.INFO_TIMESTAMP_ORDER,
                    "ts_last precedes ts_first",
                    {"ts_first": ts_first_val, "ts_last": ts_last_val},
                )
            )

        # Validate sector index alignment

        # Validate CRC placeholder encoding (generator currently writes sentinel values)
        if control == 0x00:  # closed sector
            if crc not in (0,):
                findings.append(
                    ParserFinding(
                        ParserErrorCode.INFO_CHECKSUM_INVALID,
                        "Closed sector CRC should be zero (placeholder)",
                        {"value": crc},
                    )
                )
        elif control == 0xFF:  # open sector
            if crc != 0xFFFFFFFF:
                findings.append(
                    ParserFinding(
                        ParserErrorCode.RESERVED_FIELD_NON_FF,
                        "Open sector should keep CRC erased (0xFFFFFFFF)",
                        {"value": crc},
                    )
                )
        else:
            findings.append(
                ParserFinding(
                    ParserErrorCode.INFO_CTRL_INVALID,
                    "Invalid control byte in footer",
                    {"bad value": control},
                )
            )


    def _parse_sector(
        self,
        sector: bytes,
        sector_index: int,
        sector_dict: Dict[str, object],
        instance_hint: Optional[int],
    ) -> None:
        info_dict = sector_dict.get("info_dict", {}) or {}
        inferred_type = info_dict.get("instance_type")
        effective_type = inferred_type if inferred_type in (ASEL, PDL) else instance_hint

        if effective_type == PDL:
            self.parse_sector_pdl(sector, sector_index, sector_dict)
        elif effective_type == ASEL:
            self.parse_sector_asel(sector, sector_index, sector_dict)
        else:
            self._record_sector_finding(
                sector_index,
                ParserFinding(
                    ParserErrorCode.INFO_INSTANCE_MISMATCH,
                    "Unable to determine sector instance type for payload parsing",
                    {"inferred": inferred_type, "hint": instance_hint},
                ),
            )


    def parse_sector_pdl(
        self,
        sector: bytes,
        sector_index: int,
        sector_dict: Dict[str, object],
    ) -> None:
        """Parse a PDL sector (payload-only layout)."""

        info = sector_dict.get("info_dict", {}) or {}
        payload_list: List[bytes] = []
        sector_dict["payloads"] = payload_list
        meta = sector_dict.setdefault("metadatas", {})

        payload_capacity = self.sector_size - INFO_TOTAL_SIZE
        payload_region = sector[:payload_capacity]

        num_events = int(info.get("num_events") or 0)
        id_info = info.get("id_info") or {}
        payload_size = int(id_info.get("size") or 0)

        control = info.get("control")

        if num_events <= 0 or payload_size <= 0:
            if num_events > 0 and payload_size <= 0:
                self._record_sector_finding(
                    sector_index,
                    ParserFinding(
                        ParserErrorCode.PDL_PAYLOAD_UNDERFLOW,
                        "Invalid PDL payload size",
                        {"payload_size": payload_size, "num_events": num_events},
                    ),
                )
            elif num_events == 0 and any(b != 0xFF for b in payload_region):
                self._record_sector_finding(
                    sector_index,
                    ParserFinding(
                        ParserErrorCode.EMPTY_SECTOR_UNEXPECTED_DATA,
                        "Non-blank data in PDL payload region with zero events",
                        {"non_ff_bytes": sum(1 for b in payload_region if b != 0xFF)},
                    ),
                )
            meta["parsed_events"] = 0
            meta["event_size"] = payload_size
            return

        max_events_possible = payload_capacity // payload_size
        parsed_events = min(num_events, max_events_possible)

        if parsed_events < num_events:
            self._record_sector_finding(
                sector_index,
                ParserFinding(
                    ParserErrorCode.PDL_PAYLOAD_UNDERFLOW,
                    "Sector does not contain all declared PDL payloads",
                    {
                        "declared_events": num_events,
                        "available_events": parsed_events,
                        "payload_size": payload_size,
                    },
                ),
            )

        offset = 0
        for _ in range(parsed_events):
            end = offset + payload_size
            chunk = bytes(payload_region[offset:end])
            payload_list.append(chunk)
            offset = end

        trailing = payload_region[offset:]
        if any(b != 0xFF for b in trailing):
            self._record_sector_finding(
                sector_index,
                ParserFinding(
                    ParserErrorCode.PDL_PAYLOAD_OVERFLOW,
                    "Unexpected data beyond declared PDL payloads",
                    {"trailing_bytes": len(trailing)},
                ),
            )

        meta["parsed_events"] = parsed_events
        meta["event_size"] = payload_size
        meta["padding_bytes"] = len(trailing)


    
    def parse_sector_asel(
        self,
        sector: bytes,
        sector_index: int,
        sector_dict: Dict[str, object],
    ) -> None:
        """Parse an ASEL sector (header + payload interleaving)."""

        info = sector_dict.get("info_dict", {}) or {}
        meta = sector_dict.setdefault("metadatas", {})

        payload_capacity = self.sector_size - INFO_TOTAL_SIZE
        control = int(info.get("control") or 0)
        payload_expected = int(info.get("payload_offset") or payload_capacity)
        payload_expected = max(0, min(payload_expected, payload_capacity))

        declared_events_raw = info.get("num_events")
        declared_events = (
            int(declared_events_raw)
            if isinstance(declared_events_raw, int) and declared_events_raw >= 0
            else None
        )

        if declared_events == 0 and payload_expected == payload_capacity:
            active_region = sector[:payload_capacity]
            if any(b != 0xFF for b in active_region):
                self._record_sector_finding(
                    sector_index,
                    ParserFinding(
                        ParserErrorCode.EMPTY_SECTOR_UNEXPECTED_DATA,
                        "Unexpected data found in empty ASEL sector",
                        {"non_ff_bytes": sum(1 for b in active_region if b != 0xFF)},
                    ),
                )
            sector_dict["headers"] = []
            sector_dict["payloads"] = []
            meta["parsed_events"] = 0
            meta["header_bytes"] = 0
            meta["payload_bytes"] = 0
            return

        header_space_events = (
            payload_expected // ASEL_HEADER_SIZE if ASEL_HEADER_SIZE else 0
        )

        if declared_events is None:
            event_budget = header_space_events
        else:
            event_budget = min(declared_events, header_space_events)

        if event_budget == 0:
            self._record_sector_finding(
                sector_index,
                ParserFinding(
                    ParserErrorCode.HEADER_PAYLOAD_OVERLAP,
                    "ASEL headers overlap payload region",
                    {"declared_events": declared_events or 0},
                ),
            )
            sector_dict["headers"] = []
            sector_dict["payloads"] = []
            meta["parsed_events"] = 0
            meta["header_bytes"] = 0
            meta["payload_bytes"] = 0
            return

        if declared_events is not None and declared_events > header_space_events:
            self._record_sector_finding(
                sector_index,
                ParserFinding(
                    ParserErrorCode.INFO_NUM_EVENTS_MISMATCH,
                    "Declared events exceed header capacity",
                    {"declared": declared_events, "max": header_space_events},
                ),
            )

        header_entries: List[Dict[str, int]] = []
        payload_cursor_check = payload_capacity

        for idx in range(event_budget):
            start = idx * ASEL_HEADER_SIZE
            end = start + ASEL_HEADER_SIZE
            header_bytes = sector[start:end]
            if len(header_bytes) < ASEL_HEADER_SIZE:
                self._record_sector_finding(
                    sector_index,
                    ParserFinding(
                        ParserErrorCode.HEADER_ALIGNMENT_ERROR,
                        "Incomplete ASEL header encountered",
                        {"header_index": idx},
                    ),
                )
                break
            if header_bytes == bytes([0xFF]) * ASEL_HEADER_SIZE:
                self._record_sector_finding(
                    sector_index,
                    ParserFinding(
                        ParserErrorCode.EMPTY_SECTOR_UNEXPECTED_DATA,
                        "Erased header encountered before declared count",
                        {"header_index": idx},
                    ),
                )
                break

            module_id, declared_size, timestamp = struct.unpack("<III", header_bytes)

            if module_id >= ID_CACHE_SIZE * 8:
                self._record_sector_finding(
                    sector_index,
                    ParserFinding(
                        ParserErrorCode.HEADER_ID_OUT_OF_RANGE,
                        "ASEL header ID outside cache range",
                        {"header_index": idx, "module_id": module_id},
                    ),
                )

            if declared_size > payload_capacity:
                self._record_sector_finding(
                    sector_index,
                    ParserFinding(
                        ParserErrorCode.HEADER_SIZE_INVALID,
                        "ASEL payload size exceeds sector capacity",
                        {"header_index": idx, "declared_size": declared_size},
                    ),
                )
                declared_size = payload_capacity

            next_cursor = payload_cursor_check - declared_size
            if next_cursor < 0:
                self._record_sector_finding(
                    sector_index,
                    ParserFinding(
                        ParserErrorCode.PAYLOAD_OUT_OF_RANGE,
                        "Payload cursor underflow while validating headers",
                        {"event_index": idx, "declared_size": declared_size},
                    ),
                )
                next_cursor = 0

            min_allowed = end
            if next_cursor < min_allowed:
                self._record_sector_finding(
                    sector_index,
                    ParserFinding(
                        ParserErrorCode.HEADER_PAYLOAD_OVERLAP,
                        "Payload intersects header region",
                        {
                            "event_index": idx,
                            "next_cursor": next_cursor,
                            "min_allowed": min_allowed,
                        },
                    ),
                )

            if next_cursor < payload_expected:
                self._record_sector_finding(
                    sector_index,
                    ParserFinding(
                        ParserErrorCode.PAYLOAD_OUT_OF_RANGE,
                        "Payload cursor crossed expected payload boundary",
                        {
                            "event_index": idx,
                            "next_cursor": next_cursor,
                            "payload_expected": payload_expected,
                        },
                    ),
                )

            payload_cursor_check = next_cursor
            header_entries.append(
                {
                    "ID": str(module_id),
                    "size": declared_size,
                    "timestamp": timestamp,
                }
            )

        parsed_events = len(header_entries)
        if parsed_events == 0:
            sector_dict["headers"] = []
            sector_dict["payloads"] = []
            meta["parsed_events"] = 0
            meta["header_bytes"] = 0
            meta["payload_bytes"] = 0
            return

        if payload_cursor_check != payload_expected:
            code = (
                ParserErrorCode.PAYLOAD_OUT_OF_RANGE
                if payload_cursor_check < payload_expected
                else ParserErrorCode.PAYLOAD_GAP_CORRUPTED
            )
            self._record_sector_finding(
                sector_index,
                ParserFinding(
                    code,
                    "Payload cursor does not match footer payload offset",
                    {
                        "computed_cursor": payload_cursor_check,
                        "expected_cursor": payload_expected,
                    },
                ),
            )

        if declared_events is not None and parsed_events != declared_events:
            self._record_sector_finding(
                sector_index,
                ParserFinding(
                    ParserErrorCode.INFO_NUM_EVENTS_MISMATCH,
                    "Parsed header count differs from footer",
                    {"declared": declared_events, "parsed": parsed_events},
                ),
            )

        payload_entries: List[bytes] = [b"" for _ in range(parsed_events)]
        payload_bytes_total = 0
        payload_cursor = payload_capacity

        for idx in range(parsed_events):
            declared_size = max(int(header_entries[idx].get("size", 0)), 0)
            start = payload_cursor - declared_size
            header_offset = (idx + 1) * ASEL_HEADER_SIZE

            if start < header_offset:
                self._record_sector_finding(
                    sector_index,
                    ParserFinding(
                        ParserErrorCode.PAYLOAD_OVERLAP,
                        "ASEL payload overlaps header region",
                        {
                            "event_index": idx,
                            "declared_size": declared_size,
                            "header_offset": header_offset,
                        },
                    ),
                )
                start = max(header_offset, start)

            if start < 0:
                self._record_sector_finding(
                    sector_index,
                    ParserFinding(
                        ParserErrorCode.PAYLOAD_OUT_OF_RANGE,
                        "ASEL payload start underflows sector",
                        {"event_index": idx},
                    ),
                )
                start = 0

            chunk = sector[start:payload_cursor]
            actual_len = len(chunk)
            if actual_len < declared_size:
                self._record_sector_finding(
                    sector_index,
                    ParserFinding(
                        ParserErrorCode.PAYLOAD_OUT_OF_RANGE,
                        "ASEL payload truncated",
                        {
                            "event_index": idx,
                            "declared_size": declared_size,
                            "actual_len": actual_len,
                        },
                    ),
                )
            payload_entries[idx] = bytes(chunk)
            payload_bytes_total += actual_len
            payload_cursor = start

        gap_region = sector[(parsed_events * ASEL_HEADER_SIZE):payload_cursor]
        if any(b != 0xFF for b in gap_region):
            self._record_sector_finding(
                sector_index,
                ParserFinding(
                    ParserErrorCode.PAYLOAD_GAP_CORRUPTED,
                    "ASEL gap region contains data",
                    {"gap_bytes": len(gap_region)},
                ),
            )

        sector_dict["headers"] = header_entries
        sector_dict["payloads"] = payload_entries

        meta["parsed_events"] = parsed_events
        meta["header_bytes"] = parsed_events * ASEL_HEADER_SIZE
        meta["payload_bytes"] = payload_bytes_total
        meta["payload_cursor"] = payload_cursor
        meta["payload_gap_bytes"] = len(gap_region)




    def parse_data(
        self,
        data: Union[bytes, Sequence[bytes]],
        instance_type: Optional[int] = None,
    ) -> Dict[int, Dict[str, object]]:
        """Parse a whole memory image or list of sectors into structured data."""

        sectors: List[bytes]

        if isinstance(data, (bytes, bytearray, memoryview)):
            raw = bytes(data)
            total_len = len(raw)
            if total_len % self.sector_size != 0:
                raise ValueError(
                    f"Raw buffer length {total_len} is not aligned to sector size {self.sector_size}"
                )
            sectors = [raw[i : i + self.sector_size] for i in range(0, total_len, self.sector_size)]
        else:
            sectors = []
            for idx, sector in enumerate(data):
                if not isinstance(sector, (bytes, bytearray, memoryview)):
                    raise TypeError(f"Sector {idx} is not bytes-like (got {type(sector)!r})")
                if len(sector) != self.sector_size:
                    raise ValueError(
                        f"Sector {idx} length {len(sector)} does not match sector size {self.sector_size}"
                    )
                sectors.append(bytes(sector))

        self._sectors = sectors
        self._total_num_sectors = len(sectors)

        parsed_map: Dict[int, Dict[str, object]] = {}
        self._parsed_sectors = []
        self.findings = [[] for _ in range(self._total_num_sectors)]

        self._num_active_sectors, res = self.check_empty_sectors()

        if(res):
            sectors = sectors[:self._num_active_sectors]
        else:
            raise ValueError(
                        f"Error with sector parsing - some sectors are not cleaned"
                    )
        
        for idx, sector_bytes in enumerate(sectors):

            sector_dict = self._create_sector_shell(idx, instance_type)
            info_dict = sector_dict["info_dict"]

            self.parse_info(sector_bytes, idx, info_dict, instance_hint=instance_type)
            self._parse_sector(sector_bytes, idx, sector_dict, instance_type)

            parsed_map[idx] = sector_dict
            self._parsed_sectors.append(sector_dict)
       
        self.first_sector, self.last_sector = self._find_first_last_sector()
        if self.first_sector is None or self.last_sector is None:
            raise ValueError("Unable to resolve first/last sector indices")

        return parsed_map

    def _find_first_last_sector(self) -> tuple[int, int] | tuple[None, None]:
        """Find first and last written sector indices with 8-bit wrap-around.
        Rules:
        - If not all sectors are written (active < total): must start at 0,
            and increase by +1 without wrap; first=0, last=last value.
        - If all sectors are written (active == total): allow one wrap; split
            at the first non(+1) step; last = value before break, first = value at break.
        - Index is 8-bit and may overflow (0..255).
        - Also checks that order is not broken (no more than one break in full ring).
        """
        def record(code, msg, detail=None):
            self.findings.append(ParserFinding(code, msg, detail))

        # Collect indices in physical order (force 8-bit)
        vals = [
            s.get("info_dict", {}).get("sector_index") & 0xFF
            for s in getattr(self, "_parsed_sectors", [])
            if isinstance(s.get("info_dict", {}).get("sector_index"), int)
        ]

        if not vals:
            record(ParserErrorCode.EMPTY_SECTOR_SEQUENCE_ERROR, "No sector indices parsed")
            return None, None

        total = self._total_num_sectors
        active = self._num_active_sectors

        # Helper: step delta modulo 256
        def step(a: int, b: int) -> int:
            return (b - a) & 0xFF

        # ---------- PARTIAL (not all sectors used) ----------
        if active < total:
            # Must start at 0
            if vals[0] != 0:
                record(
                    ParserErrorCode.STRUCTURE_SECTOR_INDEX_MISSMATCH,
                    "Partial run must start at 0",
                    {"first_seen": vals[0]}
                )
                return None, None

            # Must be strictly +1 without wrap (order check)
            for i in range(1, len(vals)):
                d = step(vals[i - 1], vals[i])
                if d != 1:
                    record(
                        ParserErrorCode.STRUCTURE_SECTOR_INDEX_MISSMATCH,
                        "Partial run must be strictly +1 without wrap",
                        {"break_at": i, "prev": vals[i - 1], "curr": vals[i], "delta": d}
                    )
                    return None, None

            first, last = 0, vals[-1]
            self.first_sector, self.last_sector = first, last
            return first, last

        # ---------- FULL (all sectors used → one wrap allowed) ----------
        if active == total:
            break_at = None
            # find the first non(+1) step
            for i in range(1, len(vals)):
                if step(vals[i - 1], vals[i]) != 1:
                    break_at = i
                    break

            if break_at is None:
                # fully contiguous (maybe the wrap happens from last→first)
                first, last = vals[0], vals[-1]
                self.first_sector, self.last_sector = first, last
                return first, last

            # verify there are no further breaks after the first one
            for j in range(break_at + 1, len(vals)):
                if step(vals[j - 1], vals[j]) != 1:
                    record(
                        ParserErrorCode.STRUCTURE_SECTOR_INDEX_MISSMATCH,
                        "Full ring has more than one break (order corrupted)",
                        {
                            "first_break_at": break_at,
                            "second_break_at": j,
                            "prev": vals[j - 1],
                            "curr": vals[j],
                            "delta": step(vals[j - 1], vals[j]),
                        },
                    )
                    return None, None

            # split at the first break: ... last | first ...
            last = vals[break_at - 1]
            first = vals[break_at]
            self.first_sector, self.last_sector = first, last
            return first, last

        # ---------- inconsistent state ----------
        record(
            ParserErrorCode.UNKNOWN_ERROR,
            "Inconsistent sector counts",
            {"active": active, "total": total}
        )
        return None, None


    def print_parsed_data(self) -> None:
        """Pretty-print parsed info dictionaries for all sectors."""

        if not self._parsed_sectors:
            print("No parsed sectors available. Did you run parse_data()?")
            return

        print(f"Total sectors: {self._total_num_sectors}")
        print(f"First sector index: {self.first_sector}")
        print(f"Last sector index: {self.last_sector}\n")

        per_sector_findings: Dict[int, List[ParserFinding]] = {}
        global_findings: List[ParserFinding] = []
        misc_findings: List[str] = []

        for idx, bucket in enumerate(self.findings):
            if isinstance(bucket, ParserFinding):
                global_findings.append(bucket)
                continue
            if isinstance(bucket, (list, tuple)):
                normalized = [f for f in bucket if isinstance(f, ParserFinding)]
                if normalized:
                    per_sector_findings[idx] = normalized
            elif bucket:
                misc_findings.append(f"index {idx}: {bucket!r}")

        def format_detail(detail: Optional[Dict[str, object]]) -> str:
            if not detail:
                return ""
            if isinstance(detail, dict):
                parts = [f"{key}={value}" for key, value in detail.items()]
            else:
                parts = [str(detail)]
            return " (" + ", ".join(parts) + ")"

        for idx, sector in enumerate(self._parsed_sectors):
            info = sector.get("info_dict", {})
            print(f"Sector {idx}:")
            for key in (
                "control",
                "instance_type",
                "id_cache",
                "id_info",
                "sector_index",
                "num_events",
                "ts_first",
                "ts_last",
                "crc",
            ):
                print(f"  {key}: {info.get(key)}")
            meta = sector.get("metadatas", {})
            if meta:
                print(f"  metadata: {meta}")
            sector_findings = per_sector_findings.get(idx, [])
            if sector_findings:
                print("  Findings:")
                for f_idx, finding in enumerate(sector_findings, 1):
                    print(f"    [{f_idx}] {finding.code.name}: {finding.message}{format_detail(finding.detail)}")
            else:
                print("  Findings: none")
            print()

        if global_findings or misc_findings:
            print("Global findings:")
            for g_idx, finding in enumerate(global_findings, 1):
                print(f"  [{g_idx}] {finding.code.name}: {finding.message}{format_detail(finding.detail)}")
            offset = len(global_findings)
            for extra_idx, payload in enumerate(misc_findings, 1):
                print(f"  [{offset + extra_idx}] {payload}")
        else:
            print("Global findings: none")
        print()


# ------------------------------------------------------------------
# Reference data helpers (for validation against generator output)
# ------------------------------------------------------------------
    def get_reference_dict_list(
        self, dict_list: Optional[Sequence[Dict[str, object]]] = None
    ) -> Optional[List[Dict[str, object]]]:
        """Store or retrieve the reference sector dictionary list."""

        if dict_list is not None:
            self._reference_dict_list = list(dict_list)
        return self._reference_dict_list

    def get_event_list(
        self, events: Optional[Sequence[Dict[str, object]]] = None
    ) -> Optional[List[Dict[str, object]]]:
        """Store or retrieve the reference list of events."""

        if events is not None:
            self._reference_events = list(events)
        return self._reference_events


__all__ = ["FCBParser", "ParserErrorCode", "ParserFinding"]
