// crash_guards.h -- Minimal defensive guards for known guest loading-race NULL derefs.
//
// Used by guarded generated functions (e.g., sub_828C7E50 in mercenaries2_recomp.135.cpp).
// Header-only and macro-independent so it can be included safely in recompiled TUs.

#pragma once

#include <atomic>
#include <cstdint>
#include <cstdio>

namespace mercs2_guards {

inline void LogHashLookupGuard(const char* reason, uint32_t table_va, uint32_t key_va,
                               uint32_t buckets_va, uint32_t caller_lr) {
  static std::atomic<uint32_t> hits{0};
  const uint32_t n = hits.fetch_add(1, std::memory_order_relaxed) + 1;
  if (n <= 10 || (n % 100) == 0) {
    std::fprintf(stderr,
                 "[mercs2-guard] sub_828C7E50 prevented NULL deref (%s) #%u: "
                 "table=0x%08X key=0x%08X buckets=0x%08X lr=0x%08X\n",
                 reason, n, table_va, key_va, buckets_va, caller_lr);
  }
}

}  // namespace mercs2_guards
