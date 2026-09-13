#include "shared_ptr.hpp"
#include "test.h"

#include <atomic>
#include <thread>
#include <vector>

namespace {

struct Obj {
    static std::atomic<int> alive;
    int v;
    explicit Obj(int x) : v(x) { alive++; }
    ~Obj() { alive--; }
};
std::atomic<int> Obj::alive{0};

struct Node {
    static int alive;
    SharedPtr<Node> next; // strong edge
    WeakPtr<Node> parent; // weak edge breaks the cycle
    Node() { alive++; }
    ~Node() { alive--; }
};
int Node::alive = 0;

} // namespace

TEST(counts_follow_copies)
{
    Obj::alive = 0;
    {
        SharedPtr<Obj> a(new Obj(1));
        CHECK_EQ(a.use_count(), 1);
        {
            SharedPtr<Obj> b(a);
            SharedPtr<Obj> c;
            c = b;
            CHECK_EQ(a.use_count(), 3);
            CHECK(c.get() == a.get());
        }
        CHECK_EQ(a.use_count(), 1);
        CHECK_EQ(Obj::alive.load(), 1);
    }
    CHECK_EQ(Obj::alive.load(), 0);
}

TEST(move_does_not_touch_count)
{
    Obj::alive = 0;
    SharedPtr<Obj> a(new Obj(1));
    SharedPtr<Obj> b(std::move(a));
    CHECK(!a);
    CHECK_EQ(b.use_count(), 1);
    a = std::move(b);
    CHECK_EQ(a.use_count(), 1);
    a = a; // self-assignment
    CHECK_EQ(a.use_count(), 1);
    a.reset();
    CHECK_EQ(Obj::alive.load(), 0);
}

TEST(weak_ptr_observes_without_owning)
{
    Obj::alive = 0;
    WeakPtr<Obj> w;
    {
        SharedPtr<Obj> s = make_shared_ptr<Obj>(42);
        w = s;
        CHECK_EQ(s.use_count(), 1); // weak refs don't count
        CHECK(!w.expired());
        SharedPtr<Obj> locked = w.lock();
        CHECK(locked.get() != nullptr);
        if (locked)
            CHECK_EQ(locked->v, 42);
        CHECK_EQ(s.use_count(), 2);
    }
    CHECK_EQ(Obj::alive.load(), 0); // object died even though w still exists
    CHECK(w.expired());
    CHECK(!w.lock());
    // w's destructor frees the control block here — ASan will catch a leak or a double free.
}

TEST(weak_edge_breaks_cycle)
{
    Node::alive = 0;
    {
        SharedPtr<Node> root(new Node);
        CHECK(root.get() != nullptr);
        root->next = SharedPtr<Node>(new Node);
        CHECK(root->next.get() != nullptr);
        root->next->parent = root;
        CHECK_EQ(Node::alive, 2);
    }
    CHECK_EQ(Node::alive, 0);
}

TEST(concurrent_copies_are_counted_exactly)
{
    Obj::alive = 0;
    SharedPtr<Obj> root(new Obj(7));
    std::vector<std::thread> ts;
    for (int t = 0; t < 8; t++) {
        ts.emplace_back([&root] {
            for (int i = 0; i < 20000; i++) {
                SharedPtr<Obj> local(root); // each thread copies the shared instance (read-only)
                SharedPtr<Obj> moved(std::move(local));
                (void)moved;
            }
        });
    }
    for (auto &t : ts)
        t.join();
    CHECK_EQ(root.use_count(), 1);
    root.reset();
    CHECK_EQ(Obj::alive.load(), 0);
}

TEST(lock_races_with_last_release)
{
    Obj::alive = 0;
    for (int round = 0; round < 200; round++) {
        SharedPtr<Obj> *owner = new SharedPtr<Obj>(new Obj(round));
        WeakPtr<Obj> w(*owner);
        std::atomic<int> bad{0};
        std::thread locker([w, &bad, round] {
            for (int i = 0; i < 200; i++) {
                SharedPtr<Obj> s = w.lock();
                if (s && s->v != round)
                    bad++; // would indicate a resurrected/freed object
            }
        });
        delete owner; // last strong ref goes away concurrently with lock()
        locker.join();
        CHECK_EQ(bad.load(), 0);
    }
    CHECK_EQ(Obj::alive.load(), 0);
}
