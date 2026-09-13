/*
 * ex03_l2_switch — a learning bridge: MAC forwarding database (FDB) + forwarding decision.
 *
 * How an Ethernet switch works (IEEE 802.1D/Q):
 *   1. LEARN: on every frame, record (src MAC, VLAN) → ingress port, with a timestamp.
 *      If the MAC shows up on a different port, the station MOVED: update the port.
 *      Never learn multicast/broadcast source addresses (bit 0 of byte 0 set).
 *   2. FORWARD by (dst MAC, VLAN):
 *        broadcast/multicast dst  → FLOOD (all ports in the VLAN except ingress)
 *        unknown unicast          → FLOOD
 *        known, port == ingress   → FILTER (drop; the destination is on the same segment)
 *        known                    → UNICAST to that port
 *   3. AGE: entries not refreshed within aging_time are removed (default 300 s), so
 *      stations that moved or left don't black-hole traffic forever.
 *
 * Data structure: open-addressing hash table with linear probing over a
 * caller-provided power-of-two slot array (cache-friendly, no pointers, no malloc —
 * this is what you'd put in front of an ASIC's L2 table). Deletion uses
 * BACKWARD-SHIFT so no tombstones accumulate:
 *   after emptying slot i, look at the following slots j; if the entry at j could
 *   legally live at i (its home slot is not cyclically within (i, j]), move it to i
 *   and continue with the hole at j; stop at the first empty slot.
 * Keep the load factor <= 75% so probe sequences stay short.
 */
#ifndef EX03_FDB_H
#define EX03_FDB_H

#include <stddef.h>
#include <stdint.h>

struct fdb_entry {
    uint8_t mac[6];
    uint16_t vlan;
    uint16_t port;
    uint8_t used;
    uint64_t last_seen;
};

struct fdb {
    struct fdb_entry *slots;
    size_t nslots; /* power of two */
    size_t count;
    uint64_t aging_time;
};

enum { FDB_REFRESHED = 0, FDB_LEARNED = 1, FDB_MOVED = 2, FDB_FULL = -1, FDB_IGNORED = -2 };
enum fwd_action { FWD_UNICAST, FWD_FLOOD, FWD_FILTER, FWD_DROP_INVALID };

/* Returns 0, or -1 if nslots is not a power of two >= 4. Clears all slots. */
int fdb_init(struct fdb *f, struct fdb_entry *slots, size_t nslots, uint64_t aging_time);

/* Learn/refresh. Returns FDB_LEARNED, FDB_REFRESHED, FDB_MOVED, FDB_FULL (would exceed
 * 75% load), or FDB_IGNORED for a multicast/broadcast source. */
int fdb_learn(struct fdb *f, const uint8_t mac[6], uint16_t vlan, uint16_t port, uint64_t now);

/* Port for (mac, vlan), or -1 if unknown OR expired (now - last_seen >= aging_time). */
int fdb_lookup(const struct fdb *f, const uint8_t mac[6], uint16_t vlan, uint64_t now);

/* Remove one entry. Returns 1 if it existed. Must use backward-shift deletion. */
int fdb_delete(struct fdb *f, const uint8_t mac[6], uint16_t vlan);

/* Remove every expired entry. Returns how many were removed. */
size_t fdb_age(struct fdb *f, uint64_t now);

/* Full switching decision for one frame arriving on in_port (VLAN = vlan arg; tag
 * parsing is ex01's job). Frames shorter than 14 bytes → FWD_DROP_INVALID.
 * Learns the source first, then decides. *out_port is set only for FWD_UNICAST. */
enum fwd_action switch_frame(struct fdb *f, const uint8_t *frame, size_t len, uint16_t vlan,
                             uint16_t in_port, uint64_t now, uint16_t *out_port);

#endif
