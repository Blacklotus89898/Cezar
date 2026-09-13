// bug07_deadlock — moving routes between two VRFs hangs forever, sometimes.
//
//   make lab && ./build/debug/lab/bug07_deadlock
//   (in another WSL terminal while it hangs)
//   gdb -p $(pgrep bug07_deadlock)      then:  info threads / thread apply all bt
//
//   make MODE=tsan lab && ./build/tsan/lab/bug07_deadlock
//   TSan reports "lock-order-inversion (potential deadlock)" even on runs that
//   happen NOT to hang. That's why you run it in CI.
//
// The program kills itself after 10 s so a hang doesn't block you forever.
#include <cstdio>
#include <mutex>
#include <thread>
#include <unistd.h>
#include <vector>

struct Vrf {
    std::mutex mu;
    std::vector<unsigned> routes;
};

static void move_route(Vrf &from, Vrf &to)
{
    // Acquire both with deadlock avoidance (std::scoped_lock uses a lock-ordering
    // algorithm). The classic hand-rolled alternative: always lock the lower address first.
    std::scoped_lock lk(from.mu, to.mu);
    if (!from.routes.empty()) {
        to.routes.push_back(from.routes.back());
        from.routes.pop_back();
    }
}

int main()
{
    alarm(10); // SIGALRM's default action terminates the process
    Vrf red, blue;
    for (unsigned i = 0; i < 1000; i++) {
        red.routes.push_back(i);
        blue.routes.push_back(i + 100000);
    }
    std::thread t1([&] { for (int i = 0; i < 200000; i++) move_route(red, blue); });
    std::thread t2([&] { for (int i = 0; i < 200000; i++) move_route(blue, red); });
    t1.join();
    t2.join();
    std::printf("done: red=%zu blue=%zu (total must be 2000)\n", red.routes.size(), blue.routes.size());
    return 0;
}
