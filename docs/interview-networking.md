# Networking: interview notes

Covers the must-have (L2/L3, TCP/IP, routing) and the preferred quals (BGP, IS-IS, SR, MPLS,
EVPN, DPDK/XDP, telemetry). Exercises are in brackets.

## Layer 2

**Q: What's in an Ethernet frame?** Preamble/SFD (PHY layer), dst MAC, src MAC, optional
802.1Q tag (TPID 0x8100 + PCP/DEI/VID), EtherType (0x0800 IPv4, 0x86DD IPv6, 0x0806 ARP,
0x8847 MPLS), payload of 46–1500 bytes (jumbo up to ~9000), FCS (CRC32). Minimum frame is
64 bytes, so short frames are padded. [05/ex01]

**Q: How does a switch forward?** It learns src MAC → port per VLAN, forwards by dst MAC,
floods unknown unicast, broadcast and multicast (unless IGMP-snooped), filters when the
egress port equals the ingress port, and ages entries out (300 s default). In hardware the
table is a hash-based L2 table in the ASIC. [05/ex03]

**Q: What does STP do?** It builds a loop-free tree on a redundant L2 topology by electing a
root bridge and blocking redundant ports. RSTP (802.1w) converges in seconds. Loops are
catastrophic in L2 because frames have no TTL, so broadcast storms follow. Modern data
centres avoid STP with L3 fabrics and EVPN.

**Q: What are ARP and gratuitous ARP?** ARP resolves an IPv4 address to a MAC by broadcasting
a request and receiving a unicast reply; results go in a neighbour cache. Gratuitous ARP
announces your own mapping, used for failover (VRRP/HSRP) and duplicate-address detection.
IPv6 uses NDP (ICMPv6) instead.

**Q: What are LACP and MLAG?** LACP (802.3ad) bundles links into one logical link, and
traffic is hashed per flow across members. MLAG / vPC does the same across two chassis.

## Layer 3: IPv4 and IPv6

**Q: What's in the IPv4 header, and what does a router change?** ver/IHL, DSCP/ECN, total
length, ID, flags (DF/MF), fragment offset, TTL, protocol, header checksum, src, dst,
options. A router decrements TTL and incrementally updates the checksum (RFC 1624). It may
also rewrite DSCP, fragment (if DF isn't set) or NAT. [05/ex01]

**Q: What does IPv6 do differently?** A fixed 40-byte header with no checksum (L2 and L4
already have one). Extension headers. Routers don't fragment (only the source does, using
PMTUD). Hop limit replaces TTL. It has a flow label, and 128-bit addresses with SLAAC/NDP.

**Q: What is longest-prefix match, and how is it implemented?** Pick the most specific route
covering the destination. In software: binary/Patricia trie, multibit tries (Tree Bitmap),
DIR-24-8 (DPDK: one 16M-entry table plus overflow), Poptrie. In hardware: TCAM (parallel
ternary match with priority ordering) or algorithmic LPM in SRAM. [05/ex02]

**Q: RIB vs FIB?** The RIB holds every route from every protocol, with admin distance and
metrics. The best routes get installed into the FIB, the forwarding table that's optimised
for lookup and pushed to linecards/ASICs. Route churn → RIB → FIB download is a classic
scaling bottleneck.

**Q: What's the control plane / data plane split?** Control plane: protocols (BGP, IS-IS),
management, route computation, on general-purpose CPUs. Data plane: per-packet forwarding
in an ASIC/NPU/DPDK. Management plane: CLI, NETCONF, gNMI. CoPP (control plane policing)
protects the CPU from floods.

**Q: What happens with ECMP?** Several equal-cost next hops. A per-flow 5-tuple hash picks
one, which preserves order within a flow. Hash polarisation is a pitfall. Resilient hashing
limits remapping when a link fails. [07 RSS is the same idea]

## Layer 4

**Q: What are the TCP handshake and teardown?** SYN → SYN-ACK → ACK. Teardown: FIN/ACK in each
direction; the side that closes first goes to TIME_WAIT (2×MSL) so stray segments don't
corrupt a new connection. RST aborts.

**Q: What are TCP's reliability and flow control mechanisms?** Sequence numbers and
cumulative ACKs, with SACK for selective recovery. Retransmission uses an RTO timer and fast
retransmit after 3 duplicate ACKs. The receiver's advertised window gives flow control,
scaled by the window-scale option.

**Q: What does TCP congestion control do?** Slow start (exponential growth) → congestion
avoidance (AIMD) → multiplicative decrease on loss. Variants: Reno, CUBIC (Linux default),
BBR (model-based: bottleneck bandwidth and RTT), DCTCP (ECN-based, for data centres).

**Q: What are Nagle and delayed ACK?** Nagle batches small writes until an ACK arrives.
Delayed ACK waits up to ~40 ms to piggyback. Together they can add 40 ms stalls to
request/response traffic, which is why `TCP_NODELAY` exists. [05/ex04 test client]

**Q: UDP vs TCP?** UDP has no connection, ordering or retransmit: an 8-byte header and
message boundaries preserved. It's used for DNS, BFD, VXLAN, QUIC, and telemetry streams
where loss beats lateness.

**Q: What does `accept()` return, and what's the backlog?** A new fd per connection. The
listen backlog bounds the completed-connection (accept) queue. SYN cookies protect the
SYN queue.

## Routing protocols (preferred)

**Q: Distance-vector vs link-state vs path-vector?** DV (RIP): neighbours share distances,
Bellman-Ford, slow convergence and count-to-infinity. LS (OSPF, IS-IS): every router floods
link-state and runs Dijkstra SPF on the full topology. PV (BGP): shares full AS paths, so
loops are prevented by checking your own ASN, and policy is king.

**Q: IS-IS basics?** A link-state IGP that runs directly over L2 (not IP), with TLV-encoded
LSPs (so it's easy to extend: IPv6, SR, TE). Level-1 (intra-area) and Level-2 (backbone)
routing. The DIS on broadcast links. Hello/adjacency, CSNP/PSNP for database sync, SPF.
Favoured by large service providers for scale and extensibility.

**Q: OSPF basics (for contrast)?** Runs over IP protocol 89, with areas around area 0 and LSA
types 1–7. DR/BDR on broadcast segments. States: Down → Init → 2-Way → ExStart → Exchange →
Loading → Full.

**Q: BGP essentials?** Runs over TCP port 179. FSM: Idle → Connect → Active → OpenSent →
OpenConfirm → Established. Messages: OPEN, UPDATE, KEEPALIVE, NOTIFICATION. eBGP between
ASes (TTL 1, next-hop rewritten); iBGP within an AS (needs a full mesh or route reflectors /
confederations; next hop unchanged). Best-path order (Cisco): weight → LOCAL_PREF →
locally originated → AS_PATH length → ORIGIN → MED → eBGP over iBGP → lowest IGP metric to
next hop → oldest → lowest router ID. Address families (MP-BGP) carry IPv6, VPNv4, EVPN and
SR policies. Graceful restart and BFD speed up failure handling.

**Q: What is BFD?** Bidirectional Forwarding Detection: lightweight hellos (ms intervals,
often hardware-offloaded) that detect a forwarding-path failure in under a second and tell
BGP/IS-IS/static routes to reconverge.

**Q: How does MPLS work?** A 32-bit label stack entry (label 20 bits, TC 3, bottom-of-stack
1, TTL 8) inserted between L2 and L3. LSRs forward on the label only: push, swap, pop.
Labels come from LDP or RSVP-TE (traffic engineering), or from SR. PHP (penultimate hop
popping) saves the egress router a lookup. It enables L3VPN (VRFs + MP-BGP VPNv4 with
route distinguishers and route targets), L2VPN/pseudowires, and fast reroute.

**Q: What is Segment Routing?** Source routing: the ingress encodes the path as a list of
segments. SR-MPLS uses MPLS labels (prefix SIDs from the SRGB, adjacency SIDs), advertised
by IS-IS/OSPF extensions, so no LDP/RSVP state is needed in the core. SRv6 encodes segments
as IPv6 addresses in the SRH, with SRv6 micro-SIDs for compression. TI-LFA gives
topology-independent sub-50 ms FRR. SR-TE policies are steered with colour + endpoint.

**Q: What is EVPN?** BGP address family (AFI 25 / SAFI 70) that serves as a control plane
for L2 and L3 overlays: it distributes MAC/IP bindings instead of flood-and-learn. Route
types: 1 Ethernet A-D, 2 MAC/IP advertisement, 3 inclusive multicast (BUM), 4 Ethernet
segment (DF election), 5 IP prefix. Data planes: VXLAN (UDP 4789, 24-bit VNI) or MPLS.
Benefits: multihoming (all-active ES), ARP suppression, MAC mobility (sequence numbers),
distributed anycast gateway.

**Q: What are VRF and route leaking?** Separate routing tables on one router. Leaking uses
route targets (import/export) in MPLS VPNs, or explicit policy.

## Packet processing performance (preferred)

**Q: Why is the kernel stack "slow" for 100G?** Per-packet cost: an IRQ, sk_buff allocation,
many layers, copies between kernel and user, syscalls per send/recv, locks, cache misses.
It's fine for about 1 Mpps per core, but 100 Gbps of small packets is ~148 Mpps.

**Q: How does DPDK go faster?** A user-space PMD (poll-mode driver) with the NIC bound via
VFIO/UIO. It busy-polls pinned cores (no interrupts), uses hugepage mempools and prealloc'd
`rte_mbuf`s, processes in batches (bursts of 32), lock-free rings (`rte_ring`) between
stages, zero-copy DMA, RSS to spread flows over queues and cores, and is NUMA-aware. The
trade-off: it owns the NIC (the kernel doesn't see it) and cores sit at 100% CPU. [07 is this
architecture in miniature]

**Q: What are XDP and eBPF?** eBPF programs, verified by the kernel, run at the driver RX
hook before sk_buff allocation. They return XDP_DROP / XDP_PASS / XDP_TX / XDP_REDIRECT
(including to AF_XDP sockets for zero-copy user-space delivery). They're used for DDoS
drop, load balancing (Katran) and fast filters. Unlike DPDK, the kernel stack stays in place
for everything else. Maps give shared state with user space.

**Q: What is VPP?** Vector Packet Processing (FD.io, originally Cisco): it processes a
vector of packets through a graph of nodes, one node at a time, so each node's code and data
stay in cache. It typically runs on DPDK.

**Q: TCAM trade-offs?** O(1) parallel ternary match, which suits ACLs and LPM with priority.
But it's expensive per bit, power hungry, and capacity-limited, and updates may require
entry reshuffling.

## Telemetry (preferred)

**Q: SNMP polling vs streaming telemetry?** SNMP: pull-based, UDP, minute-scale intervals,
MIBs, and it loads the CPU when polled. Model-driven streaming telemetry: the device pushes
data defined by YANG models (OpenConfig or native) over gRPC (gNMI Subscribe: SAMPLE /
ON_CHANGE) or dial-out, encoded as protobuf (GPB/kvGPB) or JSON. Collectors like Telegraf,
pipeline and Kafka consume it. It delivers sub-second granularity at scale.

**Q: How do you build low-latency telemetry in a router?** Keep counters in the datapath as
per-core, lock-free, cache-aligned values (no locks in the fast path). A separate thread
snapshots and aggregates them, encodes off the hot path, and batches exports. For ASIC
counters, bulk DMA reads. For flows, sampled IPFIX/sFlow. For path-level latency, In-band
Network Telemetry (INT) or IOAM stamps metadata into packets. [07 `snapshot()`]

## Classic "walk me through it"

**Q: What happens when you type `curl http://example.com`?** DNS resolution (stub → recursive
resolver, UDP 53, cache). Socket and TCP connect: ARP for the gateway, SYN out through the
routing table lookup. Each router along the path does LPM, TTL decrement and ARP/next-hop
rewrite. Then the SYN-ACK, the HTTP GET, the response, a FIN. Mention the NIC (DMA into the
RX ring, IRQ → NAPI poll → IP → TCP → socket buffer → wake the process blocked in `recv`)
to show you know the kernel side.
