#include "fdb.h"

#include <string.h>

/* Hash (mac, vlan) → 64-bit, FNV-1a. Given, so everyone's probe sequences match. */
static uint64_t fdb_hash(const uint8_t mac[6], uint16_t vlan)
{
    uint64_t h = 1469598103934665603ull;
    for (int i = 0; i < 6; i++) {
        h ^= mac[i];
        h *= 1099511628211ull;
    }
    h ^= vlan & 0xFF;
    h *= 1099511628211ull;
    h ^= vlan >> 8;
    h *= 1099511628211ull;
    return h;
}

static int is_multicast(const uint8_t mac[6])
{
    return mac[0] & 1;
}

int fdb_init(struct fdb *f, struct fdb_entry *slots, size_t nslots, uint64_t aging_time)
{
    if (nslots < 4 || (nslots & (nslots - 1)))
        return -1;
    memset(slots, 0, nslots * sizeof *slots);
    f->slots = slots;
    f->nslots = nslots;
    f->count = 0;
    f->aging_time = aging_time;
    return 0;
}

/* Index of the matching slot, or of the empty slot where probing stopped (with *found = 0). */
static size_t probe(const struct fdb *f, const uint8_t mac[6], uint16_t vlan, int *found)
{
    size_t mask = f->nslots - 1;
    size_t i = fdb_hash(mac, vlan) & mask;
    for (size_t step = 0; step < f->nslots; step++, i = (i + 1) & mask) {
        const struct fdb_entry *e = &f->slots[i];
        if (!e->used) {
            *found = 0;
            return i;
        }
        if (e->vlan == vlan && memcmp(e->mac, mac, 6) == 0) {
            *found = 1;
            return i;
        }
    }
    *found = 0;
    return f->nslots; /* table completely full, not found (can't happen at <=75% load) */
}

static int expired(const struct fdb *f, const struct fdb_entry *e, uint64_t now)
{
    return now - e->last_seen >= f->aging_time;
}

static void remove_at(struct fdb *f, size_t i)
{
    size_t mask = f->nslots - 1;
    f->slots[i].used = 0;
    f->count--;
    for (size_t j = (i + 1) & mask; f->slots[j].used; j = (j + 1) & mask) {
        size_t home = fdb_hash(f->slots[j].mac, f->slots[j].vlan) & mask;
        /* Entry at j may move to hole i unless its home lies cyclically in (i, j]. */
        int home_in_between = (i <= j) ? (home > i && home <= j) : (home > i || home <= j);
        if (!home_in_between) {
            f->slots[i] = f->slots[j];
            f->slots[j].used = 0;
            i = j;
        }
    }
}

int fdb_learn(struct fdb *f, const uint8_t mac[6], uint16_t vlan, uint16_t port, uint64_t now)
{
    if (is_multicast(mac))
        return FDB_IGNORED;
    int found;
    size_t i = probe(f, mac, vlan, &found);
    if (found) {
        struct fdb_entry *e = &f->slots[i];
        e->last_seen = now;
        if (e->port != port) {
            e->port = port;
            return FDB_MOVED;
        }
        return FDB_REFRESHED;
    }
    if ((f->count + 1) * 4 > f->nslots * 3)
        return FDB_FULL;
    struct fdb_entry *e = &f->slots[i];
    memcpy(e->mac, mac, 6);
    e->vlan = vlan;
    e->port = port;
    e->last_seen = now;
    e->used = 1;
    f->count++;
    return FDB_LEARNED;
}

int fdb_lookup(const struct fdb *f, const uint8_t mac[6], uint16_t vlan, uint64_t now)
{
    int found;
    size_t i = probe(f, mac, vlan, &found);
    if (!found || expired(f, &f->slots[i], now))
        return -1;
    return f->slots[i].port;
}

int fdb_delete(struct fdb *f, const uint8_t mac[6], uint16_t vlan)
{
    int found;
    size_t i = probe(f, mac, vlan, &found);
    if (!found)
        return 0;
    remove_at(f, i);
    return 1;
}

size_t fdb_age(struct fdb *f, uint64_t now)
{
    size_t removed = 0;
    for (size_t i = 0; i < f->nslots;) {
        if (f->slots[i].used && expired(f, &f->slots[i], now)) {
            remove_at(f, i); /* a later entry may have shifted into i: re-check i */
            removed++;
        } else {
            i++;
        }
    }
    /* Backward shift can wrap an unexpired entry from slot 0.. into the tail and an
     * expired one from the tail into slot 0.., which we already passed: sweep again
     * until clean (rare; bounded by the probe chain crossing the wrap). */
    for (size_t i = 0; i < f->nslots; i++) {
        if (f->slots[i].used && expired(f, &f->slots[i], now)) {
            remove_at(f, i);
            removed++;
            i = (size_t)-1;
        }
    }
    return removed;
}

enum fwd_action switch_frame(struct fdb *f, const uint8_t *frame, size_t len, uint16_t vlan,
                             uint16_t in_port, uint64_t now, uint16_t *out_port)
{
    if (len < 14)
        return FWD_DROP_INVALID;
    const uint8_t *dst = frame, *src = frame + 6;
    fdb_learn(f, src, vlan, in_port, now); /* a full table still forwards: flooding is the fallback */
    if (is_multicast(dst))
        return FWD_FLOOD;
    int port = fdb_lookup(f, dst, vlan, now);
    if (port < 0)
        return FWD_FLOOD;
    if ((uint16_t)port == in_port)
        return FWD_FILTER;
    *out_port = (uint16_t)port;
    return FWD_UNICAST;
}
