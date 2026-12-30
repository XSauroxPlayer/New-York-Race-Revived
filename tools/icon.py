"""Saves a program's icon as an .ico file.

    python tools\\icon.py <exe> <output.ico>
"""
import struct
import sys
from pathlib import Path

import pefile

RT_ICON, RT_GROUP_ICON = 3, 14


def main() -> None:
    pe = pefile.PE(sys.argv[1])
    kinds = {t.id: t.directory.entries for t in pe.DIRECTORY_ENTRY_RESOURCE.entries}

    def data(entry) -> bytes:
        d = entry.directory.entries[0].data.struct
        return pe.get_data(d.OffsetToData, d.Size)

    images = {e.id: data(e) for e in kinds[RT_ICON]}
    group = data(kinds[RT_GROUP_ICON][0])
    count = struct.unpack_from("<H", group, 4)[0]
    head, body = group[:6], b""
    for i in range(count):
        entry = group[6 + 14 * i:20 + 14 * i]
        image = images[struct.unpack_from("<H", entry, 12)[0]]
        head += entry[:12] + struct.pack("<I", 6 + 16 * count + len(body))
        body += image
    out = Path(sys.argv[2])
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(head + body)


if __name__ == "__main__":
    main()
