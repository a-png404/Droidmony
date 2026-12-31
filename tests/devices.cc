// Multi-device Vulkan registry and semaphore ring lifecycle (drivers/vulkan/devices.h).
// On the computer: c++ -std=c++20 -pthread -o /tmp/devices tests/devices.cc && /tmp/devices
#include <atomic>
#include <cstdio>
#include <thread>
#include <vector>
#include "../drivers/vulkan/devices.h"

struct SpinLock {
  std::atomic_flag f = ATOMIC_FLAG_INIT;
  void lock() { while (f.test_and_set(std::memory_order_acquire)) std::this_thread::yield(); }
  void unlock() { f.clear(std::memory_order_release); }
};

struct FakeDev { int id; };
struct FakeQ { int id; };
struct FakeSem { int dev_id; int seq; explicit operator bool() const { return seq != 0; } };

using Reg = Devices<FakeDev*, FakeQ*, FakeSem, SpinLock>;

static int bad;
static void is(bool ok, const char* what) {
  if (!ok) { std::printf("wrong: %s\n", what); bad++; }
}

int main() {
  Reg r;
  FakeDev d1{1}, d2{2}, d3{3};
  FakeQ q1{10}, q2{20}, q3{30}, qunknown{99};

  // Single-device fallback when queue wasn't tracked via vkGetDeviceQueue
  is(r.first() == nullptr, "initial primary is null");
  is(r.add(&d1, false), "add d1");
  is(r.first() == &d1, "primary becomes d1");
  is(!r.roaa_of(&d1), "d1 roaa is false");
  FakeDev* got = nullptr;
  int next_sem = 1;
  is(r.with_queue(&qunknown, [&](FakeDev* d, FakeSem& s) {
    got = d;
    s = {d->id, next_sem++};
  }), "single-device unknown queue fallback");
  is(got == &d1, "fallback picks d1");

  // Multi-device isolation and explicit queue ownership
  is(r.add(&d2, true), "add d2");
  is(r.first() == &d1, "primary stays d1");
  is(r.roaa_of(&d2), "d2 roaa is true");
  is(r.bind_queue(&d1, &q1), "bind q1 to d1");
  is(r.bind_queue(&d2, &q2), "bind q2 to d2");
  is(!r.bind_queue(&d3, &q3), "reject queue bind for unregistered device");
  is(!r.with_queue(&qunknown, [&](FakeDev*, FakeSem&) {}), "unknown queue rejected with multiple devices");

  for (unsigned i = 0; i < Reg::RING + 5; i++) {
    is(r.with_queue(&q2, [&](FakeDev* d, FakeSem& s) {
      is(d == &d2, "q2 routes to d2");
      if (!s) s = {d->id, next_sem++};
      else is(s.dev_id == 2, "d2 ring contains only d2 semaphores");
    }), "use q2");
  }
  is(r.with_queue(&q1, [&](FakeDev* d, FakeSem& s) {
    is(d == &d1, "q1 routes to d1");
    if (!s) s = {d->id, next_sem++};
    else is(s.dev_id == 1, "d1 ring contains only d1 semaphores");
  }), "use q1");

  // Destroy primary device d1: cleans only d1's semaphores, drops q1, rotates primary to d2
  unsigned d1_destroyed = 0;
  is(r.destroy(&d1, [&](FakeDev* d, const FakeSem* sems, unsigned n) {
    is(d == &d1, "destroy callback receives d1");
    d1_destroyed = n;
    for (unsigned i = 0; i < n; i++) is(sems[i].dev_id == 1, "destroyed sem belongs to d1");
  }), "destroy d1");
  is(d1_destroyed == 2, "d1 destroyed both created semaphores");
  is(r.first() == &d2, "primary rotates to d2");
  is(r.live == 1, "live count decremented");
  is(!r.destroy(&d1, [&](FakeDev*, const FakeSem*, unsigned) {}), "double destroy ignored");
  is(!r.destroy(nullptr, [&](FakeDev*, const FakeSem*, unsigned) {}), "null destroy ignored");

  // Reusing d1 and q1 addresses must not inherit stale semaphores or old device state
  is(r.add(&d1, true), "re-add d1 address");
  is(r.roaa_of(&d1), "re-added d1 gets fresh roaa");
  is(r.bind_queue(&d1, &q1), "re-bind q1");
  bool fresh = false;
  is(r.with_queue(&q1, [&](FakeDev* d, FakeSem& s) {
    is(d == &d1, "re-bound q1 routes to d1");
    fresh = !s;
    s = {100, next_sem++};
  }), "use re-bound q1");
  is(fresh, "reused device address starts with empty semaphore ring");

  // Reusing q2 address on d1 after destroying d2 must route to d1
  unsigned d2_destroyed = 0;
  is(r.destroy(&d2, [&](FakeDev* d, const FakeSem* sems, unsigned n) {
    is(d == &d2, "destroy callback receives d2");
    d2_destroyed = n;
    for (unsigned i = 0; i < n; i++) is(sems[i].dev_id == 2, "destroyed sem belongs to d2");
  }), "destroy d2");
  is(d2_destroyed == Reg::RING, "d2 destroyed all 32 ring semaphores");
  is(r.first() == &d1, "primary rotates back to d1");
  is(r.bind_queue(&d1, &q2), "bind reused q2 address to d1");
  is(r.with_queue(&q2, [&](FakeDev* d, FakeSem& s) {
    is(d == &d1, "reused q2 now routes to d1");
    is(!s || s.dev_id == 100, "reused q2 sees only d1 semaphores");
  }), "use reused q2");

  // Sequential churn beyond MAX_DEVS reclaims slots cleanly
  is(r.destroy(&d1, [&](FakeDev*, const FakeSem*, unsigned) {}), "destroy final d1");
  is(r.first() == nullptr && r.live == 0 && r.nqueues == 0, "empty state after destroying all");
  for (int i = 0; i < Reg::MAX_DEVS * 4; i++) {
    FakeDev tmp{1000 + i};
    FakeQ tmpq{2000 + i};
    is(r.add(&tmp, (i & 1) != 0), "churn add");
    is(r.first() == &tmp, "churn primary");
    is(r.bind_queue(&tmp, &tmpq), "churn bind");
    is(r.with_queue(&tmpq, [&](FakeDev* d, FakeSem& s) { s = {d->id, 1}; }), "churn use");
    unsigned nd = 0;
    is(r.destroy(&tmp, [&](FakeDev*, const FakeSem*, unsigned n) { nd = n; }), "churn destroy");
    is(nd == 1 && r.first() == nullptr, "churn cleaned");
  }

  // Fill table to capacity and reject overflow cleanly while updating fallback_roaa
  FakeDev pool[Reg::MAX_DEVS + 1];
  for (int i = 0; i < Reg::MAX_DEVS; i++) {
    pool[i] = {i + 1};
    is(r.add(&pool[i], true), "fill add");
  }
  pool[Reg::MAX_DEVS] = {999};
  is(!r.add(&pool[Reg::MAX_DEVS], false), "reject overflow past MAX_DEVS");
  is(!r.roaa_of(&pool[Reg::MAX_DEVS]), "overflowed device uses fallback_roaa");
  is(r.roaa_of(&pool[0]), "tracked device preserves its own roaa");
  for (int i = 0; i < Reg::MAX_DEVS; i++) {
    is(r.destroy(&pool[i], [&](FakeDev*, const FakeSem*, unsigned) {}), "drain destroy");
  }
  is(r.first() == nullptr && r.live == 0, "empty after drain");
  is(r.resolve([](FakeDev* d, const char*) -> int { return d ? d->id : -1; }, "x") == 0, "resolve returns null when empty");

  // Concurrent operations on independent devices + primary destruction vs resolve()
  FakeDev da{1};
  FakeQ qa{1}, qb{2};
  is(r.add(&da, true) && r.bind_queue(&da, &qa), "setup da");
  std::atomic<bool> stop{false};
  std::atomic<int> bad_atomic{0};
  std::thread t1([&] {
    int seq = 1;
    while (!stop.load(std::memory_order_relaxed)) {
      r.with_queue(&qa, [&](FakeDev* d, FakeSem& s) {
        if (d != &da) bad_atomic.fetch_add(1, std::memory_order_relaxed);
        if (!s) s = {d->id, seq++};
        else if (s.dev_id != da.id) bad_atomic.fetch_add(1, std::memory_order_relaxed);
      });
    }
  });
  std::thread t2([&] {
    while (!stop.load(std::memory_order_relaxed)) {
      int got_id = r.resolve([](FakeDev* d, const char*) -> int { return d->id; }, "vkQueueSubmit");
      if (got_id <= 0) bad_atomic.fetch_add(1, std::memory_order_relaxed);
    }
  });
  for (int i = 0; i < 500; i++) {
    // Heap-allocate db and free it immediately after destroy() so ASan/TSan catches any UAF in resolve()
    FakeDev* db = new FakeDev{2 + i};
    is(r.add(db, (i & 1) == 0), "concurrent add db");
    is(r.bind_queue(db, &qb), "concurrent bind qb");
    is(r.with_queue(&qb, [&](FakeDev* d, FakeSem& s) {
      if (d != db) bad_atomic.fetch_add(1, std::memory_order_relaxed);
      if (!s) s = {d->id, i + 1};
      else if (s.dev_id != db->id) bad_atomic.fetch_add(1, std::memory_order_relaxed);
    }), "concurrent use qb");
    unsigned nd = 0;
    is(r.destroy(db, [&](FakeDev* d, const FakeSem* sems, unsigned n) {
      if (d != db) bad_atomic.fetch_add(1, std::memory_order_relaxed);
      nd = n;
      for (unsigned k = 0; k < n; k++) if (sems[k].dev_id != db->id) bad_atomic.fetch_add(1, std::memory_order_relaxed);
    }), "concurrent destroy db");
    delete db;
    if (nd != 1) { std::printf("wrong: concurrent nd=%u\n", nd); bad++; }
  }
  stop.store(true, std::memory_order_relaxed);
  t1.join();
  t2.join();
  is(r.destroy(&da, [&](FakeDev*, const FakeSem*, unsigned) {}), "drop da before primary rotation test");
  // Also rotate primary itself under concurrent resolve() to verify zero UAF on primary teardown
  stop.store(false, std::memory_order_relaxed);
  std::thread t3([&] {
    while (!stop.load(std::memory_order_relaxed)) {
      int got_id = r.resolve([](FakeDev* d, const char*) -> int { return d->id; }, "vkCreateImage");
      if (got_id < 0) bad_atomic.fetch_add(1, std::memory_order_relaxed);
    }
  });
  for (int i = 0; i < 500; i++) {
    FakeDev* dp = new FakeDev{100 + i};
    is(r.add(dp, true), "primary churn add");
    is(r.destroy(dp, [&](FakeDev*, const FakeSem*, unsigned) {}), "primary churn destroy");
    delete dp;
  }
  stop.store(true, std::memory_order_relaxed);
  t3.join();
  bad += bad_atomic.load(std::memory_order_relaxed);

  std::puts(bad ? "FAILED" : "devices: ok");
  return bad != 0;
}
