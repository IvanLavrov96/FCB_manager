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
    }


def generate_PDL(total_sectors=10, sectors_to_fill=4, num_zero_sized_events=500):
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


def run_example(**kwargs):
    #results_asel = generate_ASEL(**kwargs)
    results_pdl = generate_PDL(**kwargs)

    parser = FCBParser()
    parser.get_reference_dict_list(results_pdl["dict_list"])
    parser.get_event_list(results_pdl["events"])

    binary = results_pdl["binary"]
    if binary is not None:
        try:
            parsed = parser.parse_data(binary, instance_type=PDL)
            print(f"Parsed PDL sectors: {list(parsed.keys())}")
            parser.print_parsed_data()
        except NotImplementedError:
            print("PDL parser implementation pending")
    else:
        print("Skipping parser: no binary produced due to earlier failures")
        

    #return {"ASEL": results_asel, "PDL": results_pdl}


if __name__ == "__main__":
    run_example()
