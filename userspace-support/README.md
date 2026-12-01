# Shared package build support

`target.mk` selects the compiler, freestanding architecture flags, linker page
size, and default output directories for `ARCH=x86_64` or `ARCH=aarch64`.
Include it before deriving object paths. Explicit compiler settings are kept;
`check-elf.py ARCH LIBRARY` verifies the ELF target when packaging shared libraries.

`package.mk` uses these settings for freestanding C++ applications. Packages
that use the networking libraries should declare dependencies with deferred
expansion before including `package.mk`:

```make
EXTRA_LIBS = $(LIBNET_LIBRARY) $(BEARSSL_LIBRARY)
include ../userspace-support/package.mk
```

The shared recipe builds these libraries for the chosen architecture before
linking. It selects `library/` for x86_64 and `out-aarch64/library/` for ARM64.
Dependency builds use their canonical target directories even when the
application overrides its own `BUILD_DIR` or `OUT_DIR`.

This support does not make architecture-specific source or custom third-party
build systems portable automatically. `mixed-package.mk` additionally handles
Newlib-backed C tools; it retains separate SDK configuration.

Run target-selection regression checks with:

```sh
python3 -m unittest discover -s ../userspace-support/tests
```
