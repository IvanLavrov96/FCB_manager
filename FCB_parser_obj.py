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
INFO_TOTAL_SIZE = 35
ASEL_HEADER_SIZE = 7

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

        magic_devider = struct.unpack_from("<H", footer, 0)[0] # 0,1
        control = footer[2]
        instance_type_raw = footer[3]
        id_block = footer[4 : 4 + ID_CACHE_SIZE]
        sector_idx = footer[idx_offset]
        num_events = struct.unpack_from("<H", footer, idx_offset + 1)[0]
        ts_first = struct.unpack_from("<I", footer, idx_offset + 1 + 2)[0]
        ts_last = struct.unpack_from("<I", footer, idx_offset + 1 + 2 + 4)[0]
        crc = struct.unpack_from("<I", footer, idx_offset  + 1 + 2 + 4 + 4)[0]

        instance_type = instance_type_raw
        if instance_type not in (ASEL, PDL) and instance_hint in (ASEL, PDL):
            instance_type = instance_hint

        info_dict["magic"] = magic_devider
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
        reported_idx = info_dict.get("sector_index")
        if reported_idx is not None and (reported_idx % self._total_num_sectors) != sector_index:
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
        elif control == 0x00:
            if(crc not in (0xFFFFFFFF, 0)):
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

            parsed_map[idx] = sector_dict
            self._parsed_sectors.append(sector_dict)
       
        self.first_sector, self.last_sector = self._find_first_last_sector()


        return parsed_map

    def _find_first_last_sector(self) -> tuple[int, int]:
        """Derive first/last sector indices, validate empty tail layout,
        and ensure sector indices form a contiguous sequence."""


        # Collect all sector indices
        indices = [
            sector["info_dict"].get("sector_index", 0)
            for sector in self._parsed_sectors
        ]

        if not indices:
            self.first_sector = self.last_sector = None
            return None, None

        # Find maximum sector index
        max_idx = max(indices)

        # First/last logic
        self.last_sector = (max_idx) % self._total_num_sectors
        if max_idx < self._total_num_sectors -1:
            self.first_sector = 0
        else:
            self.first_sector = (max_idx) % self._total_num_sectors + 1
        # --- Contiguity check ---
        sorted_idx = sorted(indices)
        contiguous = all(
            b - a == 1 for a, b in zip(sorted_idx, sorted_idx[1:])
        )
        if not contiguous:
            # Handle however you want: raise, log, or collect a finding
            self.findings.append(
                ParserFinding(
                    ParserErrorCode.STRUCTURE_SECTOR_INDEX_MISSMATCH,
                    f"Non-contiguous sector indices found: {sorted_idx}"
                )
            )

        return self.first_sector, self.last_sector

    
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
