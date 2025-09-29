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
INFO_TOTAL_SIZE = 34
ASEL_HEADER_SIZE = 7

# Instance types
ASEL = 0
PDL = 1


class ParserErrorCode(enum.Enum):
    """Enumerates the validation issues the parser can flag."""

    OK = 0
    SECTOR_SIZE_MISMATCH = enum.auto()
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
        self._num_sectors: int = 0
        self._num_active_sectors: int = 0
        self._parsed_sectors: List[Dict[str, object]] = []
        self.findings: List[ParserFinding] = []
        self._empty_sectors: List[bool] = []
        self.first_sector: Optional[int] = None
        self.last_sector: Optional[int] = None
        self._physical_empty_flags: List[bool] = []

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
        control = footer[0]
        instance_type_raw = footer[1]
        id_block = footer[2 : 2 + ID_CACHE_SIZE]
        idx_offset = 2 + ID_CACHE_SIZE
        sector_idx = struct.unpack_from("<H", footer, idx_offset)[0]
        num_events = struct.unpack_from("<H", footer, idx_offset + 2)[0]
        ts_first = struct.unpack_from("<I", footer, idx_offset + 4)[0]
        ts_last = struct.unpack_from("<I", footer, idx_offset + 8)[0]
        crc = struct.unpack_from("<I", footer, idx_offset + 12)[0]

        instance_type = instance_type_raw
        if instance_type not in (ASEL, PDL) and instance_hint in (ASEL, PDL):
            instance_type = instance_hint

        info_dict["control"] = control
        info_dict["instance_type"] = instance_type
        info_dict["sector_index"] = sector_idx
        info_dict["num_events"] = num_events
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
            reserved = id_block[3:]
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
        reported_idx = info_dict.get("sector_index")
        if reported_idx is not None and reported_idx != sector_index:
            findings.append(
                ParserFinding(
                    ParserErrorCode.INFO_REGION_OVERFLOW,
                    "Footer reports mismatched sector index",
                    {"expected": sector_index, "reported": reported_idx},
                )
            )

        # Validate CRC for closed sectors if we have full data length
        if control == 0xFF and actual_len >= 4:
            computed_crc = zlib.crc32(sector[:-4]) & 0xFFFFFFFF
            if crc != computed_crc:
                findings.append(
                    ParserFinding(
                        ParserErrorCode.INFO_CHECKSUM_INVALID,
                        "CRC mismatch for closed sector",
                        {"expected": crc, "computed": computed_crc},
                    )
                )
        elif control == 0x00 and crc not in (0xFFFFFFFF, 0):
            findings.append(
                ParserFinding(
                    ParserErrorCode.RESERVED_FIELD_NON_FF,
                    "Open sector should have erased CRC field",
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

    def parse_sector_pdl(self, sector: bytes, sector_index: int) -> Dict[str, object]:
        """Parse a PDL sector (payload-only layout)."""

        raise NotImplementedError

    def parse_sector_asel(self, sector: bytes, sector_index: int) -> Dict[str, object]:
        """Parse an ASEL sector (header + payload interleaving)."""

        raise NotImplementedError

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

        physical_empty_flags = [all(byte == 0xFF for byte in sector) for sector in sectors]
        self._physical_empty_flags = physical_empty_flags

        first_empty = None
        for idx, is_empty in enumerate(physical_empty_flags):
            if is_empty:
                first_empty = idx
                break

        if first_empty is not None:
            for tail_idx in range(first_empty, len(physical_empty_flags)):
                if not physical_empty_flags[tail_idx]:
                    self.findings.append(
                        ParserFinding(
                            ParserErrorCode.EMPTY_SECTOR_SEQUENCE_ERROR,
                            "Encountered data after an empty sector",
                            {"first_empty_physical": first_empty, "unexpected_non_empty": tail_idx},
                        )
                    )
                    break
            self._num_active_sectors = first_empty
        else:
            self._num_active_sectors = len(sectors)

        self._num_sectors = len(sectors)

        parsed_map: Dict[int, Dict[str, object]] = {}
        self._parsed_sectors = []
        empty_flags: List[bool] = []

        for idx, sector_bytes in enumerate(sectors):
            sector_dict = self._create_sector_shell(idx, instance_type)
            info_dict = sector_dict["info_dict"]

            self.parse_info(sector_bytes, idx, info_dict, instance_hint=instance_type)

            parsed_map[idx] = sector_dict
            self._parsed_sectors.append(sector_dict)
            is_empty = all(byte == 0xFF for byte in sector_bytes)
            sector_dict["metadatas"]["is_empty"] = is_empty
            empty_flags.append(is_empty)

        self._update_empty_layout(empty_flags)

        return parsed_map

    def _update_empty_layout(self, empty_flags: Sequence[bool]) -> None:
        """Derive first/last sector indices and validate empty tail layout."""

        self._empty_sectors = list(empty_flags)
        self.first_sector = None
        self.last_sector = None

        indexed = [
            (idx, sector["info_dict"].get("sector_index"))
            for idx, sector in enumerate(self._parsed_sectors)
            if isinstance(sector["info_dict"].get("sector_index"), int)
        ]

        if not indexed:
            return

        if not any(empty_flags):
            pos_last, _ = max(indexed, key=lambda item: item[1])
            self.last_sector = pos_last
            self.first_sector = (
                (pos_last + 1) % self._num_sectors if self._num_sectors else None
            )
            return

        try:
            first_empty = empty_flags.index(True)
        except ValueError:
            first_empty = None

        if first_empty is None:
            pos_last, _ = max(indexed, key=lambda item: item[1])
            self.last_sector = pos_last
            self.first_sector = (
                (pos_last + 1) % self._num_sectors if self._num_sectors else None
            )
            return

        mismatched = next(
            (i for i, flag in enumerate(empty_flags[first_empty:], start=first_empty) if not flag),
            None,
        )
        if mismatched is not None:
            self.findings.append(
                ParserFinding(
                    ParserErrorCode.EMPTY_SECTOR_SEQUENCE_ERROR,
                    "Empty sector encountered before non-empty sector",
                    {"first_empty": first_empty, "unexpected_non_empty": mismatched},
                )
            )

        self.first_sector = 0
        self.last_sector = (
            first_empty - 1 if first_empty > 0 else (self._num_sectors - 1 if self._num_sectors else None)
        )

    def print_parsed_data(self) -> None:
        """Pretty-print parsed info dictionaries for all sectors."""

        if not self._parsed_sectors:
            print("No parsed sectors available. Did you run parse_data()?")
            return

        print(f"Total sectors: {self._num_sectors}")
        print(f"First sector index: {self.first_sector}")
        print(f"Last sector index: {self.last_sector}\n")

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
