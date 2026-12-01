# libnet

Shared Neutrino library for networking and HTTP. Applications link
`libnet.so.0` and depend on the `libnet` package rather than a particular
`networkd` or `tcpd` binary.

Installed payload:

```text
/include/neutrino/net.hpp
/include/neutrino/http.hpp
/library/libnet.so.0
/library/libnet.so
```

`net.hpp` is the userspace interface to the Neutrino Network and TCP service
ABIs (connect, listen, accept, read, write, DNS, DHCP). `http.hpp` is protocol
machinery plus HTTP client (`get`, `post`, `request`) and server helpers
(request parsing and response serialization). Relative URL resolution
normalizes `.` and `..` path segments before requests are sent. Neither header
names a daemon.

Build with:

```sh
make
make package
```

For ARM64 use `make ARCH=aarch64 package`. Both libnet and BearSSL share
`userspace-support/target.mk` for compiler selection, flags and output paths.
ARM64 libraries stage in `out-aarch64/library/`; x86_64 keeps `library/`.
Objects and packages default to separate `build-aarch64/` and `out-aarch64/`
directories. Packaging rejects libraries for the wrong architecture.

`make check` exercises URL parsing, relative redirects, response status parsing
and IPv4 validation through the x86 shared library. The equivalent ARM64 check
on a Linux development host is:

```sh
make ARCH=aarch64 check TEST_RUNNER='qemu-aarch64 -L /usr/aarch64-linux-gnu'
```

These checks do not invoke Neutrino system calls or test daemon communication.
