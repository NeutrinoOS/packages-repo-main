# zlib for Neutrino

This package builds the zlib 1.3.2 shared and static libraries for Neutrino.
It is used by FFmpeg's PNG decoder and is also packaged with its public
headers for other applications.

Place the upstream zlib checkout at `src/`:

```sh
git clone --branch v1.3.2 --depth 1 https://github.com/madler/zlib.git src
```

Build, validate, and package it with:

```sh
make
make verify
make package
```

The source tree retains zlib's upstream license in `src/LICENSE`.

`make ARCH=aarch64 package` builds against Neutrino's ARM64 Newlib SDK and
produces `out-aarch64/zlib.zip`. x86_64 remains the default. Both targets use
shared target settings and validate the ELF machine and loader-supported
runtime relocations. Package versioning is independent of the upstream
library version: the shared library remains `libz.so.1.3.2` with SONAME
`libz.so.1`.
