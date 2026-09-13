#include "fdb.h"
#include "test.h"

static void mac_of(uint8_t m[6], uint32_t id)
{
    m[0] = 0x02; /* locally administered, unicast */
    m[1] = 0x00;
    m[2] = (uint8_t)(id >> 24);
    m[3] = (uint8_t)(id >> 16);
    m[4] = (uint8_t)(id >> 8);
    m[5] = (uint8_t)id;
}

static size_t frame(uint8_t *f, uint32_t dst, uint32_t src)
{
    memset(f, 0, 64);
    mac_of(f, dst);
    mac_of(f + 6, src);
    f[12] = 0x08;
    return 64;
}

TEST(init_validates)
{
    struct fdb f;
    struct fdb_entry s[16];
    CHECK_EQ(fdb_init(&f, s, 12, 300), -1);
    CHECK_EQ(fdb_init(&f, s, 16, 300), 0);
}

TEST(learn_refresh_move)
{
    struct fdb f;
    struct fdb_entry s[16];
    uint8_t a[6];
    mac_of(a, 1);
    fdb_init(&f, s, 16, 300);
    CHECK_EQ(fdb_learn(&f, a, 10, 3, 0), FDB_LEARNED);
    CHECK_EQ(fdb_learn(&f, a, 10, 3, 5), FDB_REFRESHED);
    CHECK_EQ(fdb_learn(&f, a, 10, 7, 6), FDB_MOVED);
    CHECK_EQ(fdb_lookup(&f, a, 10, 6), 7);
    CHECK_EQ(fdb_lookup(&f, a, 20, 6), -1); /* VLANs are separate tables */
    CHECK_EQ(fdb_learn(&f, a, 20, 1, 6), FDB_LEARNED);
    CHECK_EQ(f.count, 2);
    const uint8_t bcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    CHECK_EQ(fdb_learn(&f, bcast, 10, 1, 6), FDB_IGNORED);
}

TEST(load_factor_limit)
{
    struct fdb f;
    struct fdb_entry s[16];
    uint8_t m[6];
    fdb_init(&f, s, 16, 300);
    for (uint32_t i = 0; i < 12; i++) {
        mac_of(m, i);
        CHECK_EQ(fdb_learn(&f, m, 1, 1, 0), FDB_LEARNED);
    }
    mac_of(m, 99);
    CHECK_EQ(fdb_learn(&f, m, 1, 1, 0), FDB_FULL);
    mac_of(m, 0);
    CHECK_EQ(fdb_learn(&f, m, 1, 2, 0), FDB_MOVED); /* existing entries still update when full */
}

TEST(aging)
{
    struct fdb f;
    struct fdb_entry s[64];
    uint8_t a[6], b[6];
    mac_of(a, 1);
    mac_of(b, 2);
    fdb_init(&f, s, 64, 300);
    fdb_learn(&f, a, 1, 1, 0);
    fdb_learn(&f, b, 1, 2, 100);
    CHECK_EQ(fdb_lookup(&f, a, 1, 299), 1);
    CHECK_EQ(fdb_lookup(&f, a, 1, 300), -1); /* expired, even before fdb_age runs */
    CHECK_EQ(fdb_age(&f, 300), 1);
    CHECK_EQ(f.count, 1);
    CHECK_EQ(fdb_lookup(&f, b, 1, 300), 2);
    CHECK_EQ(fdb_age(&f, 1000), 1);
    CHECK_EQ(f.count, 0);
}

TEST(backward_shift_keeps_chains_intact)
{
    enum { SLOTS = 256, KEYS = 190, ROUNDS = 20000 };
    static struct fdb_entry s[SLOTS];
    struct fdb f;
    int present[KEYS] = {0};
    uint8_t m[6];
    fdb_init(&f, s, SLOTS, 1000000);
    uint32_t x = 12345;
    for (int r = 0; r < ROUNDS; r++) {
        x = x * 1103515245u + 12345u;
        uint32_t k = (x >> 8) % KEYS;
        mac_of(m, k);
        if (x & 0x10000) {
            int rc = fdb_learn(&f, m, 1, (uint16_t)k, 0);
            CHECK(rc == (present[k] ? FDB_REFRESHED : FDB_LEARNED));
            present[k] = 1;
        } else {
            CHECK_EQ(fdb_delete(&f, m, 1), present[k]);
            present[k] = 0;
        }
        if (r % 97 == 0) { /* periodically verify every key is still findable */
            size_t cnt = 0;
            for (uint32_t j = 0; j < KEYS; j++) {
                mac_of(m, j);
                CHECK_EQ(fdb_lookup(&f, m, 1, 0), present[j] ? (int)j : -1);
                cnt += (size_t)present[j];
            }
            CHECK_EQ(f.count, cnt);
        }
    }
}

TEST(aging_with_mixed_timestamps_under_load)
{
    enum { SLOTS = 128 };
    static struct fdb_entry s[SLOTS];
    struct fdb f;
    uint8_t m[6];
    fdb_init(&f, s, SLOTS, 50);
    for (uint32_t i = 0; i < 96; i++) {
        mac_of(m, i);
        CHECK_EQ(fdb_learn(&f, m, 1, 1, i % 2 ? 0 : 40), FDB_LEARNED); /* odd ids are older */
    }
    CHECK_EQ(fdb_age(&f, 60), 48);
    for (uint32_t i = 0; i < 96; i++) {
        mac_of(m, i);
        CHECK_EQ(fdb_lookup(&f, m, 1, 60), i % 2 ? -1 : 1);
    }
    CHECK_EQ(f.count, 48);
}

TEST(switching_decisions)
{
    struct fdb f;
    struct fdb_entry s[64];
    uint8_t fr[64];
    uint16_t out = 0;
    fdb_init(&f, s, 64, 300);

    frame(fr, 2, 1); /* host1 (port 1) → host2, unknown */
    CHECK_EQ(switch_frame(&f, fr, 64, 1, 1, 0, &out), FWD_FLOOD);
    frame(fr, 1, 2); /* host2 (port 2) replies → host1 now known */
    CHECK_EQ(switch_frame(&f, fr, 64, 1, 2, 1, &out), FWD_UNICAST);
    CHECK_EQ(out, 1);
    frame(fr, 2, 1);
    CHECK_EQ(switch_frame(&f, fr, 64, 1, 1, 2, &out), FWD_UNICAST);
    CHECK_EQ(out, 2);

    frame(fr, 2, 3); /* host3 on the same segment as host2 (port 2) */
    CHECK_EQ(switch_frame(&f, fr, 64, 1, 2, 3, &out), FWD_FILTER);

    memset(fr, 0xFF, 6); /* broadcast */
    CHECK_EQ(switch_frame(&f, fr, 64, 1, 1, 4, &out), FWD_FLOOD);

    frame(fr, 2, 1); /* same MACs, different VLAN: unknown there */
    CHECK_EQ(switch_frame(&f, fr, 64, 99, 1, 5, &out), FWD_FLOOD);

    CHECK_EQ(switch_frame(&f, fr, 10, 1, 1, 6, &out), FWD_DROP_INVALID);

    frame(fr, 2, 1); /* after aging, host2 is unknown again */
    CHECK_EQ(switch_frame(&f, fr, 64, 1, 1, 1000, &out), FWD_FLOOD);
}
