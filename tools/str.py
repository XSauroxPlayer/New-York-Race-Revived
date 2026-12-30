"""Prints the printable strings of a file. Usage: python tools/str.py file [min length]"""
import re
import sys
n = int(sys.argv[2]) if len(sys.argv) > 2 else 5
for m in re.finditer(rb'[\x20-\x7e\xa0-\xff]{%d,}' % n, open(sys.argv[1], 'rb').read()):
    print(hex(m.start()), m.group().decode('latin1'))
