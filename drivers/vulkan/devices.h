// Per-device semaphore rings, queue ownership tracking, and primary device selection for Vulkan ICD.
#pragma once

template<class DevH, class QH, class SemH, class LockT>
struct Devices {
  static constexpr int MAX_DEVS = 16;
  static constexpr int MAX_QUEUES = 128;
  static constexpr unsigned RING = 32;

  struct Entry {
    DevH dev{};
    bool roaa = true;
    LockT lock;
    SemH ring[RING]{};
    unsigned at = 0;
  };
  struct QMap {
    QH q{};
    DevH dev{};
  };

  LockT reg;
  Entry devs[MAX_DEVS]{};
  QMap queues[MAX_QUEUES]{};
  int nqueues = 0;
  int live = 0;
  DevH primary{};
  bool fallback_roaa = true;

  DevH first() const { return __atomic_load_n(&primary, __ATOMIC_ACQUIRE); }

  // Resolves a device proc on the current primary while holding reg so destroy() cannot tear it down mid-lookup.
  template<class GetProc>
  auto resolve(GetProc&& gp, const char* name) {
    reg.lock();
    DevH d = __atomic_load_n(&primary, __ATOMIC_RELAXED);
    using R = decltype(gp(d, name));
    R r = d ? gp(d, name) : R{};
    reg.unlock();
    return r;
  }

  bool add(DevH d, bool roaa) {
    if (!d) return false;
    reg.lock();
    fallback_roaa = roaa;
    Entry* slot = nullptr;
    for (auto& e : devs) {
      if (e.dev == d) { e.roaa = roaa; reg.unlock(); return true; }
      if (!e.dev && !slot) slot = &e;
    }
    if (!slot) { reg.unlock(); return false; }
    slot->dev = d;
    slot->roaa = roaa;
    slot->at = 0;
    live++;
    if (!__atomic_load_n(&primary, __ATOMIC_RELAXED))
      __atomic_store_n(&primary, d, __ATOMIC_RELEASE);
    reg.unlock();
    return true;
  }

  bool bind_queue(DevH d, QH q) {
    if (!d || !q) return false;
    reg.lock();
    bool known = false;
    for (const auto& e : devs) if (e.dev == d) { known = true; break; }
    if (!known) { reg.unlock(); return false; }
    for (int i = 0; i < nqueues; i++) {
      if (queues[i].q == q) {
        queues[i].dev = d;
        reg.unlock();
        return true;
      }
    }
    if (nqueues == MAX_QUEUES) { reg.unlock(); return false; }
    queues[nqueues++] = {q, d};
    reg.unlock();
    return true;
  }

  bool roaa_of(DevH d) {
    reg.lock();
    bool r = fallback_roaa;
    if (d) for (const auto& e : devs) if (e.dev == d) { r = e.roaa; break; }
    reg.unlock();
    return r;
  }

  // Reclaims d's slot, drops its queue mappings, rotates primary if needed, and invokes fn(d, sems, count) outside locks.
  template<class Destroy>
  bool destroy(DevH d, Destroy&& fn) {
    if (!d) return false;
    SemH dead[RING]{};
    unsigned ndead = 0;
    bool found = false;
    reg.lock();
    for (int i = 0; i < nqueues;) {
      if (queues[i].dev == d) { queues[i] = queues[--nqueues]; queues[nqueues] = {}; }
      else i++;
    }
    for (auto& e : devs) {
      if (e.dev != d) continue;
      e.lock.lock();
      for (auto& s : e.ring) {
        if (s) { dead[ndead++] = s; s = SemH{}; }
      }
      e.at = 0;
      e.dev = DevH{};
      e.roaa = true;
      live--;
      found = true;
      if (__atomic_load_n(&primary, __ATOMIC_RELAXED) == d) {
        DevH next{};
        for (const auto& o : devs) if (o.dev) { next = o.dev; break; }
        __atomic_store_n(&primary, next, __ATOMIC_RELEASE);
      }
      e.lock.unlock();
      break;
    }
    reg.unlock();
    if (found) fn(d, dead, ndead);
    return found;
  }

  // Holds only the owner device's lock while fn(owner_dev, ring_slot) runs so distinct devices stay concurrent.
  template<class Use>
  bool with_queue(QH q, Use&& fn) {
    if (!q) return false;
    reg.lock();
    DevH owner{};
    for (int i = 0; i < nqueues; i++) {
      if (queues[i].q == q) { owner = queues[i].dev; break; }
    }
    if (!owner && live == 1) owner = __atomic_load_n(&primary, __ATOMIC_RELAXED);
    Entry* slot = nullptr;
    if (owner) {
      for (auto& e : devs) if (e.dev == owner) { slot = &e; break; }
    }
    if (!slot) { reg.unlock(); return false; }
    slot->lock.lock();
    reg.unlock();
    fn(owner, slot->ring[slot->at++ & (RING - 1)]);
    slot->lock.unlock();
    return true;
  }
};
