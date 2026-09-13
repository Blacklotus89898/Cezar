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


int fdb_learn(struct fdb *f, const uint8_t mac[6], uint16_t vlan, uint16_t port, uint64_t now)
{
    (void)fdb_hash;
    (void)is_multicast;
    (void)mac; (void)vlan; (void)port; (void)now;
    return FDB_FULL; /* TODO: probe; refresh/move if found; else insert (respect 75% load) */
}

int fdb_lookup(const struct fdb *f, const uint8_t mac[6], uint16_t vlan, uint64_t now)
{
    (void)f; (void)mac; (void)vlan; (void)now;
    return -1; /* TODO */
}

int fdb_delete(struct fdb *f, const uint8_t mac[6], uint16_t vlan)
{
    (void)f; (void)mac; (void)vlan;
    return 0; /* TODO: backward-shift deletion (no tombstones) */
}

size_t fdb_age(struct fdb *f, uint64_t now)
{
    (void)f; (void)now;
    return 0; /* TODO: careful — deleting shifts later entries into the slot you're on */
}

enum fwd_action switch_frame(struct fdb *f, const uint8_t *frame, size_t len, uint16_t vlan,
                             uint16_t in_port, uint64_t now, uint16_t *out_port)
{
    (void)f; (void)frame; (void)len; (void)vlan; (void)in_port; (void)now; (void)out_port;
    return FWD_DROP_INVALID; /* TODO */
}
