# Lesson 05: Networking for systems programmers

**Prepares you for:** `modules/05-networking` (packet → lpm → l2_switch → epoll_server)
**JD lines:** *"enterprise/SP networking protocols (L2/L3, TCP/IP, routing)"*, plus preferred: *"BGP, IS-IS, Segment Routing, MPLS, EVPN … DPDK, XDP"*

This is the heart of a networking-focused embedded role. You'll be expected to read a packet in hex, know
header fields and their purpose, explain how a switch and a router make forwarding decisions,
write robust parsing code, and explain event-driven servers.

**Contents**
1. [Layers and encapsulation](#1-layers-and-encapsulation)
2. [Ethernet, MAC addresses, VLANs](#2-ethernet-mac-addresses-vlans)
3. [How a switch forwards (and the hash table behind it)](#3-how-a-switch-forwards) → ex03
4. [IPv4, checksums, TTL](#4-ipv4-checksums-ttl) → ex01
5. [UDP and TCP headers](#5-udp-and-tcp-headers) → ex01
6. [Parsing packets safely in C](#6-parsing-packets-safely-in-c) → ex01
7. [IP routing and longest-prefix match](#7-ip-routing-and-longest-prefix-match) → ex02
8. [TCP behaviour you must be able to explain](#8-tcp-behaviour-you-must-be-able-to-explain)
9. [The sockets API](#9-the-sockets-api) → ex04
10. [Event-driven servers with epoll](#10-event-driven-servers-with-epoll) → ex04
11. [Routing protocols: the big picture](#11-routing-protocols-the-big-picture)
12. [Fast packet processing: kernel, DPDK, XDP](#12-fast-packet-processing-kernel-dpdk-xdp)
13. [Exercise game plans](#13-exercise-game-plans)
14. [Interview questions](#14-interview-questions)

---

## 1. Layers and encapsulation

| TCP/IP layer | OSI # | Unit | Addresses | Examples | Device |
|---|---|---|---|---|---|
| Application | 7 (5–7) | message | — | HTTP, DNS, BGP, gRPC | host |
| Transport | 4 | segment / datagram | ports | TCP, UDP | host, firewall |
| Network | 3 | packet | IP addresses | IPv4, IPv6, ICMP, (MPLS ≈ 2.5) | **router** |
| Link | 2 | frame | MAC addresses | Ethernet, 802.1Q VLAN, ARP | **switch** |
| Physical | 1 | bits | — | optics, copper, PHY | transceiver |

Each layer wraps the one above it:
```
 ┌────────────┬───────────┬────────────┬─────────────────────┬─────┐
 │ Ethernet   │ IPv4      │ TCP        │ application payload │ FCS │
 │ 14 bytes   │ 20+ bytes │ 20+ bytes  │                     │ 4   │
 └────────────┴───────────┴────────────┴─────────────────────┴─────┘
   frame ◄──────────────────────────────────────────────────────────►
                packet ◄───────────────────────────────────►
                            segment ◄───────────────────────►
```
- **MTU** (maximum transmission unit) is the largest L3 packet a link carries: 1500 bytes for Ethernet by default, ~9000 with jumbo frames.
- TCP's **MSS** = MTU − IP header − TCP header = 1460 for a 1500 MTU.

---

## 2. Ethernet, MAC addresses, VLANs

### Frame format
```
 0                   6                   12      14                          14+N
 ├───────────────────┼───────────────────┼───────┼─────────────────────────────┼──────┤
 │ destination MAC   │ source MAC        │ type  │ payload (46..1500 bytes)    │ FCS  │
 └───────────────────┴───────────────────┴───────┴─────────────────────────────┴──────┘
 (the preamble/SFD before and the FCS after are handled by the NIC; your buffer usually starts at dst MAC)
```
**EtherType** (big-endian): `0x0800` IPv4 · `0x86DD` IPv6 · `0x0806` ARP · `0x8100` 802.1Q VLAN tag · `0x8847` MPLS · `0x88CC` LLDP.

Frames shorter than 64 bytes (including FCS) get **padded**. So a small IP packet is followed by junk padding bytes. Trust the IP header's total length, not the frame length.

### MAC addresses (48 bits)
```
 02:00:5e:10:00:01
 └┬┘
  first octet: bit 0 (LSB) = 1 → MULTICAST/BROADCAST (group) address
               bit 1       = 1 → locally administered (not vendor-assigned)
 ff:ff:ff:ff:ff:ff = broadcast
 01:00:5e:xx:xx:xx = IPv4 multicast
```

### 802.1Q VLAN tag: 4 bytes inserted after the source MAC
```
 │ dst MAC │ src MAC │ 0x8100 │ TCI (16 bits)          │ real EtherType │ payload …
                               ├───┬───┬──────────────┤
                               │PCP│DEI│  VID (12)    │
                               │ 3 │ 1 │  0..4095     │
 PCP = priority (QoS class 0-7) · DEI = drop eligible · VID = VLAN id
```
VLANs split one physical switch into separate L2 broadcast domains. MAC tables are **per VLAN**.

### ARP: finding the MAC for an IP on the local link
```
 host A (10.0.0.1) wants to send to 10.0.0.2:
 A → broadcast ff:ff:ff:ff:ff:ff   "who has 10.0.0.2? tell 10.0.0.1"
 B → unicast to A                   "10.0.0.2 is at 3c:22:fb:11:22:33"
 A caches it in its ARP/neighbour table (ip neigh)
```
For a destination **off** the subnet, the host ARPs for its **default gateway's** MAC. The IP destination stays the final host; the MAC destination is the next hop. IPv6 uses **NDP** (ICMPv6) instead of ARP.

---

## 3. How a switch forwards

A switch (or a Linux bridge) has a **forwarding database (FDB)**: (MAC, VLAN) → port.
```
 frame arrives on port 3, VLAN 10, src=AA, dst=BB

 1. LEARN   FDB[(AA,10)] = port 3, timestamp now     (if AA was on port 1 before → station MOVED)
            (never learn a multicast source address)
 2. FORWARD dst is broadcast/multicast   → FLOOD to all ports in VLAN 10 except port 3
            BB unknown                   → FLOOD  ("unknown unicast flooding")
            FDB[(BB,10)] == port 3       → FILTER (drop: BB is on the segment it came from)
            FDB[(BB,10)] == port 7       → send out port 7 only
 3. AGE     entries not refreshed for aging_time (default 300 s) are removed
```
Why aging matters: a host moves or leaves, so a stale entry would black-hole its traffic. Aging (or seeing the MAC on a new port) fixes that.

Why L2 loops are catastrophic: frames have **no TTL**, so a broadcast in a loop multiplies forever (a broadcast storm). **STP** blocks redundant links. Modern data centres use L3 fabrics with EVPN instead.

### Open-addressing hash table with linear probing (ex03)
No pointers, no malloc, one flat array. This is cache-friendly and close to how L2 tables are laid out for hardware.
```
 slots (nslots = 8, a power of two), home = hash(key) & 7

 insert K1 (home 2):  [ . | . | K1 | . | . | . | . | . ]
 insert K2 (home 2):  [ . | . | K1 | K2| . | . | . | . ]   slot 2 taken → probe 3
 insert K3 (home 3):  [ . | . | K1 | K2| K3| . | . | . ]   slot 3 taken → probe 4
 lookup K3: start at 3 → K2 (no) → 4 → K3 (found). An EMPTY slot ends the search: "not present".
```
**Deletion problem:** delete K2 by just marking slot 3 empty, and lookup K3 now stops at slot 3 ("empty") and wrongly says *not found*.

**Backward-shift deletion** (no tombstones). After emptying slot `i`, scan forward `j = i+1, i+2, …` until an empty slot:
- if the entry at `j` could legally sit at `i` (its home is **not** cyclically in `(i, j]`), move it to `i`, and slot `j` becomes the new hole;
- otherwise leave it.
```
 delete K2 at slot 3:   [ . | . | K1 | ▢ | K3| . | . | . ]   hole i=3
 j=4: K3's home is 3. Is 3 in (3,4]? No → move K3 into 3:   [ . | . | K1 | K3| ▢ | . | . | . ]   hole i=4
 j=5: empty → stop.  Lookup K3: home 3 → found ✓
```
Keep the **load factor ≤ 75%**, or probe chains get long.

"Cyclically in (i, j]" with wraparound:
```
 if i <= j:  i < home && home <= j
 else     :  i < home || home <= j      (the range wraps past the end of the array)
```

---

## 4. IPv4, checksums, TTL

### The header (20 bytes without options)
```
  0                   1                   2                   3
  0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
 +-------+-------+-----------+---+-------------------------------+
 |Version|  IHL  |   DSCP    |ECN|         Total Length          |  bytes 0-3
 +-------+-------+-----------+---+-----+-------------------------+
 |        Identification         |Flags|    Fragment Offset      |  bytes 4-7
 +---------------+---------------+-----+-------------------------+
 |      TTL      |   Protocol    |        Header Checksum        |  bytes 8-11
 +---------------+---------------+-------------------------------+
 |                        Source Address                         |  bytes 12-15
 +---------------------------------------------------------------+
 |                     Destination Address                       |  bytes 16-19
 +---------------------------------------------------------------+
 |                    Options (if IHL > 5)                        |
```
| Field | Meaning | Gotcha |
|---|---|---|
| Version | 4 | the high nibble of byte 0 |
| IHL | header length **in 32-bit words** | bytes = IHL × 4. Min 5 (20 bytes), max 15 (60 bytes) |
| DSCP/ECN | QoS class (e.g. EF = 46 for voice) / congestion marking | DSCP = byte 1 >> 2 |
| Total Length | header + data, in **bytes** | may be less than the frame (padding!) |
| ID, Flags, Frag Offset | fragmentation | flags: bit 0 reserved, DF (don't fragment), MF (more fragments). Offset is in **8-byte units** |
| TTL | decremented by every router; at 0 → drop + ICMP Time Exceeded | this is how `traceroute` works |
| Protocol | 1 ICMP, 6 TCP, 17 UDP, 89 OSPF, 47 GRE, 50 ESP | |
| Checksum | covers the **header only** | must be updated when TTL changes |

**Fragments:** only the **first** fragment (offset 0) contains the TCP/UDP header. Don't parse ports from later fragments.

### The Internet checksum (RFC 1071)
1. Add up the header as 16-bit big-endian words (treat the checksum field as 0 when computing).
2. **Fold** carries: while `sum > 0xFFFF`: `sum = (sum & 0xFFFF) + (sum >> 16)`.
3. Take the one's complement: `checksum = ~sum`.

**Worked example** (a real header; `b861` is the checksum field):
```
 45 00  00 73  00 00  40 00  40 11  [b8 61]  c0 a8  00 01  c0 a8  00 c7

   4500 + 0073 + 0000 + 4000 + 4011 + (0000) + c0a8 + 0001 + c0a8 + 00c7
 = 0x2479C
 fold: 0x479C + 0x2 = 0x479E
 ~0x479E = 0xB861   ✓ matches the header
```
**Verifying:** sum **including** the checksum field and fold. A valid header gives `0xFFFF`, so `~sum == 0`. (That's why ex01's `inet_checksum` over a valid header returns 0.)

Odd length: pad the last byte with a zero **on the right** (it's the high byte of a final word).

### Incremental update after a TTL decrement (RFC 1624)
A router rewrites the TTL of **every** packet. Recomputing the whole header is wasteful. Only one 16-bit word changed (`TTL<<8 | protocol`), so:
```
 HC' = ~( ~HC + ~m + m' )        m = old word, m' = new word, all 16-bit one's complement arithmetic (fold carries)

 TTL 0x40 → 0x3F on the header above:  m = 0x4011, m' = 0x3F11, HC = 0xB861
 ~HC = 0x479E,  ~m = 0xBFEE
 0x479E + 0xBFEE + 0x3F11 = 0x1469D → fold → 0x469E
 HC' = ~0x469E = 0xB961
 check by full recompute: the old sum 0x2479C minus 0x0100 = 0x2469C → fold 0x469E → ~ = 0xB961 ✓
```

### IPv6 in one paragraph
A fixed 40-byte header: version, traffic class, flow label, payload length, next header, hop limit, 128-bit src and dst. There's **no header checksum** (the link and transport layers have one), **no router fragmentation** (hosts use Path MTU discovery), and options live in chained **extension headers**. Addresses are written `2001:db8::1`, and neighbours are found with NDP.

---

## 5. UDP and TCP headers

### UDP: 8 bytes
```
 | src port (2) | dst port (2) | length (2) = header + data | checksum (2) |
```
The UDP checksum covers a **pseudo-header** (src IP, dst IP, zero, protocol, UDP length) plus the UDP header and data. Over IPv4, checksum `0` means "not computed". If a computed checksum comes out as 0, it's sent as `0xFFFF`.

### TCP: 20 bytes plus options
```
 | src port (2) | dst port (2) |
 | sequence number (4)         |
 | acknowledgment number (4)   |
 | data offset (4 bits) | reserved (4) | flags (8) | window (2) |
 | checksum (2) | urgent pointer (2) |
 | options (0-40 bytes: MSS, window scale, SACK, timestamps) |
 flags: CWR ECE URG ACK PSH RST SYN FIN    (FIN = 0x01, SYN = 0x02, RST = 0x04, PSH = 0x08, ACK = 0x10)
 data offset: header length in 32-bit words (like IHL) → payload starts at doff*4
```
Well-known ports: 22 SSH · 53 DNS · 80/443 HTTP(S) · 179 **BGP** · 161 SNMP · 830 NETCONF · 57400 gNMI (Cisco).

---

## 6. Parsing packets safely in C

**The golden rule:** every length in a packet is attacker-controlled. Check the length **before every read**.

### Don't do this
```c
struct iphdr *ip = (struct iphdr *)(frame + 14);   /* no length check; alignment and aliasing issues */
uint16_t len = ntohs(ip->tot_len);
memcpy(buf, ip + 1, len);                          /* len came from the packet → buffer overflow */
```

### Do this: offset-based parsing with a check before each header
```c
static uint16_t rd16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }

int parse(const uint8_t *f, size_t len) {
    if (len < 14) return ERR_TRUNCATED;                  /* Ethernet */
    size_t off = 12;
    uint16_t type = rd16(f + off); off += 2;
    if (type == 0x8100) {                                /* VLAN */
        if (len < off + 4) return ERR_TRUNCATED;
        uint16_t tci = rd16(f + off);
        type = rd16(f + off + 2);
        off += 4;
    }
    if (type != 0x0800) return NOT_IPV4;

    if (len - off < 20) return ERR_TRUNCATED;            /* the fixed IP header */
    const uint8_t *ip = f + off;
    size_t ihl = (ip[0] & 0x0F) * 4u;
    uint16_t total = rd16(ip + 2);
    if ((ip[0] >> 4) != 4 || ihl < 20 || total < ihl) return BAD_HEADER;   /* nonsense values */
    if (ihl > len - off || total > len - off) return ERR_TRUNCATED;     /* claims more than we have */
    /* ... now the IP header [ip, ip+ihl) and the packet [ip, ip+total) are safe to read ... */
}
```
Patterns to notice:
- Write `len - off < 20`, not `off + 20 > len`, when `off` is known to be `<= len`. It avoids overflow thinking.
- Validate **semantic** constraints too: IHL ≥ 5, total ≥ IHL, TCP data offset ≥ 5, UDP length ≥ 8.
- Two different errors: *truncated* (not enough bytes) versus *malformed* (the values make no sense). Routers count them separately.
- **Fuzz** your parser: mutate random bytes and lengths millions of times under ASan. ex01 has a 200k-iteration fuzz test.

### Reading a hex dump (a skill interviewers test)
```
0000  00 1b 21 3a 4f 10 3c 22 fb 11 22 33 08 00 45 00
0010  00 73 00 00 40 00 40 11 b8 61 c0 a8 00 01 c0 a8
0020  00 c7 d4 31 00 35 00 5f 00 00 ...
```
Try it yourself before opening the answer: dst MAC? src MAC? EtherType? IP version, IHL, total length? DF? TTL? protocol? src and dst IP? L4 ports and length?

<details><summary>Decoded</summary>

- dst `00:1b:21:3a:4f:10`, src `3c:22:fb:11:22:33`, type `0x0800` IPv4
- `45`: version 4, IHL 5 → 20 bytes. `00` DSCP 0. Total length `0x0073` = 115 bytes
- ID 0, flags/offset `0x4000` → DF set, offset 0. TTL `0x40` = 64. Protocol `0x11` = 17 UDP. Checksum `b861` (valid, see §4)
- src `c0 a8 00 01` = 192.168.0.1, dst `c0 a8 00 c7` = 192.168.0.199
- UDP: src port `0xd431` = 54321, dst port `0x0035` = **53 (DNS)**, length `0x005f` = 95 (= 115 − 20 ✓), checksum 0 (not computed)
</details>

---

## 7. IP routing and longest-prefix match

### Prefixes (CIDR)
`10.1.0.0/16` means "the first 16 bits are fixed": it covers 10.1.0.0 – 10.1.255.255.
```
 mask for /16 = 11111111.11111111.00000000.00000000 = 255.255.0.0 = 0xFFFF0000
 addr matches prefix/len  ⇔  (addr & mask(len)) == prefix
 /0 = default route (matches everything) · /32 = a single host
```

### A router's decision
```
 routing table                          packet to 10.1.2.3
 0.0.0.0/0      → ISP                   matches /0, /8, /16  ← all three match!
 10.0.0.0/8     → core                  LONGEST prefix wins → 10.1.0.0/16 → dist-1
 10.1.0.0/16    → dist-1
 192.168.1.0/24 → lab
```
Then the router: decrements TTL (dropping at 0), updates the checksum, looks up the next hop's MAC (ARP), rewrites the Ethernet src/dst MACs, queues the packet on the egress interface.

### RIB vs FIB
- **RIB** (routing information base): every route from every source (static, connected, OSPF, IS-IS, BGP), with administrative distance and metrics.
- **FIB** (forwarding information base): only the best routes, in a structure optimised for lookups, pushed to linecards and ASICs.

### Binary trie for LPM (ex02)
Walk the destination's bits from the most significant down. Each node can carry a route.
```
 routes: 0/0 → A,  10.0.0.0/8 (00001010) → B,  10.1.0.0/16 → C

 root [A]                         depth 0 (the /0 route lives at the root)
   └─0─ n1
        └─0─ n2 … (8 levels following the bits 0,0,0,0,1,0,1,0)
                 └─ n8 [B]        depth 8  = 10.0.0.0/8
                      └─ … 8 more levels following 00000001
                           └─ n16 [C]   depth 16 = 10.1.0.0/16

 lookup 10.1.2.3: descend following its bits; remember the LAST node that had a route:
   root [A] → … → n8 [B] → … → n16 [C] → the next bit's child doesn't exist → stop → answer C
 lookup 10.200.0.1: root [A] → … → n8 [B] → diverges from C's path → stop → answer B
```
- Insert: walk and **create** nodes for the first `len` bits, then set the route on the final node. Bits past `len` are never examined, so host bits are masked automatically (`10.1.2.3/8` is `10.0.0.0/8`).
- Lookup: at most 32 steps no matter how many routes there are.
- Remove: clear the route, then **prune** upward: delete every node that has no route and no children (remember the path in an array while descending).
- Get the bit at depth `i` (0 = MSB): `(addr >> (31 - i)) & 1`.

Faster real-world structures to name in interviews: **Patricia/radix trie** (compressed single-child chains), **multibit tries / Tree Bitmap**, **DIR-24-8** (DPDK: a 2²⁴-entry table indexed by the top 24 bits plus small overflow tables, so 1–2 memory accesses), **Poptrie**, and **TCAM** in hardware (a parallel ternary match; the entry order encodes the priority).

### ECMP
Several equal-cost next hops. Hash the **5-tuple** (src IP, dst IP, protocol, src port, dst port) to pick one, so every packet of a flow takes the same path (no reordering). The capstone uses the same idea to pick worker threads.

---

## 8. TCP behaviour you must be able to explain

### Connection setup and teardown
```
 client                     server
   │ ──── SYN seq=x ───────► │   (server in LISTEN)
   │ ◄─ SYN+ACK seq=y ack=x+1│
   │ ──── ACK ack=y+1 ─────► │   ESTABLISHED on both
   │         … data …        │
   │ ──── FIN ─────────────► │   client: FIN_WAIT_1 → (ACK) FIN_WAIT_2
   │ ◄─── ACK ──────────────│   server: CLOSE_WAIT (the app must call close())
   │ ◄─── FIN ──────────────│   server: LAST_ACK
   │ ──── ACK ─────────────► │   client: TIME_WAIT for 2×MSL, then CLOSED
```
- **TIME_WAIT** exists so delayed segments from the old connection can't be mistaken for a new one with the same 4-tuple, and so the final ACK can be retransmitted.
- Many **CLOSE_WAIT** sockets means the application forgot to `close()`. That's a leak.
- **RST** aborts immediately (connection refused, or an application crash).

### Reliability, flow control, congestion control
- **Sequence numbers + ACKs**, with retransmission on timeout (RTO) or **fast retransmit** after 3 duplicate ACKs. SACK tells the sender exactly which ranges arrived.
- **Flow control:** the receiver advertises a **window** (free buffer space), so the sender can't overrun it.
- **Congestion control:** the sender keeps a **congestion window**. **Slow start** grows it exponentially until loss or a threshold, then **congestion avoidance** grows it linearly; loss cuts it (AIMD). Algorithms: Reno, **CUBIC** (the Linux default), **BBR** (models bottleneck bandwidth and RTT), **DCTCP** (uses ECN marks in data centres).
- **Nagle's algorithm** batches small writes, and combined with **delayed ACKs** it can add ~40 ms latency. `TCP_NODELAY` disables Nagle.
- **TCP is a byte stream.** One `send` of 100 bytes may arrive as `recv`s of 60 + 40, and two sends may arrive in one recv. **You must frame messages yourself** (length prefix or delimiter). This is the #1 socket-programming bug, and ex04 tests it.
- **BGP runs over TCP** (port 179), so a BGP session inherits all of this: keepalives, hold timers, and a TCP reset tears the session down.

---

## 9. The sockets API

### A blocking TCP echo server (understand this first)
```c
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <stdio.h>

int main(void) {
    int lfd = socket(AF_INET, SOCK_STREAM, 0);                  /* 1. a TCP socket */
    int one = 1;
    setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one); /*    allow a quick restart */
    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(9000);                                /*    host → network byte order! */
    addr.sin_addr.s_addr = htonl(INADDR_ANY);                   /*    0.0.0.0 = all interfaces */
    bind(lfd, (struct sockaddr *)&addr, sizeof addr);           /* 2. claim the port */
    listen(lfd, 128);                                           /* 3. start accepting; 128 = backlog */

    for (;;) {
        int cfd = accept(lfd, NULL, NULL);                      /* 4. blocks until a client connects */
        char buf[4096];
        ssize_t n;
        while ((n = recv(cfd, buf, sizeof buf, 0)) > 0)         /* 5. recv returns 0 when the client closes */
            send(cfd, buf, (size_t)n, MSG_NOSIGNAL);            /*    (should loop for partial sends) */
        close(cfd);
    }
}
```
Test it with `nc 127.0.0.1 9000` in another terminal.

Client side: `socket` → `connect(fd, &server_addr, len)` → `send`/`recv` → `close`.

**The problem:** this server handles **one client at a time**. While it's in the inner `recv` loop, nobody else is served.
- *One thread per client* works, but costs memory and context switches at 10k clients.
- *One thread plus I/O multiplexing* is §10.

Byte order helpers: `htons`/`ntohs` (16-bit), `htonl`/`ntohl` (32-bit). `inet_pton(AF_INET, "10.0.0.1", &addr.sin_addr)` parses text into binary.

---

## 10. Event-driven servers with epoll

### Blocking vs non-blocking
```c
fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);   /* or SOCK_NONBLOCK in socket()/accept4() */
ssize_t n = recv(fd, buf, sizeof buf, 0);
/* n == -1 && (errno == EAGAIN || errno == EWOULDBLOCK) → "nothing right now". NOT an error */
```

### I/O multiplexing: wait for many fds at once
| API | Cost per call | Notes |
|---|---|---|
| `select` | O(max fd) | fd limit of 1024, rebuilds sets each call |
| `poll` | O(n fds) | no limit, but passes the whole array every call |
| `epoll` | O(ready fds) | the kernel keeps the interest list; Linux-specific |
| `io_uring` | batched | shared submission/completion rings, truly async |

### The epoll API
```c
int ep = epoll_create1(EPOLL_CLOEXEC);
struct epoll_event ev = {.events = EPOLLIN, .data.ptr = conn};   /* data: YOUR pointer/fd, returned later */
epoll_ctl(ep, EPOLL_CTL_ADD, fd, &ev);                           /* MOD to change, DEL to remove */

struct epoll_event events[64];
int n = epoll_wait(ep, events, 64, -1);                          /* -1 = block until something is ready */
for (int i = 0; i < n; i++) {
    struct conn *c = events[i].data.ptr;
    if (events[i].events & (EPOLLERR | EPOLLHUP)) { /* close */ }
    if (events[i].events & EPOLLIN)  { /* readable */ }
    if (events[i].events & EPOLLOUT) { /* writable */ }
}
```

### Level-triggered vs edge-triggered
```
 data arrives:   ──────┐ 100 bytes in buffer ┌─── you read 60 ───┐ 40 left ...
 level-triggered:      ready ready ready ready ready ready ready ready   (reported while ANY data remains)
 edge-triggered:       READY (once)                                     (reported only on the empty→non-empty edge)
```
With **edge-triggered** (`EPOLLET`), you **must** read (or accept) in a loop **until EAGAIN**. If you read 60 of 100 bytes and return to `epoll_wait`, you'll never be told about the remaining 40, and that connection stalls forever.

### Per-connection state: the heart of an event loop
A connection can't block, so each one needs buffers that survive between events:
```
 struct conn { int fd; buffer in; buffer out; }

 on EPOLLIN:  loop recv() until EAGAIN → append to `in`
              while `in` contains '\n': handle one line, append the response to `out`, remove the line from `in`
              the partial tail stays in `in` for next time            ← message framing over a byte stream
              try to flush `out`
 on EPOLLOUT: flush `out`: send() until empty or EAGAIN; keep whatever didn't fit
 recv() == 0 → peer closed → close. EPOLLHUP/EPOLLERR → close.
```
```
 client sends "PING\nECHO he"   then later   "llo\n"
 in after 1st event: "PING\nECHO he" → handle "PING" → in = "ECHO he"      (keep the partial line)
 in after 2nd event: "ECHO hello\n"  → handle "ECHO hello" → in = ""
```

### More production details (all tested in ex04)
- **Partial writes:** `send` may accept fewer bytes than asked when the socket buffer is full. Queue the rest in `out` and flush on EPOLLOUT.
- **Backpressure / limits:** cap the input line length (1 MiB here) so a client can't make you allocate unbounded memory.
- **SIGPIPE:** sending on a socket the peer closed raises SIGPIPE, which kills your server. Use `send(..., MSG_NOSIGNAL)` or ignore SIGPIPE.
- **Clean cross-thread shutdown:** create an `eventfd`, add it to the epoll set, and have `stop()` `write` 8 bytes to it. `epoll_wait` wakes up, and the loop sees it's the stop fd and exits.
- **Tagging fds:** `data.ptr = NULL` for the listener, `= server` for the eventfd, `= conn*` for clients. One `epoll_event` field tells you what fired.
- `accept4(lfd, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC)` in a loop until EAGAIN, because many connections can be pending on a single edge.

Scaling up: **one event loop per core** with `SO_REUSEPORT` listeners (nginx, Envoy), and kernel bypass beyond that.

---

## 11. Routing protocols: the big picture

(Preferred quals. Know the concepts and vocabulary; the details are in `docs/interview-networking.md`.)

```
                    ┌──────────────── AS 65001 (your network) ────────────────┐
  AS 65002 ═eBGP═►  │  R1 ══ IS-IS/OSPF (IGP: finds paths INSIDE the AS) ══ R2 │ ═eBGP═► AS 65003
  (peer ISP)        │   ╲______________ iBGP (via route reflector) _________╱  │  (customer)
                    └──────────────────────────────────────────────────────────┘
  IGP: which internal link path to R2?          BGP: which external networks exist, and via which exit?
```
| Protocol | Type | Key idea |
|---|---|---|
| **OSPF** | link-state IGP | routers flood LSAs, everyone builds the topology map, runs Dijkstra SPF; areas around area 0 |
| **IS-IS** | link-state IGP | same idea; runs directly over L2, TLV-based (easy to extend for IPv6/SR); Level-1/Level-2; SP favourite |
| **BGP** | path-vector EGP | TCP 179; advertises prefixes with attributes (AS_PATH, NEXT_HOP, LOCAL_PREF, MED, communities); **policy** chooses routes; eBGP between ASes, iBGP inside (route reflectors) |
| **BFD** | liveness | millisecond hellos (often in hardware) that tell BGP/IGPs a path is down, fast |
| **MPLS** | label switching | a 20-bit label pushed between L2 and L3; core routers swap labels without looking at IP; enables VPNs and traffic engineering |
| **Segment Routing** | source routing | the ingress puts the path as a stack of segments (MPLS labels = SR-MPLS, or IPv6 addresses = SRv6); IGP-distributed; no LDP/RSVP state; TI-LFA fast reroute |
| **EVPN** | BGP control plane for L2/L3 VPNs | advertises MACs/IPs via BGP (route types 1–5) instead of flood-and-learn; VXLAN or MPLS data plane; multihoming |

**Link-state in one picture.** Every router knows the whole map and computes its shortest-path tree:
```
  A ─1─ B ─1─ D          A's SPF (Dijkstra): A→B 1, A→C 4, A→D via B = 2
  └──4── C ─1─┘                              A→C via B,D = 3 (beats the direct 4)
```

**BGP best path (the first steps everyone should know):** highest weight (Cisco) → highest LOCAL_PREF → locally originated → shortest AS_PATH → lowest origin → lowest MED → eBGP over iBGP → lowest IGP cost to the next hop → … → lowest router ID.

**MPLS forwarding in one picture:**
```
 CE ─IP─► PE1 [push label 100] ─► P [swap 100→200] ─► P [pop (PHP)] ─► PE2 ─IP─► CE
          ingress LER             LSR: looks ONLY at the label           egress LER
```

---

## 12. Fast packet processing: kernel, DPDK, XDP

**The Linux kernel path per packet:** NIC DMA into the RX ring → IRQ → NAPI poll (softirq) → allocate `sk_buff` → GRO → IP → netfilter → TCP/UDP → socket queue → wake the app → copy to user in `recv()`. It's flexible, but around ~1 Mpps per core, while 100 GbE of minimum-size frames is **~148 Mpps**.

| | Kernel stack | **DPDK** | **XDP / eBPF** |
|---|---|---|---|
| Where | kernel | user space, NIC unbound from the kernel (VFIO) | in the driver, before `sk_buff` |
| How it gets packets | IRQ + NAPI | **busy-polling** PMD on pinned cores | an eBPF program per packet |
| Memory | `sk_buff` per packet | hugepage **mempools** of prealloc'd `rte_mbuf` | driver pages |
| Batching | some (GRO) | bursts of 32 | per packet, very cheap |
| Queues between stages | — | lock-free **`rte_ring`** | maps (shared with user space) |
| Result | full features | 10s of Mpps/core, 100% CPU | fast drop/redirect/LB; the kernel still handles the rest; AF_XDP for zero-copy to user space |

The recurring techniques, which the capstone reproduces in miniature:
- **RSS:** the NIC hashes the 5-tuple and puts each flow on one queue and core, so there are no locks and no reordering.
- **Poll mode:** no interrupts under load.
- **Batching:** amortise per-call costs and keep the cache warm (VPP's "vector" processing).
- **Preallocated pools** plus **SPSC rings** between pipeline stages.
- **Per-core statistics:** no shared counters, no false sharing.
- **Core isolation**, hugepages, NUMA locality.

---

## Warm-ups

- **W1. Checksum by hand.** Compute the checksum for `45 00 00 1c 00 01 00 00 40 01 [?? ??] 0a 00 00 01 0a 00 00 02`. Then write a 10-line C function and confirm.
- **W2. Hex dump.** Decode the §6 hex dump yourself on paper, without opening the answer.
- **W3. LPM by hand.** Table: `0/0→A, 172.16.0.0/12→B, 172.16.5.0/24→C, 172.16.5.128/25→D`. Next hops for 172.16.5.200? 172.16.5.7? 172.31.0.1? 172.32.0.1?
- **W4. Linear LPM in C.** An array of `{prefix, len, nh}` and a lookup that scans for the longest match. (This is the reference the ex02 tests compare your trie against.)
- **W5. Blocking echo server.** Type in §9, run it, and connect with two `nc` sessions at once. What happens to the second? Then use `strace -e trace=accept,recv,send` on it.
- **W6. Byte stream proof.** Write a client that sends `"PING\n"` one byte at a time with `usleep(100000)` between bytes to your echo server, and observe how many `recv`s the server does.

<details><summary>W1 answer</summary>

Words: `4500 001c 0001 0000 4001 0000 0a00 0001 0a00 0002`
Sum: 4500+001c = 451c; +0001 = 451d; +0000; +4001 = 851e; +0000; +0a00 = 8f1e; +0001 = 8f1f; +0a00 = 991f; +0002 = **9921**
No carry to fold. Checksum = ~0x9921 = **0x66DE**.
</details>

<details><summary>W3 answer</summary>

- 172.16.5.200 → **D** (/25 covers .128–.255)
- 172.16.5.7 → **C** (/24; not in the /25)
- 172.31.0.1 → **B** (/12 covers 172.16.0.0–172.31.255.255)
- 172.32.0.1 → **A** (outside the /12; default route)
</details>

---

## 13. Exercise game plans

### ex01_packet (≈90 min)
1. `inet_checksum`: sum 16-bit words with `(p[i] << 8) | p[i+1]`, handle the odd byte, fold, complement. Check it against the RFC example in the test.
2. `parse_packet`, in this order: Ethernet (≥14) → optional VLAN (+4) → EtherType check → IPv4 fixed header (≥20 available) → version, IHL and total-length sanity (BAD_IP_HEADER) → IHL/total vs available (TRUNCATED) → fill the IP fields → header checksum (BAD_CHECKSUM) → if frag_offset ≠ 0, stop with OK → TCP (≥20; doff ≥ 20 is BAD_L4 if not; doff ≤ l4_len) or UDP (≥8; ulen ≥ 8; ulen ≤ l4_len) → fill ports, flags, payload.
   Order of checks matters: the tests expect specific status codes.
3. `l4_checksum_valid`: return -1 unless TCP/UDP and not a fragment. UDP checksum 0 → valid. Sum the pseudo-header (src IP as two 16-bit words, dst the same, the protocol, the L4 length), then the segment bytes, fold, and valid means `== 0xFFFF`. Tip: make `sum_words(sum, data, len)` and `fold(sum)` helpers and reuse them.
4. `ipv4_decrement_ttl`: TTL ≤ 1 → -1 (leave the header unchanged). Otherwise the RFC 1624 formula from §4 on the word at bytes 8–9.
Run `MODE=asan`: the fuzz test catches any read past the buffer.

### ex02_lpm (≈60 min)
1. `bit_at(addr, i)` is given. `rt_create` is given (the root is always allocated).
2. `rt_insert`: `len > 32` → -1. Walk `len` bits, `calloc` missing children and count `t->nodes`. At the end: `is_new = !has_route`, set the route and next hop, count routes.
3. `rt_lookup`: from the root, if the node has a route, remember it and its depth. Stop at depth 32 or when a child is missing.
4. `rt_remove`: store `path[0..len]` while descending (a missing node → return 0). Clear the route, then for depth = len down to 1: if the node has a route or any child, stop; otherwise unlink it from its parent and free it.
5. `rt_destroy`: recursive free (the depth is at most 33, so recursion is fine).

### ex03_l2_switch (≈75 min)
1. Private `probe(key, &found)`: from `hash & mask`, step linearly, and return the index of the match **or** of the first empty slot.
2. `fdb_learn`: multicast src → IGNORED. If found: refresh the timestamp, and MOVED if the port changed, else REFRESHED. Not found: check `(count + 1) * 4 > nslots * 3` → FULL, otherwise fill the empty slot → LEARNED.
3. `fdb_lookup`: not found, or `now - last_seen >= aging_time` → -1.
4. Private `remove_at(i)`: backward-shift deletion from §3.
5. `fdb_age`: scan and `remove_at` expired entries. **Don't advance** after a removal, because an entry may have shifted into the slot. Handle wraparound: a simple second pass does it.
6. `switch_frame`: len < 14 → DROP. Learn the src (ignore a FULL result), multicast dst → FLOOD, lookup → unknown → FLOOD, same port → FILTER, else UNICAST with `*out_port`.

### ex04_epoll_server (≈2 h, the hardest in the module)
The creation, destruction, stop and buffer helpers are given. You write `server_run` and its helpers:
1. `on_accept`: loop `accept4(..., SOCK_NONBLOCK | SOCK_CLOEXEC)` until it fails. For each client: allocate a `struct conn`, `epoll_ctl ADD` with `EPOLLIN | EPOLLOUT | EPOLLRDHUP | EPOLLET` and `data.ptr = conn`, track it in a list (so stop can close all), `clients++`.
2. `flush_out`: loop `send(..., MSG_NOSIGNAL)`, `buf_consume` what was sent; EAGAIN → return OK (EPOLLOUT will fire later); other errors → dead.
3. `handle_line`: `commands++`, then match PING / `ECHO ` / STATS / else, appending the response to `out`.
4. `on_readable`: loop `read` until EAGAIN (0 → dead). Append to `in`. Extract every complete line with `memchr('\n')` (strip an optional `\r`), consume the processed prefix, check the max line length, then `flush_out`.
5. The main loop: `epoll_wait`, retrying on EINTR. Dispatch on `data.ptr`: NULL → accept, the server pointer → stop, otherwise a connection (ERR/HUP → close; IN/RDHUP → read; OUT → flush; close if dead).
6. On stop: close every connection (`epoll_ctl DEL`, `close`, free the buffers, `clients--`) and return 0.
Debug with `nc 127.0.0.1 <port>` by temporarily printing the port, and run `MODE=tsan` (stop comes from another thread).

---

## 14. Interview questions
1. Walk through what a switch does with a frame arriving on a port. Why does it flood unknown unicast?
2. What's in an 802.1Q tag? How does a trunk carry multiple VLANs?
3. How does ARP work? What happens when the destination is on another subnet?
4. List the IPv4 header fields. What does a router change in every packet it forwards?
5. How is the IPv4 header checksum computed? How do you update it after a TTL decrement without recomputing it?
6. Why doesn't IPv6 have a header checksum?
7. What is longest-prefix match? Implement it. How do real routers make it fast (TCAM, DIR-24-8, tries)?
8. RIB vs FIB?
9. Explain the TCP three-way handshake and TIME_WAIT. What does lots of CLOSE_WAIT indicate?
10. Flow control vs congestion control?
11. "TCP is a byte stream": what does that mean for application code?
12. How would you write a server handling 10,000 concurrent connections?
13. Level-triggered vs edge-triggered epoll? What bug does edge-triggered invite?
14. How do you handle partial writes in a non-blocking server?
15. How do you make packet parsing code safe against malicious input?
16. Explain ECMP / RSS hashing. Why hash on the 5-tuple rather than per packet?
17. Link-state vs distance-vector vs path-vector. Where do IS-IS, OSPF and BGP fit?
18. What is MPLS, and why does label switching help? What does Segment Routing change?
19. What problem does EVPN solve compared to flood-and-learn VXLAN?
20. Why is the kernel network stack slower than DPDK? What does XDP offer as a middle ground?

**Now start coding:** `make test EX=ex01_packet`, then `make MODE=asan test EX=ex01_packet`.
