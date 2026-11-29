# fetch: HTTPS on the 286

`/usr/bin/fetch` copies a file from an `https:` or `http:` server, as a
small `curl` or `wget` would. It is new to the port, not 2.11BSD's. Its
options are in [`usr.bin/fetch/fetch.1`](../usr.bin/fetch/fetch.1).

```sh
fetch -O https://raw.githubusercontent.com/OWNER/REPO/main/README.md
```

A disk made before `fetch` was added has neither it nor `/dev/entropy`:
`make -C sys disk` starts the disk again from the built root, losing what
was written to the old one.

`getsrc` (`/usr/bin/getsrc`) uses it to put this tree under `/usr/src`,
from the main branch's zip archive on GitHub, for the system to build
(README, "Building on the 286").

## What it does not do

**The server is not authenticated.** The certificate and the server's
signature are hashed into the handshake, as the protocol requires, and
never looked at. Someone who can change the traffic can impersonate any
server. Verifying would need X.509, RSA and ECDSA, a set of trusted
roots and a correct clock.

It speaks one version and one of each algorithm:

| | |
|---|---|
| protocol | TLS 1.3 (RFC 8446) |
| key exchange | X25519 (RFC 7748) |
| cipher suite | `TLS_CHACHA20_POLY1305_SHA256` (RFC 8439) |
| over it | HTTP/1.1, one request a connection |

A server without TLS 1.3 or without ChaCha20 is refused. AES-128-GCM,
which TLS 1.3 requires every server to have, would reach those with TLS
1.3 and no ChaCha20; its multiplication in GF(2^128) is slow without
large tables.

## The parts

| file in `usr.bin/fetch` | |
|---|---|
| `fetch.c` | the command: URLs, sockets, HTTP, redirections, chunks |
| `tls.c` | the handshake, records, tickets and KeyUpdate |
| `sha256.c` | SHA-256, HMAC, HKDF's labels |
| `chapoly.c` | ChaCha20, Poly1305 and the AEAD |
| `x25519.c` | X25519 |
| `crypto286.s` | the inner loops of the last three |
| `random.c` | random numbers, from `/dev/entropy` |

The cryptography is K&R C that also builds on a host. On the 286 the
inner loops are in assembly, because the compiler shifts a `long` a bit
at a time and multiplies two words into a `long` by calling `lmul`, the
whole 32-bit multiplication. Each assembly routine has its C beside its
caller, under `#ifndef ASM286`.

## Randomness

The kernel's `/dev/entropy` (`sys/i286/mem.c`) is 32 bytes into which
every interrupt folds the 8253's count at that moment. A read gives them
as they are: raw material, which `random.c` hashes with the time and the
process's number. `fetch` makes its key after the name server has
answered, so that the answer's interrupts are in the pool.

**How much entropy this holds has not been measured.** On real hardware
the disk, keyboard and network time interrupts independently of the 8253.
Under QEMU the timing follows the host's, and just after a boot with no
input there may be little that an attacker could not guess.

## Speed

In QEMU, which runs far faster than a 286, a handshake takes tens of
milliseconds. On hardware nothing has been timed. Counting the assembly's
instructions at the 286's published clock counts suggests, at 8 MHz,
about 4 seconds for each of the two X25519 operations and something like
10K bytes a second for decryption. The first X25519, the key pair, is
done before connecting, so a server waits through only the second.

## Tests

```sh
make -C sys fetchtest
```

runs two things. It needs the Internet.

1. `usr.bin/fetch/test/cryptotest.py` generates cases and runs them three
   ways: the C on the host, the C on a 286 in QEMU, and the assembly
   there. What each gives is compared with Python's `hashlib` and `hmac`
   and the `openssl` command. The AEAD's expected result is put together
   from openssl's ChaCha20 and Poly1305.
2. The system boots with a network card and `fetch` copies files of this
   repository from GitHub (`sys/fetch.script`), which are compared byte
   for byte with the copies on its disk. This covers redirections, a
   chunked answer and some failures. It needs those files on the
   repository's main branch to be as they are here.

**Not tested**, since GitHub does none of it: KeyUpdate, a server that
asks for a client certificate, HelloRetryRequest (which `fetch` refuses),
a server without TLS 1.3, and a connection cut off in the middle.
