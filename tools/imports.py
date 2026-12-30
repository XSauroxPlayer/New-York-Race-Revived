"""Full import list of the given PE files (per DLL, names or ordinals)."""
import struct, sys
for path in sys.argv[1:]:
    d = open(path, 'rb').read()
    pe = struct.unpack_from('<I', d, 0x3c)[0]
    n = struct.unpack_from('<H', d, pe + 6)[0]
    s = pe + 24 + struct.unpack_from('<H', d, pe + 20)[0]
    sec = [struct.unpack_from('<4I', d, s + 40 * i + 8) for i in range(n)]
    off = lambda r: next(p + r - v for vs, v, rs, p in sec if v <= r < v + max(vs, rs))
    cstr = lambda o: d[o:d.index(b'\0', o)].decode('latin1')
    print('==', path, 'time stamp 0x%08x' % struct.unpack_from('<I', d, pe + 8)[0])
    o = off(struct.unpack_from('<I', d, pe + 24 + 104)[0])
    while True:
        oft, _, _, name, ft = struct.unpack_from('<5I', d, o)
        if not name: break
        t, out = off(oft or ft), []
        while (v := struct.unpack_from('<I', d, t)[0]):
            out.append('#%d' % (v & 0xffff) if v >> 31 else cstr(off(v) + 2)); t += 4
        print(' ', cstr(off(name)) + ':', ' '.join(out) if not out[0].startswith('#') else '%d ordinals' % len(out))
        o += 20
