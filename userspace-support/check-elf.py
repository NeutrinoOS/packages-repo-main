"""Validate Neutrino ELF64 PIEs/DSOs and optionally loader-supported relocations."""
import argparse
from pathlib import Path
import re
import struct
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--readelf', help='also validate runtime relocation types with this tool')
parser.add_argument('arch', choices=('x86_64', 'aarch64'))
parser.add_argument('filenames', nargs='+')
args = parser.parse_args()
machine = {'x86_64': 62, 'aarch64': 183}[args.arch]
allowed = {
    'x86_64': {'R_X86_64_RELATIVE', 'R_X86_64_64', 'R_X86_64_GLOB_DAT', 'R_X86_64_JUMP_SLOT'},
    'aarch64': {'R_AARCH64_RELATIVE', 'R_AARCH64_ABS64', 'R_AARCH64_GLOB_DAT', 'R_AARCH64_JUMP_SLOT'},
}[args.arch]
for filename in args.filenames:
    with Path(filename).open('rb') as library:
        header = library.read(20)
    if (len(header) != 20 or header[:6] != b'\x7fELF\x02\x01'
            or struct.unpack_from('<HH', header, 16) != (3, machine)):
        parser.exit(1, f'{filename}: expected a little-endian ELF64 PIE/shared library for {args.arch}\n')
    if args.readelf:
        result = subprocess.run([args.readelf, '-rW', filename], check=True,
                                text=True, capture_output=True)
        unsupported = set(re.findall(r'\bR_[A-Z0-9_]+\b', result.stdout)) - allowed
        if unsupported:
            parser.exit(1, f'{filename}: unsupported dynamic relocations: {", ".join(sorted(unsupported))}\n')
