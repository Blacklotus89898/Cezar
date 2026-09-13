#include "forwarder.hpp"
#include "test.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

namespace {

#ifdef __SANITIZE_THREAD__
constexpr int kPackets = 20000;
#else
constexpr int kPackets = 200000;
#endif
constexpr int kFlows = 1000;
constexpr std::uint32_t kNoRoute = 99;

std::uint32_t ip(int a, int b, int c, int d)
{
    return (std::uint32_t)a << 24 | (std::uint32_t)b << 16 | (std::uint32_t)c << 8 | (std::uint32_t)d;
}

struct Flow {
    std::uint32_t src, dst;
    std::uint16_t sport, dport;
    std::uint8_t ttl;
    std::uint32_t expect_nh; // kNoRoute if no route
};

struct Rng {
    std::uint64_t s;
    std::uint32_t next()
    {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        return (std::uint32_t)(s >> 33);
    }
};

void put16(std::uint8_t *p, std::uint16_t v) { p[0] = (std::uint8_t)(v >> 8); p[1] = (std::uint8_t)v; }
void put32(std::uint8_t *p, std::uint32_t v) { put16(p, (std::uint16_t)(v >> 16)); put16(p + 2, (std::uint16_t)v); }

// Ethernet + IPv4 + UDP (UDP checksum 0 = none), valid IP header checksum.
void make_packet(Packet &pk, const Flow &f, std::uint64_t seq, bool corrupt)
{
    std::memset(pk.data, 0, sizeof pk.data);
    std::uint8_t *d = pk.data;
    d[0] = 0x02; d[5] = 0x01; d[6] = 0x02; d[11] = 0x02;
    put16(d + 12, 0x0800);
    std::uint8_t *iph = d + 14;
    iph[0] = 0x45;
    put16(iph + 2, 20 + 8 + 16);
    iph[8] = f.ttl;
    iph[9] = 17;
    put32(iph + 12, f.src);
    put32(iph + 16, f.dst);
    std::uint32_t sum = 0;
    for (int i = 0; i < 20; i += 2)
        sum += (std::uint32_t)(iph[i] << 8 | iph[i + 1]);
    while (sum >> 16)
        sum = (sum & 0xFFFF) + (sum >> 16);
    put16(iph + 10, (std::uint16_t)~sum);
    if (corrupt)
        iph[10] ^= 0x5A;
    std::uint8_t *udp = iph + 20;
    put16(udp, f.sport);
    put16(udp + 2, f.dport);
    put16(udp + 4, 8 + 16);
    put32(udp + 8, (std::uint32_t)seq);
    pk.len = 14 + 20 + 8 + 16;
    pk.seq = seq;
}

struct Fixture {
    rt *table;
    std::vector<Flow> flows;
    Fixture()
    {
        table = rt_create();
        rt_insert(table, ip(10, 0, 0, 0), 8, 0);
        rt_insert(table, ip(10, 1, 0, 0), 16, 1);
        rt_insert(table, ip(172, 16, 0, 0), 12, 2);
        rt_insert(table, ip(192, 168, 1, 0), 24, 3);
        Rng r{2024};
        for (int i = 0; i < kFlows; i++) {
            Flow f{};
            f.src = ip(100, r.next() % 256, r.next() % 256, 1 + r.next() % 254);
            f.sport = (std::uint16_t)(1024 + r.next() % 60000);
            f.dport = (std::uint16_t)(r.next() % 2 ? 443 : 179);
            f.ttl = (r.next() % 20 == 0) ? 1 : 64; // 5% of flows are about to expire
            switch (r.next() % 5) {
            case 0: f.dst = ip(10, 2 + r.next() % 200, r.next() % 256, 1); f.expect_nh = 0; break;
            case 1: f.dst = ip(10, 1, r.next() % 256, 7); f.expect_nh = 1; break;
            case 2: f.dst = ip(172, 16 + r.next() % 16, 3, 3); f.expect_nh = 2; break;
            case 3: f.dst = ip(192, 168, 1, r.next() % 256); f.expect_nh = 3; break;
            default: f.dst = ip(8, 8, r.next() % 256, 8); f.expect_nh = kNoRoute; break;
            }
            flows.push_back(f);
        }
    }
    ~Fixture() { rt_destroy(table); }
};

struct Expected {
    std::uint64_t forwarded = 0, drop_parse = 0, drop_no_route = 0, drop_ttl = 0;
    std::vector<std::uint64_t> per_nh = std::vector<std::uint64_t>(4, 0);
};

// Drive `n` packets through fw and return what should have happened.
Expected drive(Forwarder &fw, const Fixture &fx, int n, std::vector<int> *flow_of_seq = nullptr)
{
    Expected e;
    Rng r{77};
    Packet pk;
    for (int i = 0; i < n; i++) {
        int fi = (int)(r.next() % kFlows);
        const Flow &f = fx.flows[fi];
        bool corrupt = r.next() % 100 == 0;
        make_packet(pk, f, (std::uint64_t)i, corrupt);
        if (flow_of_seq)
            flow_of_seq->push_back(fi);
        fw.submit(pk);
        if (corrupt)
            e.drop_parse++;
        else if (f.expect_nh == kNoRoute)
            e.drop_no_route++;
        else if (f.ttl <= 1)
            e.drop_ttl++;
        else {
            e.forwarded++;
            e.per_nh[f.expect_nh]++;
        }
    }
    return e;
}

} // namespace

TEST(stop_is_safe_without_start_and_twice)
{
    Fixture fx;
    Forwarder fw(2, fx.table, 4);
    fw.stop();
    fw.stop();
    CHECK_EQ(fw.snapshot().rx, 0);
}

TEST(counters_match_expected)
{
    Fixture fx;
    Forwarder fw(4, fx.table, 4);
    fw.start();
    Expected e = drive(fw, fx, kPackets);
    fw.stop();
    Telemetry t = fw.snapshot();
    CHECK_EQ(t.rx, kPackets);
    CHECK_EQ(t.drop_parse, e.drop_parse);
    CHECK_EQ(t.drop_no_route, e.drop_no_route);
    CHECK_EQ(t.drop_ttl, e.drop_ttl);
    CHECK_EQ(t.forwarded, e.forwarded);
    CHECK_EQ(t.per_nexthop.size(), 4);
    for (int i = 0; i < 4 && t.per_nexthop.size() == 4; i++)
        CHECK_EQ(t.per_nexthop[i], e.per_nh[i]);
    std::printf("    rx=%llu fwd=%llu parse=%llu noroute=%llu ttl=%llu\n", (unsigned long long)t.rx,
                (unsigned long long)t.forwarded, (unsigned long long)t.drop_parse,
                (unsigned long long)t.drop_no_route, (unsigned long long)t.drop_ttl);
}

TEST(flow_affinity_and_per_flow_order)
{
    Fixture fx;
    Forwarder fw(4, fx.table, 4);
    fw.start();
    std::vector<int> flow_of_seq;
    Expected e = drive(fw, fx, kPackets, &flow_of_seq);
    fw.stop();

    std::map<int, std::size_t> worker_of_flow;
    std::map<int, std::uint64_t> last_seq;
    std::uint64_t total = 0, violations = 0, bad_ttl = 0, bad_nh = 0;
    for (std::size_t w = 0; w < fw.workers(); w++) {
        for (const Forwarded &rec : fw.output(w)) {
            total++;
            int fi = flow_of_seq[rec.seq];
            auto it = worker_of_flow.find(fi);
            if (it == worker_of_flow.end())
                worker_of_flow[fi] = w;
            else if (it->second != w)
                violations++; // a flow was split across workers
            auto ls = last_seq.find(fi);
            if (ls != last_seq.end() && rec.seq <= ls->second)
                violations++; // reordered within a flow
            last_seq[fi] = rec.seq;
            bad_ttl += rec.ttl_after != 63;
            bad_nh += rec.nexthop != fx.flows[fi].expect_nh;
        }
    }
    CHECK_EQ(total, e.forwarded);
    CHECK_EQ(violations, 0);
    CHECK_EQ(bad_ttl, 0);
    CHECK_EQ(bad_nh, 0);
}

TEST(rss_spreads_load)
{
    Fixture fx;
    Forwarder fw(4, fx.table, 4);
    fw.start();
    drive(fw, fx, kPackets);
    fw.stop();
    Telemetry t = fw.snapshot();
    CHECK_EQ(t.per_worker_rx.size(), 4);
    for (std::uint64_t rx : t.per_worker_rx) {
        double share = (double)rx / kPackets;
        std::printf("    worker share %.1f%%\n", share * 100);
        CHECK(share > 0.10 && share < 0.45);
    }
}

TEST(snapshot_while_running_is_monotonic)
{
    Fixture fx;
    Forwarder fw(3, fx.table, 4);
    fw.start();
    std::atomic<bool> done{false};
    std::atomic<std::uint64_t> regressions{0}, polls{0};
    std::thread poller([&] {
        std::uint64_t prev = 0;
        while (!done.load()) {
            std::uint64_t rx = fw.snapshot().rx;
            if (rx < prev)
                regressions++;
            prev = rx;
            polls++;
        }
    });
    drive(fw, fx, kPackets);
    fw.stop();
    done = true;
    poller.join();
    CHECK_EQ(regressions.load(), 0);
    CHECK(polls.load() > 0);
    CHECK_EQ(fw.snapshot().rx, kPackets);
}

TEST(scaling_report)
{
    Fixture fx;
    for (std::size_t n : {1u, 2u, 4u}) {
        Forwarder fw(n, fx.table, 4);
        fw.start();
        auto t0 = std::chrono::steady_clock::now();
        drive(fw, fx, kPackets);
        fw.stop();
        double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("    %zu worker(s): %.2f Mpps  (MODE=release for meaningful numbers)\n", n,
                    kPackets / secs / 1e6);
        CHECK_EQ(fw.snapshot().rx, kPackets);
    }
}
