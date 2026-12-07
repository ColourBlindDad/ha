"""Convert Tigo labels to the long addresses sent on the bus."""

import re

_CHECK_LETTERS = "GHJKLMNPRSTVWXYZ"
_FORMAT = re.compile(r"([0-9A-F])-([0-9A-F]{2,9})([A-Z])")


def check_letter(address):
    crc = 2
    for byte in address:
        crc = byte ^ (crc << 4)
        for _ in range(8):
            crc = ((crc << 1) ^ (0x30 if crc & 0x80 else 0)) & 0xFF
        crc >>= 4
    return _CHECK_LETTERS[crc]


def parse_barcode(barcode):
    normalized = barcode.upper()
    match = _FORMAT.fullmatch(normalized) if barcode.isascii() else None
    if match is None:
        raise ValueError(f"Barcode {barcode}: expected a label like 4-D0A001L")
    prefix, serial, letter = match.groups()
    address = bytes.fromhex(f"04C05B{prefix}{serial:0>9}")
    expected = check_letter(address)
    if letter != expected:
        raise ValueError(
            f"Barcode {normalized}: the last letter should be {expected} - check the label"
        )
    return address


def format_barcode(address):
    if len(address) != 8 or address[:3] != bytes.fromhex("04C05B"):
        raise ValueError("Expected an eight-byte Tigo address starting with 04C05B")
    serial = address[3:].hex().upper()
    return f"{serial[0]}-{int(serial[1:], 16):02X}{check_letter(address)}"


def normalize_barcode(barcode):
    return format_barcode(parse_barcode(barcode))
