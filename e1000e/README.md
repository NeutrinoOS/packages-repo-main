# e1000e

The Intel device implementation is shared across CPU architectures. It uses
Neutrino's driver services for coherent DMA allocation, ordered MMIO, DMA
ownership barriers, and PCI MSI routing. It contains no native CPU assembly
or architecture includes.

Build the selected module with `make ARCH=x86_64 package` or
`make ARCH=aarch64 package`. ARM64 output is kept under `out-aarch64`.
The ARM64 kernel's native module relocator remains incomplete; its QEMU
development image links this same source as a built-in driver instead.

See the sibling kernel's `docs/driver-portability.md` for contracts, platform
capabilities, and integration checks. Polling is used when available; the
platform may reject MSI routing without requiring driver CPU conditionals.
