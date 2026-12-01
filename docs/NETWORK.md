# Networking

2.11BSD's TCP/IP: UNIX domain and Internet sockets, IP, ICMP, ARP, UDP,
TCP, raw IP, routing, the loopback interface, an Ethernet card, and the
programs that use them.

## Using it

`make -C sys run` gives the machine an NE2000 on QEMU's own network. The
console starts single-user; control-D goes multi-user, where `/etc/netstart`
configures the interfaces and `inetd` starts.

| | |
|---|---|
| the guest | `ne0`, 10.0.2.15, `bsd286` |
| the host, and the default route | 10.0.2.2 |
| a name server | 10.0.2.3 (`/etc/resolv.conf`) |

To reach the guest's servers from the host, forward a port to them:

```sh
make -C sys run NETFLAGS="--net --hostfwd tcp:127.0.0.1:2323-:23"
```

then `telnet 127.0.0.1 2323`. Root has no password, so do not forward a
port to anything but 127.0.0.1.

QEMU's network passes TCP and UDP; ICMP beyond the gateway depends on the
host.

Programs: `ifconfig`, `route`, `ping`, `netstat`, `arp`, `trpt`,
`traceroute`, `telnet`, `ftp`, `tftp`, `rlogin`, `rsh`, `rcp`, `talk`,
`finger`, `whois`, `rwho`, `ruptime`, `hunt` (in `/usr/games`); the daemons
`inetd`, `telnetd`, `ftpd`, `tftpd`, `rlogind`, `rshd`, `rexecd`,
`fingerd`, `ntalkd`, `comsat`, `rwhod` and `syslogd`; and `logger`, `mail`,
`from` and `biff`.

`fetch`, which is not 2.11BSD's, copies files from `https:` and `http:`
servers; it does not authenticate them ([FETCH.md](FETCH.md)).

`/etc/rc` starts `syslogd`, which writes what `/etc/syslog.conf` says, and
`inetd`, which starts the rest as they are asked for. `rwhod` is off:
set `rwhod=YES` in `/etc/netstart`. Mail is local: there is no `sendmail`,
so `mail` delivers to this machine's users itself. `routed`, `named`,
`sendmail`, `identd`, `timed` and `lpd` are not ported.

## The web server

`httpd`, which is not 2.11BSD's, serves the files under `/var/www` over
HTTP/1.0: `GET` and `HEAD`, a directory's `index.html`, and nothing run on
the server. `/etc/rc.local` starts it if `/etc/httpd.conf` is there; the
file says what can be set. Requests are logged in `/usr/adm/daemonlog`. To
reach it from the host:

```sh
make -C sys run NETFLAGS="--net --hostfwd tcp:127.0.0.1:8080-:80"
```

then, once multi-user, `http://127.0.0.1:8080/`. A disk's `/var/www` serves
what the user `nobody` may read.

A read of a disk file puts its process to sleep, and `select()` always
says a disk file is ready. So the server (`usr.sbin/httpd/httpd.c`) opens
no file itself: helper processes do `stat()`, `open()` and `read()`. It
sends a helper a job, a path and an offset, down a pipe, and waits in
`select()` for the answer, at most 2K of the file, up another. A helper is
free again as soon as it has answered, so a slow client holds none; the
next piece is asked for when the last has been sent. Both run as `nobody`
with `/var/www` as their root directory.

This does not make every disk access of the server's vanish. A 2.11BSD
pipe is a file on the pipe device, its data in the buffer cache, so a
read or write of one can wait for the disk if its block has left the
cache; with a job outstanding for no longer than a helper takes, that
should be rare, but it has not been measured. The system may also swap the
server out.

The mbufs limit how many connections it can carry ([Room](#room)). On
QEMU, 16 clients at once were all served; of bursts of 24, one request in
24 sometimes failed.

## How the kernel holds it

The PDP-11 ran the network in the processor's supervisor mode, a second
64K code and data space, loaded from `/netnix`. The 286 port has one
kernel.

- `sys/ia16/net_mac.h` makes the cross-mode calls (`KScall`, `SKcall`,
  `mfsd`) plain calls and references.
- `sys/ia16/netglue.c` starts the network and is its software interrupt:
  `splx()` and `spl0()` take it when they turn interrupts on with `netisr`
  set, and so does the end of a hardware interrupt. There is one priority
  level, so `splnet` and `splimp` turn interrupts off.
- The names the two PDP-11 programs each had are one name space now.
  Upstream's `mfree`, the free mbufs, is `mbfree`: `mfree()` frees core.
  The network
  corrupted memory until it was renamed; `ld` refuses such a pair now
  (OBJECT.md).
- The network calls through the protocol and interface switches from
  whatever code segment it is in: its modules are assembled with `as -m`
  (OBJECT.md section 5).
- `sys/ia16/if_ne.c` drives the NE2000 (`if_nereg.h`), one card at I/O
  0x300, IRQ 9. `netasm.asm` has the byte-order functions and the
  checksum's inner loop, `in_cksum.c` the rest of it.

XNS and the IMP are not configured; what the programs have for them is
under `#ifdef NS` and `#ifdef IMP`.

## Room

The data segment is 64K, with about 4.7K of it free. To make room the
disk buffers' data was moved out (`sys/ia16/seg.h`), the u area made 80
clicks, 3.5K of it kernel stack (the tests use 1.5K), the ARP table
halved, and the system calls' names, which nothing in the kernel read,
left out. What the network takes of it is chiefly the mbufs: `NMBUFS` is
96 and `NMBCLUSTERS` 6 (`sys/h/mbuf.h`), against upstream's 170 and 12.

Upstream's array for the clusters was up to a mbuf short of the room that
aligning them can take, so the last one could run into whatever followed:
here the name cache's hash table, which left `namei()` looping after a
flood. It has one mbuf more (`uipc_mbuf.c`). Only a request made outside a
device's interrupt may drain the protocols for mbufs (`m_atintr`), as on
the PDP-11.

A connection this end closed first stays in TIME_WAIT for a minute,
holding four mbufs. When mbufs run out, upstream's `tcp_drain()` gives
those connections up.

With many connections busy at once, most mbufs are their sockets and
control blocks, little is left for data, and transfers crawl.

Upstream's TCP, finding no mbuf for a segment, set no timer to try again:
on a connection with nothing else to stir it the queued data stayed for
good, as FTP's "226 Transfer complete" did now and then, and a writer got
ENOBUFS for data that had been taken. The retransmit timer tries again
now (`tcp_output.c`). It was checked by making every fifth short segment
find no mbuf: upstream's code hung in the first FTP session, and the fixed
code finished eighty transfers. No test in the tree does this.

The kernel has four code segments, each held under 0xf000 bytes, loaded
one after another from 0x10000 on 4K boundaries, then the data segment.
All of it must end below 0x60000, where the boot loader reads the image
(`tools/segcheck.py`, which the build runs, checks both).

## Changes to the programs and the library

- `BYTE_ORDER` is little endian, and `pdp11` that meant 16 bits includes
  `i286`.
- `gethostbyname()` and `gethostbyaddr()` read `/etc/hosts` whenever the
  name server gives nothing, not only when there is none; upstream's
  `gethostbyaddr()` also dropped what it found there.
- `ftpd` closed a NULL file when there was no `/etc/ftpusers`.
- `ntalkd` had `gettimeofday()` write a time zone through the address of a
  pointer, over its allocator, and answered no one.
- `hunt` waited for ever for a game to answer when there was none, as
  `signal()`'s handlers restart what they interrupt.
- `strftime()`'s `%h` gave the month's full name, so `syslogd` did not
  know the time in what `syslog()` sent it; `syslog()` sends to
  `syslogd` again.
- A pty's master no longer discards the program's unread output for a
  `TIOCSETN` between modes that are not raw, and `telnetd` uses that: a
  client that refused its echo could lose `login`'s prompt.
- The termcap has an entry for `xterm-256color`, which a terminal today
  sends through `telnet`: `xterm`'s, 24 lines tall. For another size, use
  `stty rows N cols N`.
- `ftp` has more code than a segment: it is compiled with `cc286 -M` and
  placed by `user/ftp.recipe`. The 286's own `cc` has no `-M`.
- `/etc/netstart` and `/etc/inetd.conf` are set up for this machine;
  the daemons run without `tcpd`.

## Tests

`make -C sys test` runs `nettest` (`user/nettest.c`) over the loopback:
byte order, header layouts, UNIX domain sockets, UDP, TCP, `select`.

`make -C sys nettest` boots with the card (`sys/net.script`,
`tools/run286/nettest.py`): `ping` and ARP to the gateway; TCP to an echo
server on the host; datagrams in fragments, to the host and over the
loopback; TCP over a loopback that loses every fifth packet (`ifconfig lo0
debug`); the resolver, against a name server `nettest` plays; `trpt`;
`rsh`, `rcp`, `telnet`, `rlogin` and `ftp` over the loopback; the log,
mail, `finger`, `tftp`, `traceroute`, `rexec`, `rwhod`, `talk`'s call and
`hunt`'s start; and the host flooding the datagram echo server and connecting in to the telnet and FTP
servers. It needs nothing outside the machine it runs on. By hand, a name
server's answers and a connection beyond QEMU's network have worked
(`telnet` to telehack.com). `whois`, which needs a server beyond this
machine, has not been tried, nor a conversation in `talk` or a second
player in `hunt`.

Not tested: loss on the Ethernet itself, and the card saying its receive
ring overflowed, which QEMU's never does. A flood can fill QEMU's ring,
which it then writes over; the driver finds the header that is not one and
starts the ring again.

## Follow-ups

- A flood can leave the card receiving nothing more: afterwards it still
  sends, but a ping from the 286 is lost and the interface's input count
  stands still, with a few input errors counted.  It happens about one
  flood in forty, with the disk polled (2 of 88 floods) as with it run by
  interrupt (2 of 87), and is why `make -C sys nettest` fails now and then
  ("no echo after the flood").  Whether the driver or QEMU's card is at
  fault is not known.
- Room: more mbufs need more of the data segment freed.
