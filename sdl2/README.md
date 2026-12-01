# SDL2 for Neutrino

This package builds SDL2 with native Neutrino drivers and installs both the
shared/development libraries and public headers.

The video driver first connects to the Neutrino desktop and presents an
ARGB8888 shared-memory window. When no desktop is running, it acquires a
graphical session and scales the software framebuffer directly to the active
display. Keyboard events work in both modes. The audio driver writes 48 kHz,
stereo, signed 16-bit PCM to the HDA audio descriptor.

Build and package it with:

```sh
make package
```

The resulting x86_64 package is `out/sdl2.zip`. The staged development root
used by sibling cross-builds is `out/usr`; `tools/sdl2-config-cross` reads that
location from `SDL2_ROOT`.

This initial port provides software rendering, keyboard input, and default
audio output. Mouse, joystick, capture audio, OpenGL, and Vulkan are not yet
implemented.


For ARM64, run `make ARCH=aarch64 package`; the archive is
`out-aarch64/sdl2.zip` and its development root is `out-aarch64/usr`.
The build stores its SDK settings in a compiler launcher so subsequent CMake
builds retain the selected architecture. The native backend uses the SDK's
shared C syscall wrapper on both CPU architectures. The tracked patch in
`patches/` applies that change to the vendored SDL source before configuration.

Verification checks the ELF target, Neutrino backend symbols, and runtime
relocations supported by the selected architecture's loader. Audio output
still requires a supported audio device; ARM64 QEMU virt does not provide HDA.
