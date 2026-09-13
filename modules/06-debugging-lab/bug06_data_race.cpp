// bug06_data_race — per-interface packet counters are "a bit off" under load,
// and once in a while the process crashes inside std::vector.
//
//   make lab && ./build/debug/lab/bug06_data_race        # run it 5 times: different totals?
//   make MODE=tsan lab && ./build/tsan/lab/bug06_data_race
//
// Two separate races. Fix both, then make TSan silent.
#include <atomic>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct Stats {
    std::atomic<long> rx_packets{0};
    std::mutex events_mu;
    std::vector<std::string> events;
};

static void rx_worker(Stats &st, int id)
{
    for (int i = 0; i < 200000; i++) {
        st.rx_packets++; // read-modify-write: not atomic on a plain long
        if (i % 50000 == 0) {
            std::lock_guard<std::mutex> lk(st.events_mu);
            st.events.push_back("worker " + std::to_string(id) + " checkpoint " + std::to_string(i));
        }
    }
}

int main()
{
    Stats st;
    std::vector<std::thread> ts;
    for (int t = 0; t < 4; t++)
        ts.emplace_back(rx_worker, std::ref(st), t);
    for (auto &t : ts)
        t.join();
    std::printf("rx_packets=%ld (expected 800000), events=%zu (expected 16)\n",
                (long)st.rx_packets, st.events.size());
    return 0;
}
