# SLIRP networking test

With libslirp installed (4.6 or newer, 4.9 on Windows), configure finds it (or use
`--enable-slirp` to require it) and ARAnyM offers user-mode networking:
`Type = slirp` in the `[ETH0]` section, or SLIRP in the Network dialog.
It needs no TAP device, root rights or host network setup. In the guest
(FreeMiNT with the nfeth driver) use:

- Atari IP `10.0.2.15`, netmask `255.255.255.0`
- gateway `10.0.2.2`, DNS `10.0.2.3`

or DHCP. `HostIP` and `AtariIP` choose another network; the DNS server is
always one address above the gateway.

The Atari also reaches the host's own services on 127.0.0.1 at the gateway
address. Nothing can connect to the Atari unless `Forward` in `[ETH0]` says
so, for example `Forward = tcp::2323-:23` for `telnet localhost 2323` (see
doc/config).

`run.py` boots an Atari program (`guest.c`, `entry.S`) through EmuTOS that
talks to the NatFeat Ethernet interface directly. On both 10.0.2.0/24 and
10.42.0.0/24 it checks DHCP, DNS (example.com), ARP, UDP echo and HTTP
against servers on the host's 127.0.0.1, three receiver restarts, and
shutting down while the receiver is active:

```
python3 tests/slirp/run.py --emulator src/aranym --firmware PATH/emutos-aranym.img --output RESULTS
```

The host needs working DNS. `build-guest.py --verify-compiler` checks
`guest.hex` against the sources with an m68k-atari-mint cross compiler.
