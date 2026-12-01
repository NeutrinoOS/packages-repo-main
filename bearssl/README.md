# BearSSL for Neutrino
## Building/updating
1. Acquire latest BearSSL from https://bearssl.org/gitweb/?p=BearSSL;a=summary
2. Copy the `src` folder from BearSSL into `src`
3. Copy the `inc` folder from BearSSL into `include/bearssl`
4. Bump version in `package/manifest.toml`
5. Run `make package` to build the library and package it
6. Congratulations, you now have a valid BearSSL neupak package
## Target selection

`make package` builds x86_64. To cross-compile ARM64 with the GNU cross
compiler installed, run:

```sh
make ARCH=aarch64 -j8 package
```

ARM64 builds use `build-aarch64/`, `out-aarch64/bearssl.zip`, and
`out-aarch64/library/`. The existing x86_64 `library/` staging directory stays
available to x86 consumers. ARM64 consumers must link against the ARM64 staging
directory. `CC`, `CXX`, `BUILD_DIR`, and `OUT_DIR` can be overridden explicitly.
Only `x86_64` and `aarch64` are accepted as package architectures.

Both targets use the same portable BearSSL sources and disable OS entropy/time
hooks and x86 hardware acceleration. The link rejects unresolved symbols, and
packaging checks the library's ELF architecture before producing an archive.

Run the SHA-256 and AES-128 shared-library known-answer checks on Linux:

```sh
make check
make ARCH=aarch64 check TEST_RUNNER='qemu-aarch64 -L /usr/aarch64-linux-gnu'
```

The cross check requires QEMU user emulation and the cross toolchain's Linux
loader. It exercises the target library; it does not test Neutrino's loader or
provide TLS entropy integration.
