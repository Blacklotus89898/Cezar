# Project: `tinyrouter`, a user-space IPv4 router on Linux

A portfolio project built around **servers, Linux and networking**. You build a real router
daemon that forwards traffic between Linux network namespaces: you can `ping` and
`traceroute` through it, look at it with `tcpdump`, and manage it from a CLI. It then grows a
routing protocol, a multi-threaded dataplane, and a telemetry endpoint.

Every environment feature this needs was **verified on this machine** (WSL2 Ubuntu 22.04 as root):
network namespaces, veth pairs, TAP devices, `/sys/kernel/btf/vmlinux` (for XDP), and tcpdump.

**The scaffold lives in [`projects/tinyrouter/`](../projects/tinyrouter/README.md)** (M0 done, M1 stubs + tests; reference on the `solutions` branch). It's the project you talk about in the interview:
> *"I wrote a user-space IPv4 router in C/C++: AF_PACKET I/O, ARP, ICMP, longest-prefix-match
> forwarding, an epoll control plane with a CLI, a distance-vector routing protocol between
> instances, a multi-threaded dataplane with lock-free rings, and a pytest harness that builds
> network-namespace topologies in CI."*

---

## Lab topology

```
  ns h1                 ns r1                         ns r2                 ns h2
 ┌─────────┐         ┌─────────────────┐          ┌─────────────────┐         ┌─────────┐
 │ 10.1.0.2│─veth────│eth0 10.1.0.1    │──veth────│eth0 10.12.0.2   │─veth────│10.2.0.2 │
 │ gw .1   │         │eth1 10.12.0.1   │          │eth1 10.2.0.1    │         │ gw .1   │
 └─────────┘         │ tinyrouter      │          │ tinyrouter      │         └─────────┘
                     └─────────────────┘          └─────────────────┘
 hosts: normal kernel IP stack        routers: interfaces have NO kernel IP address and
                                      ip_forward = 0 → the kernel ignores the traffic, YOUR daemon handles it
```
Key trick: the router namespaces' interfaces are up but **unaddressed**, so the kernel won't
answer ARP or forward. Your daemon owns the IPs in its own config and does everything over raw sockets.

---

## Milestones

Each milestone ends with a **demo command** that proves it works. Suggested pace: M0–M4 over
one long weekend, then a milestone or two per week.

### M0: Lab automation (Bash) · ½ day
- `lab/topo.sh up|down`: create namespaces and veth pairs, set MACs and host IPs and default gateways, disable `ip_forward` and IPv6 on the router namespaces, bring links up. It must be idempotent.
- Learn: `ip netns`, `ip link`, `ip addr`, `ip route`, `sysctl`, `set -euo pipefail`.
- **Demo:** `ip netns exec h1 ping 10.1.0.1` fails (nobody answers yet), and `ip netns exec r1 tcpdump -eni eth0` shows h1's ARP requests.

### M1: Raw packet I/O · 1 day
- Open `socket(AF_PACKET, SOCK_RAW, htons(ETH_P_ALL))`, get the ifindex and MAC via `ioctl(SIOCGIFINDEX / SIOCGIFHWADDR)`, `bind` to one interface, enable promiscuous mode (`PACKET_ADD_MEMBERSHIP`), and `recv`/`send` whole Ethernet frames.
- A `--dump` mode prints a one-line decode per frame (reuse **05/ex01** `parse_packet`).
- Learn: sockets beyond TCP, `sockaddr_ll`, ioctl, capabilities (`CAP_NET_RAW`).
- **Demo:** your dump output matches `tcpdump -eni eth0` for h1's pings.

### M2: ARP · 1 day
- Answer ARP requests for the router's IPs. Keep an **ARP cache** (IP → MAC, with aging via **05/ex03**-style hashing) and learn from requests and replies.
- To forward to an unresolved next hop: queue the packet (a small bounded per-neighbour queue), send an ARP request, flush the queue on reply, and drop and count it on timeout.
- **Demo:** `ip netns exec h1 ip neigh` shows the router's MAC. `arping` gets replies.

### M3: IPv4 + ICMP · 1 day
- Validate IPv4 (checksum, lengths). Answer **ICMP echo** to the router's own addresses.
- Generate **ICMP Time Exceeded** and **Destination Unreachable**, including the original IP header plus 8 bytes, with correct ICMP checksums.
- **Demo:** `ip netns exec h1 ping -c3 10.1.0.1` works.

### M4: Forwarding · 1–2 days
- Routing table: **05/ex02** LPM trie, with connected routes derived from interface config plus static routes from a config file.
- The fast path: LPM → TTL decrement with **incremental checksum** (05/ex01) → resolve the next hop via ARP → rewrite src/dst MAC → send on the egress interface.
- Per-interface and per-drop-reason counters.
- **Demo:** `ip netns exec h1 ping 10.2.0.2` works across r1 and r2. `ip netns exec h1 traceroute -n 10.2.0.2` shows `10.1.0.1`, `10.12.0.2`, `10.2.0.2`. Pinging a missing prefix returns "Destination Net Unreachable".

### M5: Event loop + control plane · 2 days
- One **epoll** loop (**05/ex04**) watching: every raw socket, a **timerfd** (ARP aging, route timers), a **signalfd** (SIGTERM for clean shutdown, SIGHUP to reload config; **04/ex03**), and a **UNIX domain socket** for management.
- `trctl` client: `show interfaces`, `show ip route`, `show arp`, `show counters`, `ip route add/del`, `clear counters`. Use a line-based protocol; a length-prefixed binary one is a stretch.
- Run as a proper daemon: log to stderr/syslog with levels, set `O_CLOEXEC` everywhere, and handle `EINTR`/`EAGAIN` correctly.
- **Demo:** `ip netns exec r1 trctl show ip route` while traffic flows. A route change takes effect without a restart. `kill -HUP` reloads the config.

### M6: Multi-threaded dataplane · 2–3 days
- An RX thread per interface; a hash of the 5-tuple dispatches to worker threads via **SPSC rings** (03/ex03, the **capstone** design); workers pinned with `pthread_setaffinity_np`; per-worker counters aligned with `alignas(64)`.
- **Route updates under traffic:** the control plane builds a new table and publishes it with an atomic pointer swap. Workers announce quiescent points, and the old table is freed only after every worker has passed one (**RCU-style**).
- Measure throughput with `iperf3` between h1 and h2 (`apt install iperf3`) with 1, 2 and 4 workers. Explain the numbers (veth and AF_PACKET copies will bound them).
- **Demo:** `make tsan && ./lab/stress.sh` shows no ThreadSanitizer reports while routes flap every 10 ms under iperf3 load.

### M7: A routing protocol · 3–5 days (pick one)
**Option A: distance vector (RIPv2-like), the easier one**
- UDP port 520 between routers, periodic full updates plus triggered updates, **split horizon with poison reverse**, route timeout and garbage collection, metric 16 = infinity.
- Build a **triangle** topology (r1, r2, r3) so there are alternate paths.
- **Demo:** `ip -n r2 link set eth1 down`, then watch traceroute switch paths. Measure the convergence time, explain count-to-infinity, and show how poison reverse helps.

**Option B: link state (OSPF/IS-IS-like), the more impressive one**
- Hellos with neighbour state and dead intervals, LSA origination with sequence numbers and aging, reliable flooding, **Dijkstra SPF** (LeetCode 743 is your warm-up), and installing results into the RIB and FIB.
- Add **BFD-lite** hellos (every 50 ms, 3 missed = down) for fast failure detection.
- **Demo:** the same link-failure test, with sub-second reconvergence. `trctl show ospf database`.

**Option C: interoperate with real software (the most industry-relevant).** Run **FRR** (`apt install frr`) in another namespace. Implement the BGP session state machine (OPEN, KEEPALIVE, NOTIFICATION, UPDATE parsing for IPv4 unicast NLRI) and learn routes from FRR's `bgpd`. Doing this against a real implementation is great interview material.

### M8: Telemetry · 1 day
- Expose `/metrics` over HTTP/1.1 from the epoll loop (Prometheus text format: per-interface rx/tx/drops, per-reason drops, route count, SPF runs, convergence times). Or stream JSON counters every second over TCP to subscribers (a model-driven-telemetry flavour).
- **Demo:** `ip netns exec r1 curl -s 10.1.0.1:9100/metrics`. (Give the management listener its own address or namespace-side veth, or expose it on the UNIX socket and bridge it.)

### M9: Test harness + CI (Python/Bash) · 1–2 days
- A `pytest` fixture that creates and tears down the topology per test, starts the daemons, and asserts ping, traceroute hops, convergence after a link-down, counter values and a clean shutdown.
- Build matrix: debug, ASan+UBSan, TSan. A fuzz target for the packet parser (libFuzzer via clang, or a mutation loop like 05/ex01's).
- A **GitHub Actions** workflow: ubuntu-latest runners have passwordless `sudo`, so netns tests run in CI.
- **Demo:** a green CI badge in the README.

### Stretch goals
- **XDP fast path:** an eBPF program on the veth that counts, drops ACL'd traffic, or redirects the fast path (clang + `libbpf-dev` + `bpftool`; BTF is present).
- **PACKET_MMAP (TPACKET_V3)** zero-copy ring I/O instead of `recv`/`send`, then **AF_XDP**.
- VLAN sub-interfaces (802.1Q), **MPLS** label push/swap/pop, IPv6 + NDP, ECMP with a resilient hash.
- A **DPDK** build in a real VM with virtio NICs.

---

## Which course concepts each milestone exercises

| Concept | Milestones |
|---|---|
| Bits, byte order, checksums, safe parsing | M1–M4, M7 |
| Pools, ring buffers, hash tables, tries | M2 (ARP cache, queues), M4 (LPM), M6 |
| RAII, move semantics, smart pointers (if C++) | M5–M8 |
| Threads, SPSC rings, atomics, false sharing, RCU | M6 |
| Syscalls, fds, epoll, timerfd, signalfd, UNIX sockets, daemons | M1, M5, M8 |
| Namespaces, veth, capabilities, sysctl | M0, M9 |
| Ethernet, ARP, IPv4, ICMP, LPM, TTL | M1–M4 |
| Distance-vector / link-state / BGP, BFD, convergence | M7 |
| Telemetry, counters, observability | M5, M8 |
| gdb, ASan, TSan, strace, tcpdump, profiling | every milestone |
| Bash, Python, pytest, CI | M0, M9 |

## Suggested layout
```
projects/tinyrouter/
├── lab/topo.sh, lab/triangle.sh, lab/stress.sh
├── src/io/        af_packet.c           (raw socket I/O)
├── src/net/       eth.c arp.c ipv4.c icmp.c   (reuse your course parser/checksums)
├── src/fib/       lpm.c rib.cpp          (trie + RIB with route sources)
├── src/dp/        dataplane.cpp          (workers, rings, counters)
├── src/cp/        main.cpp loop.cpp cli.cpp config.cpp rip.cpp|ospf.cpp
├── tools/trctl.c
├── tests/         test_forwarding.py test_convergence.py conftest.py
├── Makefile       (debug/asan/tsan/release like the course)
└── .github/workflows/ci.yml
```

## Smaller alternatives (if you want something lighter first)
| Project | Focus | Scope |
|---|---|---|
| **epoll HTTP/1.1 server → reverse proxy/load balancer** | event loops, parsing, timeouts, keep-alive, health checks, round-robin / least-conn / consistent hashing | 1–2 weeks |
| **Redis-like KV server** | epoll, RESP protocol parsing, an append-only persistence log, fork-based snapshots (COW!), leader→follower replication | 2–3 weeks |
| **Packet sniffer + flow exporter** | AF_PACKET or libpcap, flow table with aging, top talkers, IPFIX/JSON export | 1 week |

`tinyrouter` is the best match for this job description. It covers everything in the other three projects, plus routing.
