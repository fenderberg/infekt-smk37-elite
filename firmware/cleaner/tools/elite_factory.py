"""Make the initial read-only contents of the nine Elite bank sectors from the release."""
from pathlib import Path
from zipfile import ZipFile
import sys


def bank_image(archive, bank="A"):
    number = {"A": 3, "B": 4}[bank]
    image = bytearray(9 * 3840)
    patches = set()
    with ZipFile(archive) as package:
        name, = (n for n in package.namelist() if n.endswith(f"/factory_InfeKt_{bank}_001-128.syx"))
        frames = package.read(name).split(b"\xf7")
    if frames.pop():
        raise ValueError("Incomplete SysEx frame")
    for frame in frames:
        if frame.startswith(bytes.fromhex("f0 00 20 33 01 00 10") + bytes([number])):
            slot = frame[8]
            if len(frame) != 266 or sum(frame[5:-1]) % 128 != frame[-1] or slot in patches or slot >= 128:
                raise ValueError("Invalid factory patch")
            patches.add(slot)
            image[slot * 256:(slot + 1) * 256] = frame[9:-1]
        elif bank == "A" and frame.startswith(bytes.fromhex("f0 7d 49 58 01 03")):
            slot = frame[6]
            if slot not in patches or len(frame) != 30 or frame[7] != 21 or sum(frame[4:-1]) % 128 != frame[-1]:
                raise ValueError("Invalid patch extension")
            x = frame[8:-1]
            # InfeKt shx_rec_make: tail, swell and glide share the spare bits.
            record = bytearray([0x53, 6 | (x[6] & 1) | (x[7] % 32) << 3, *x[:6], *([0] * 6)])
            record[6] |= ((x[7] >> 5) & 1) << 7
            record[7] |= ((x[7] >> 6) & 1) << 7
            for i in range(4):
                record[2 + i] |= (((x[20] ^ 5) >> i) & 1) << 7
            for i, value in enumerate(x[8:20]):
                record[8 + i // 2] |= value << (4 * (i % 2))
            start = 32768 + slot * 14
            image[start:start + 14] = record
        else:
            raise ValueError("Unexpected factory SysEx frame")
    if patches != set(range(128)):
        raise ValueError("Incomplete factory bank")
    return image


if __name__ == "__main__":
    with Path(sys.argv[2]).open("w") as out:
        for bank, symbol in (("A", "elite_factory"), ("B", "elite_factory_b")):
            data = bank_image(Path(sys.argv[1]), bank)
            if bank == "B":
                data = data[:128 * 256]  # Release B has plain patches, no extension frames.
            out.write(f"static const uint8_t {symbol}[{len(data)}] = {{\n")
            for i in range(0, len(data), 32):
                out.write(", ".join(map(str, data[i:i+32])) + ",\n")
            out.write("};\n")
