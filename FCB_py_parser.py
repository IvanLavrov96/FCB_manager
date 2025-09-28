import struct
import zlib


SECTOR_SIZE = 4096

INFO_SIZE = 33  # bytes (without ID cache)
ID_CACHE_SIZE = 16
INFO_TOTAL_SIZE = INFO_SIZE + ID_CACHE_SIZE # 49 bytes
ASEL_HEADER_SIZE = 7  # id(1) + size(2) + ts(4)



class ReadError(Exception):
    pass

def flush_mem(base_address, total_sectors, reader):
    if total_sectors <= 0:
        raise ValueError("total_sectors must be > 0")
    if base_address < 0:
        raise ValueError("base_address must be >= 0")

    total_len = total_sectors * SECTOR_SIZE
    data = reader(base_address, total_len)
    if not isinstance(data, (bytes, bytearray)) or len(data) != total_len:
        raise ReadError("reader returned invalid data size")
    return bytes(data)

def split_sectors(raw, sector_size=SECTOR_SIZE):
    if len(raw) % sector_size != 0:
        raise ValueError("raw length not multiple of sector size")
    return [raw[i:i+sector_size] for i in range(0, len(raw), sector_size)]

    
def parse_sector_infos(sector):
    def active_modules(cache):
        nbits = len(cache) * 8  # 16 * 8 = 128
        return [i for i in range(nbits) if ((cache[i // 8] >> (i % 8)) & 1) == 0]

    info = sector[-INFO_TOTAL_SIZE:]
    inst_type = info[0]
    ts_first = struct.unpack_from("<I", info, 1)[0]
    # Decide using ctrl
    sector_num = info[25]
    num_events = struct.unpack_from("<H", info, 26)[0]
    ctrl = info[28]

    if ctrl == 0x00:  # closed
        ts_last = struct.unpack_from("<I", info, 5)[0]
        id_cache = info[9:9+ID_CACHE_SIZE]
        crc = struct.unpack_from("<I", info, 29)[0]
        act = active_modules(id_cache)
    else:  # opened (0xFF) — fields not valid
        ts_last = None
        id_cache = None
        crc = None
        act = None  # may be invalid

    info = sector[-INFO_TOTAL_SIZE:]
    inst_type = info[0]
    ts_first = struct.unpack_from("<I", info, 1)[0]
    ts_last = struct.unpack_from("<I", info, 5)[0]
    id_cache = info[9:9+ID_CACHE_SIZE]
    sector_num = info[25]
    num_events = struct.unpack_from("<H", info, 26)[0]
    ctrl = info[28]
    crc = struct.unpack_from("<I", info, 29)[0]

    return {
        "instance_type": inst_type,
        "ts_first": ts_first,
        "ts_last": ts_last,
        "id_cache": id_cache,
        "active_modules": active_modules(id_cache),
        "sector_num": sector_num,
        "num_events": num_events,
        "ctrl": ctrl,
        "crc": crc,
    }


def parse_sector(sector):
    headers = []
    payloads = []

    hdr_off = 0
    pay_cur = SECTOR_SIZE - INFO_TOTAL_SIZE

    while hdr_off + ASEL_HEADER_SIZE <= pay_cur:
        hb = sector[hdr_off:hdr_off + ASEL_HEADER_SIZE]
        if all(b == 0xFF for b in hb):
            break

        mod_id = hb[0]
        size = struct.unpack_from("<H", hb, 1)[0]
        ts = struct.unpack_from("<I", hb, 3)[0]

        headers.append({"id": mod_id, "size": size, "ts": ts, "hdr_off": hdr_off})

        pay_cur -= size
        payloads.append(sector[pay_cur:pay_cur + size] if size else b"")

        hdr_off += ASEL_HEADER_SIZE

    return {"headers": headers, "payloads": payloads}

def validate_sector(sector, info, parsed, sector_size=SECTOR_SIZE, info_size=INFO_TOTAL_SIZE, crc_fn=None):
    errors = []
    warnings = []
    headers = parsed.get("headers", [])
    payloads = parsed.get("payloads", [])
    if len(headers) != len(payloads):
        errors.append("headers/payloads length mismatch")

    info_start = sector_size - info_size
    n = len(headers)
    header_bytes = n * ASEL_HEADER_SIZE
    payload_bytes = sum(h["size"] for h in headers)

    if header_bytes + payload_bytes > info_start:
        errors.append("headers+payloads exceed sector data area")

    for i, h in enumerate(headers):
        if h["hdr_off"] != i * ASEL_HEADER_SIZE:
            errors.append(f"header {i} not contiguous at expected offset")
        if not (0 <= h["id"] < 128):
            errors.append(f"header {i} id out of range: {h['id']}")
        if not (0 <= h["size"] <= 0xFFFF):
            errors.append(f"header {i} size out of range: {h['size']}")

    # recompute payload regions and check overlap/bounds
    regions = []
    cur = info_start
    for i, h in enumerate(headers):
        cur -= h["size"]
        start, end = cur, cur + h["size"]
        if start < 0 or end > info_start:
            errors.append(f"payload {i} out of bounds [{start},{end})")
        regions.append((start, end))

    # overlap check
    for i in range(len(regions)):
        for j in range(i + 1, len(regions)):
            a0, a1 = regions[i]
            b0, b1 = regions[j]
            if max(a0, b0) < min(a1, b1):
                errors.append(f"payloads {i} and {j} overlap")

    # header area must not cross into payload area
    if header_bytes > (regions[0][0] if regions else info_start):
        errors.append("header area overlaps payload area")

    # unused space checks (optional: should be 0xFF)
    if header_bytes < (regions[0][0] if regions else info_start):
        gap = sector[header_bytes : (regions[0][0] if regions else info_start)]
        if gap and any(b != 0xFF for b in gap):
            warnings.append("unused gap between headers and payloads not erased")

    # num_records vs info
    if isinstance(info, dict) and "num_events" in info:
        if info["num_events"] != n:
            errors.append(f"num_events mismatch: info={info['num_events']} parsed={n}")

    # If sector is closed, we can validate against ts_last and CRC
    is_closed = isinstance(info, dict) and info.get("ctrl") == 0x00

    if is_closed:
        # timestamps within info range
        if "ts_first" in info and info.get("ts_last") is not None:
            t0, t1 = info["ts_first"], info["ts_last"]
            for i, h in enumerate(headers):
                if not (t0 <= h["ts"] <= t1):
                    warnings.append(f"header {i} ts {h['ts']} out of info range [{t0},{t1}]")

        # CRC check (optional)
        if "crc" in info and info.get("crc") is not None:
            if crc_fn is None:
                calc = zlib.crc32(sector[:sector_size-4]) & 0xFFFFFFFF
            else:
                calc = crc_fn(sector)
            if calc != info["crc"]:
                errors.append(f"crc mismatch: info={info['crc']:08X} calc={calc:08X}")
    else:
        # opened sector — skip CRC/timestamp/id_cache-based validations
        warnings.append("sector open: skipped CRC and timestamp validations")

    return {
        "ok": len(errors) == 0,
        "errors": errors,
        "warnings": warnings,
        "records": n,
        "header_bytes": header_bytes,
        "payload_bytes": payload_bytes,
    }


def parse_all_sectors(sectors):
    results = []
    for s in sectors:
        info = parse_sector_infos(s)
        parsed = parse_sector(s)
        validation = validate_sector(s, info, parsed)
        results.append({
            "info": info,
            "headers": parsed["headers"],
            "payloads": parsed["payloads"],
            "validation": validation,
        })
    return results
