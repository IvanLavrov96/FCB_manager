import random

# Defines
SECTOR_SIZE = 4096
ID_CACHE_SIZE = 16
ASEL_HEADER_SIZE = 7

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

        # Allocate N dicts for sectors
        self.sector_dict = []
        for idx in range(self.total_num_of_sectors):
            sector = {
                "headers": {},
                "payloads": {},
                "infos": {},
                "metadatas": {},
                "info_dict": {
                    "control": {},
                    "instance_type": {},
                    "id_cache": {},
                    "sector_index": {},
                    "num_events": {},
                    "ts_first": {},
                    "ts_last": {},
                    "crc": {},
                },
            }
            self.sector_dict.append(sector)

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
        """
        Generates a list of events with IDs and payloads.

        Args:
            num_zero_sized_events (int): Number of events with zero-length payloads.

        Returns:
            list: A list of dictionaries, where each dictionary represents an event
                  and contains the "ID" and "payload".
        """

        total_payload_length = max(self.num_of_sectors_to_fill, self.total_num_of_sectors) * SECTOR_SIZE
        events = []
        available_ids = list(self.id_dict.keys())
        payload_ids = [id for id in available_ids if self.id_dict[id] > 0]
        zero_sized_ids = [id for id in available_ids if self.id_dict[id] == 0]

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
            max_size = self.id_dict[id]
            size = min(random.randint(1, max_size), remaining_payload_length)
            payload = generate_random_payload(size)
            events.append({"ID": id, "payload": payload})
            remaining_payload_length -= size

        if remaining_payload_length > 0:
            print("Warning: Could not generate enough payloads to reach the total_payload_length.")

        random.shuffle(events)
        return events

    def erase_all(self):
        """
        Erases all content from the sector dictionaries (resets them to empty).
        """
        for sector in self.sector_dict:
            sector["headers"].clear()
            sector["payloads"].clear()
            sector["infos"].clear()
            sector["metadatas"].clear()
            for key in sector["info_dict"].keys():
                sector["info_dict"][key].clear()


# Example usage
if __name__ == "__main__":
    total_sectors = 10
    sectors_to_fill = 8
    generator_asel = FGC_generator(total_sectors, sectors_to_fill, ASEL, id_size_dict)
    print(generator_asel.display_config())
    print("\n")

    events = generator_asel.generate_events(3)
    print(f"Number of generated events: {len(events)}")
    print("\n")

    generator_asel.erase_all()
    print("All sector dictionaries erased.")