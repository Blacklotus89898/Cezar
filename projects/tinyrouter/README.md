# tinyrouter

A user-space IPv4 router for Linux, written in C: raw AF_PACKET I/O, ARP, ICMP,
longest-prefix-match forwarding, an epoll control plane, a routing protocol, a multi-threaded
dataplane and telemetry. It's tested end-to-end in network namespaces.

```
  ns h1                 ns r1                        ns r2                 ns h2
  10.1.0.2 ──veth── eth0 [10.1.0.1]  eth1 [10.12.0.1] ──veth── eth0 [10.12.0.2]  eth1 [10.2.0.1] ──veth── 10.2.0.2
```
Router interfaces have no kernel IP address and kernel forwarding is off. **tinyrouter does
all the work.**

## Status

| Milestone | Feature | Status |
|---|---|---|
| M0 | Lab topology (`lab/topo.sh`) | ✅ provided |
| M1 | Raw packet I/O + frame decoder (`--dump`, `--arping`) | 🚧 **your turn**: `src/io/af_packet.c`, `src/net/eth.c` |
| M2 | ARP responder + cache | ⬜ |
| M3 | IPv4 validation + ICMP echo / errors | ⬜ |
| M4 | LPM forwarding, TTL, traceroute works | ⬜ |
| M5 | epoll event loop, timerfd/signalfd, `trctl` CLI | ⬜ |
| M6 | Multi-threaded dataplane, lock-free rings, RCU route updates | ⬜ |
| M7 | Routing protocol (distance-vector / link-state / BGP with FRR) | ⬜ |
| M8 | `/metrics` telemetry | ⬜ |
| M9 | pytest harness + CI | 🟡 started (M0–M1 tests; CI job `tinyrouter` in the root workflow) |

Full plan with demos for each milestone: [docs/ROADMAP.md](docs/ROADMAP.md).

## Quick start (WSL Ubuntu, as root)

```bash
cd /mnt/c/Users/songy/Cezar/projects/tinyrouter
make unit                       # C unit tests for the decoder (fails until M1 is done)
make integration                # builds the namespaces and tests the real binary
make lab-up                     # play by hand:
ip netns exec r1 build/debug/tinyrouter --dump -i eth0 &
ip netns exec h1 ping -c 3 10.1.0.1          # watch h1's ARP requests appear
ip netns exec r1 build/debug/tinyrouter --arping -i eth0 --src 10.1.0.1 --target 10.1.0.2
make lab-down
```

## Working on M1

1. Read the header comments in `src/io/af_packet.h` and `src/net/eth.h`. They spell out the syscalls and the wire formats.
2. Implement `src/net/eth.c` first (pure functions): `make unit` until it's 9/9, then `make MODE=asan unit`.
3. Implement `src/io/af_packet.c`, then `make integration` until everything passes.
4. Compare with the reference: `git diff main solutions -- projects/tinyrouter/src/`.
5. Commit, tick M1 in the table above, and move on to M2 in the roadmap.

Background reading in this repo: [Lesson 04](../../docs/lessons/04-os-internals.md) (file descriptors, signals),
[Lesson 05](../../docs/lessons/05-networking.md) (Ethernet, ARP, IPv4, sockets), and `modules/05-networking/ex01_packet`.

## Layout
```
lab/topo.sh              namespaces + veth topology
src/main.c               CLI (dump / arping; router mode from M2)
src/io/af_packet.[ch]    raw socket I/O                          ← M1
src/net/eth.[ch]         Ethernet/ARP/IPv4 decode + ARP build     ← M1
tests/unit/              C unit tests (common/test.h harness)
tests/integration/       pytest: builds namespaces, runs the binary
```
