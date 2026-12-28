// dispatch_tolerance.cpp -- tolerate calls to null/invalid/unregistered guest functions.
// Deduplicates unique missing targets (with caller LR) so repeated calls don't hide later ones.

#include <cstdio>
#include <mutex>
#include <unordered_set>

#include <rex/ppc/context.h>
#include <rex/runtime.h>
#include <rex/system/function_dispatcher.h>

namespace {

void NoopTrap(PPCContext& ctx, uint8_t* /*base*/) {
  static std::mutex mu;
  static std::unordered_set<uint32_t> seen;
  uint32_t target = ctx.last_indirect_target;
  uint32_t lr = static_cast<uint32_t>(ctx.lr);
  {
    std::lock_guard<std::mutex> lock(mu);
    if (seen.size() < 256 && seen.insert(target).second) {
      std::fprintf(stderr,
                   "[dispatch_tolerance] tolerated indirect call to unregistered target 0x%08X (lr=0x%08X)\n",
                   (unsigned)target, (unsigned)lr);
      if (std::FILE* f = std::fopen("dispatch_tolerance.log", "a")) {
        std::fprintf(f, "tolerated indirect call to unregistered target 0x%08X (lr=0x%08X)\n",
                     (unsigned)target, (unsigned)lr);
        std::fclose(f);
      }
    }
  }
  ctx.r3.u64 = 0;
}

}  // namespace

namespace rex::runtime {

// Overrides the SDK definition (exported; project objects link first).
::PPCFunc* ResolveIndirectFunction(uint32_t guest_address) {
  if (Runtime* rt = Runtime::instance())
    if (FunctionDispatcher* d = rt->function_dispatcher())
      if (::PPCFunc* f = d->GetFunction(guest_address))
        return f;
  return &NoopTrap;
}

}  // namespace rex::runtime
