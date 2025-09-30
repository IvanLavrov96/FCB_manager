from FCB_generator_obj import *
from FCB_parser_obj import FCBParser


def generate_ASEL(total_sectors=10, sectors_to_fill=12, num_zero_sized_events=500):
    # ASEL example
    generator_asel = FGC_generator(total_sectors, sectors_to_fill, ASEL, ASEL_id_dict)
    print(generator_asel.display_config())
    events = generator_asel.generate_events(num_zero_sized_events)
    print(f"Number of generated events: {len(events)}")
    asel_fill = generator_asel.fullfill_all(events, leave_last_opened=True)
    print(f"Fullfill all sectors results (ASEL): {asel_fill}\n")
    flatten_asel = generator_asel.fill_ASEL()
    #print(f"Flatten all sectors results (ASEL): {flatten_asel}\n")
    for sector_idx in range(generator_asel.total_num_of_sectors):
        info_section = bytes(generator_asel.sector_bytes[sector_idx][-INFO_TOTAL_SIZE:])
        print_bytes(info_section, prefix=f"ASEL Sector {sector_idx} info: ")

    failed_asel = [idx for idx, (_, ok) in flatten_asel.items() if not ok]
    if failed_asel:
        print(f"ASEL fail at sectors: {', '.join(map(str, failed_asel))}\n")
        asel_binary = None
    else:
        print("ASEL pass")
        asel_binary = generator_asel.build_binary_image()
        print(f"ASEL binary image size: {len(asel_binary)} bytes\n")

    return {
        "fill_results": asel_fill,
        "flatten_results": flatten_asel,
        "binary": asel_binary,
        "dict_list": generator_asel.sector_dict,
        "events": events,
    }


def generate_PDL(total_sectors=10, sectors_to_fill=13, num_zero_sized_events=500):
    # PDL example
    pdl_header = {"id": "PDL_ID_1", "size": 55}
    generator_pdl = FGC_generator(total_sectors, sectors_to_fill, PDL, pdl_header)
    print(generator_pdl.display_config())
    events = generator_pdl.generate_events(num_zero_sized_events)  # ignored for PDL
    print(f"Number of generated events: {len(events)}")
    pdl_fill = generator_pdl.fullfill_all(events, leave_last_opened=True)
    print(f"Fullfill all sectors results (PDL): {pdl_fill}")
    flatten_pdl = generator_pdl.fill_PDL()
    #print(f"Flatten all sectors results (PDL): {flatten_pdl}\n")
    for sector_idx in range(generator_pdl.total_num_of_sectors):
        info_section = bytes(generator_pdl.sector_bytes[sector_idx][-INFO_TOTAL_SIZE:])
        print_bytes(info_section, prefix=f"PDL Sector {sector_idx} info: ")

    failed_pdl = [idx for idx, (_, ok) in flatten_pdl.items() if not ok]
    if failed_pdl:
        print(f"PDL fail at sectors: {', '.join(map(str, failed_pdl))}")
        pdl_binary = None
    else:
        print("PDL pass")
        pdl_binary = generator_pdl.build_binary_image()
        print(f"PDL binary image size: {len(pdl_binary)} bytes")


    return {
        "fill_results": pdl_fill,
        "flatten_results": flatten_pdl,
        "binary": pdl_binary,
        "dict_list": generator_pdl.sector_dict,
        "events": events,
    }


def compare_payloads(reference, parsed, label='PDL'):
    """Compare reference and parsed sector dictionaries field-by-field."""

    def normalise_value(value):
        if isinstance(value, (bytes, bytearray)):
            return bytes(value)
        if isinstance(value, list):
            return [normalise_value(v) for v in value]
        if isinstance(value, dict):
            return {k: normalise_value(v) for k, v in value.items()}
        return value

    def is_effectively_empty(value):
        norm = normalise_value(value)
        if isinstance(norm, list):
            return all(is_effectively_empty(item) for item in norm)
        if isinstance(norm, dict):
            return all(is_effectively_empty(item) for item in norm.values())
        if isinstance(norm, (bytes, bytearray)):
            return len(norm) == 0
        return norm in (None, False, 0, '')

    def compare_mapping(ref_map, parsed_map, sector_idx, context):
        ref_map = ref_map or {}
        parsed_map = parsed_map or {}
        ok = True
        keys = sorted(set(ref_map.keys()) | set(parsed_map.keys()))
        for key in keys:
            if key not in ref_map:
                if not is_effectively_empty(parsed_map.get(key)):
                    print(f"{label} sector {sector_idx} {context}.{key} only in parsed")
                    ok = False
                continue
            if key not in parsed_map:
                if not is_effectively_empty(ref_map.get(key)):
                    print(f"{label} sector {sector_idx} {context}.{key} missing in parsed")
                    ok = False
                continue
            if not compare_value(ref_map.get(key), parsed_map.get(key), sector_idx, f"{context}.{key}"):
                ok = False
        return ok

    def compare_value(ref_val, parsed_val, sector_idx, context):
        if isinstance(ref_val, dict) and isinstance(parsed_val, dict):
            return compare_mapping(ref_val, parsed_val, sector_idx, context)
        if isinstance(ref_val, list) and isinstance(parsed_val, list):
            ok = True
            if len(ref_val) != len(parsed_val):
                ref_extra = len(ref_val) - len(parsed_val)
                if ref_extra > 0:
                    extras = ref_val[len(parsed_val):]
                    if not all(is_effectively_empty(item) for item in extras):
                        print(f"{label} sector {sector_idx} {context} length mismatch: ref={len(ref_val)} parsed={len(parsed_val)}")
                        ok = False
                else:
                    extras = parsed_val[len(ref_val):]
                    if not all(is_effectively_empty(item) for item in extras):
                        print(f"{label} sector {sector_idx} {context} length mismatch: ref={len(ref_val)} parsed={len(parsed_val)}")
                        ok = False
            for idx, (ref_item, parsed_item) in enumerate(zip(ref_val, parsed_val)):
                if not compare_value(ref_item, parsed_item, sector_idx, f"{context}[{idx}]"):
                    ok = False
            return ok
        ref_norm = normalise_value(ref_val)
        parsed_norm = normalise_value(parsed_val)
        if ref_norm == parsed_norm or (is_effectively_empty(ref_norm) and is_effectively_empty(parsed_norm)):
            return True
        print(f"{label} sector {sector_idx} {context} mismatch: ref={ref_norm!r} parsed={parsed_norm!r}")
        return False

    match = True
    parsed_keys = set(parsed.keys())
    for idx, ref_sector in enumerate(reference):
        parsed_sector = parsed.get(idx)
        if parsed_sector is None:
            if not is_effectively_empty(ref_sector):
                print(f"{label} missing parsed sector {idx}")
                match = False
            continue
        parsed_keys.discard(idx)
        ref_info = ref_sector.get('info_dict', {}) if isinstance(ref_sector, dict) else {}
        parsed_info = parsed_sector.get('info_dict', {}) if isinstance(parsed_sector, dict) else {}
        if not compare_mapping(ref_info, parsed_info, idx, 'info'):
            match = False
        ref_headers = ref_sector.get('headers', []) if isinstance(ref_sector, dict) else []
        parsed_headers = parsed_sector.get('headers', []) if isinstance(parsed_sector, dict) else []
        if not compare_value(ref_headers, parsed_headers, idx, 'headers'):
            match = False
        ref_payloads = ref_sector.get('payloads', []) if isinstance(ref_sector, dict) else []
        parsed_payloads = parsed_sector.get('payloads', []) if isinstance(parsed_sector, dict) else []
        if not compare_value(ref_payloads, parsed_payloads, idx, 'payloads'):
            match = False

    for idx in sorted(parsed_keys):
        parsed_sector = parsed.get(idx)
        if not is_effectively_empty(parsed_sector):
            print(f"{label} extra parsed sector {idx}")
            match = False

    if match:
        print(f'{label} comparison: PASS')
    else:
        print(f'{label} comparison: FAIL')
    return match

def run_example(**kwargs):

    results_asel = generate_ASEL(10, 4, 50)
    print("\n\n")
    if results_asel["binary"] is not None:
        parser_asel = FCBParser()
        parser_asel.get_reference_dict_list(results_asel['dict_list'])
        parser_asel.get_event_list(results_asel['events'])
        parsed_asel = parser_asel.parse_data(results_asel["binary"], instance_type=ASEL)
        print(f"Parsed ASEL sectors: {list(parsed_asel.keys())}")
        #parser_asel.print_parsed_data()
        compare_payloads(results_asel['dict_list'], parsed_asel, label='ASEL')
    else:
        print('ASEL generator did not produce a binary image; skipping parser stage')

    # results_asel2 = generate_ASEL(10, 12, 50)
    # print("\n\n")
    # if results_asel["binary"] is not None:
    #     parser_asel2 = FCBParser()
    #     parser_asel2.get_reference_dict_list(results_asel2['dict_list'])
    #     parser_asel2.get_event_list(results_asel2['events'])
    #     parsed_asel2 = parser_asel2.parse_data(results_asel2["binary"], instance_type=ASEL)
    #     #print(f"Parsed ASEL sectors: {list(parsed_asel2.keys())}")
    #     parser_asel2.print_parsed_data()
    #     compare_payloads(results_asel2['dict_list'], parsed_asel2, label='ASEL')
    # else:
    #     print('ASEL generator did not produce a binary image; skipping parser stage')

    # print("\n\n")
    # results_pdl = generate_PDL(10, 13, 0)
    # parser_pdl = FCBParser()
    # parser_pdl.get_reference_dict_list(results_pdl['dict_list'])
    # parser_pdl.get_event_list(results_pdl['events'])
    # if results_pdl["binary"] is not None:
    #     parsed_primary = parser_pdl.parse_data(results_pdl["binary"], instance_type=PDL)
    #     #print(f"Parsed PDL sectors: {list(parsed_primary.keys())}")
    #     parser_pdl.print_parsed_data()
    #     compare_payloads(results_pdl['dict_list'], parsed_primary, label='PDL')
    # else:
    #     print('PDL generator did not produce a binary image; skipping parser stage')

    # print("\n\n")
    # results_pdl2 = generate_PDL(10, 258, 0)
    # parser_pdl_ring = FCBParser()
    # parser_pdl_ring.get_reference_dict_list(results_pdl2['dict_list'])
    # parser_pdl_ring.get_event_list(results_pdl2['events'])
    # if results_pdl2["binary"] is not None:
    #     parsed_secondary = parser_pdl_ring.parse_data(results_pdl2["binary"], instance_type=PDL)
    #     #print(f"Parsed PDL sectors: {list(parsed_secondary.keys())}")
    #     parser_pdl_ring.print_parsed_data()
    #     compare_payloads(results_pdl2['dict_list'], parsed_secondary, label='PDL (ring)')
    # else:
    #     print('PDL ring generator did not produce a binary image; skipping parser stage')

    #return {"ASEL": results_asel, "PDL": results_pdl}



if __name__ == "__main__":
    run_example()


