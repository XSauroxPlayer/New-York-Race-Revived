"""Extracts an InstallShield 5 cabinet (data1.hdr + data1.cab), single volume.

Format as in unshield (github.com/twogood/unshield): common header 'ISc(', cab descriptor with the file table;
compressed files are a sequence of [u16 size][raw deflate block].

    python tools/iscab.py <dir with data1.hdr> <out dir> [--list]
"""
import os
import struct
import sys
import zlib

FILE_SPLIT, FILE_OBFUSCATED, FILE_COMPRESSED, FILE_INVALID = 1, 2, 4, 8


def u32(b, o):
    return struct.unpack_from('<I', b, o)[0]


def cstr(b, o):
    return b[o:b.index(b'\0', o)].decode('cp1252')


def read_header(hdr):
    if hdr[:4] != b'ISc(':
        raise SystemExit('not an InstallShield cab header')
    version = u32(hdr, 4)
    major = (version >> 12) & 0xf if version >> 24 == 1 else None
    if major not in (0, 5):
        raise SystemExit(f'unsupported version {version:#x}')
    cdo = u32(hdr, 12)
    fto = u32(hdr, cdo + 0x0c)
    dir_count = u32(hdr, cdo + 0x1c)
    file_count = u32(hdr, cdo + 0x28)
    base = cdo + fto
    table = [u32(hdr, base + 4 * i) for i in range(dir_count + file_count)]
    dirs = [cstr(hdr, base + table[i]) for i in range(dir_count)]
    files = []
    for i in range(file_count):
        p = base + table[dir_count + i]
        name_off, dir_index = struct.unpack_from('<II', hdr, p)
        flags = struct.unpack_from('<H', hdr, p + 8)[0]
        size, csize = struct.unpack_from('<II', hdr, p + 10)
        data_off = u32(hdr, p + 18 + 0x14)
        files.append(dict(name=cstr(hdr, base + name_off), dir=dirs[dir_index] if dir_index < dir_count else '',
                          flags=flags, size=size, csize=csize, offset=data_off))
    return files


def deobfuscate(data, seed=0):
    out = bytearray(data)
    for i, c in enumerate(out):
        c = (c ^ 0xd5) & 0xff
        c = ((c >> 2) | (c << 6)) & 0xff
        out[i] = (c - ((seed + i) % 0x47)) & 0xff
    return bytes(out)


def extract(f, cab):
    raw = cab[f['offset']:f['offset'] + f['csize']]
    if f['flags'] & FILE_OBFUSCATED:
        raw = deobfuscate(raw)
    if not f['flags'] & FILE_COMPRESSED:
        return raw
    out, p = bytearray(), 0
    while p < len(raw) and len(out) < f['size']:
        n = struct.unpack_from('<H', raw, p)[0]
        p += 2
        d = zlib.decompressobj(-15)
        out += d.decompress(raw[p:p + n]) + d.flush()
        p += n
    return bytes(out)


def main():
    src, dst = sys.argv[1], sys.argv[2]
    hdr = open(os.path.join(src, 'data1.hdr'), 'rb').read()
    files = read_header(hdr)
    if '--list' in sys.argv:
        for f in files:
            print(f"{f['flags']:2x} {f['size']:10} {f['csize']:10} {f['offset']:10}  {f['dir']}\\{f['name']}")
        return
    cab = open(os.path.join(src, 'data1.cab'), 'rb').read()
    bad = 0
    for f in files:
        if not f['flags'] & FILE_COMPRESSED and f['offset'] == 0:
            continue  # a loose file of the disc, not in the cab
        if f['flags'] & FILE_INVALID or f['flags'] & FILE_SPLIT:
            print('skipped', f['dir'], f['name'], hex(f['flags']))
            bad += 1
            continue
        data = extract(f, cab)
        if len(data) != f['size']:
            print('size mismatch', f['dir'], f['name'], len(data), f['size'])
            bad += 1
        path = os.path.join(dst, f['dir'], f['name'])
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'wb') as o:
            o.write(data)
    print(len(files), 'files,', bad, 'problems')


if __name__ == '__main__':
    main()
