// xam_trace.cpp -- Optional diagnostic tracer for XAM content/UI/profile/input calls.
//
// Active only when MERCS2_XAM_TRACE=1 is set in the environment; otherwise forwards
// directly to librexruntime.dylib via dlsym(RTLD_NEXT, ...) with zero logging.
// Optional MERCS2_AUTO_START=1 injects synthetic Start / A button presses during
// automated boot testing so the Start -> Load File flow can be traced headlessly.

#include <dlfcn.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <rex/hook.h>
#include <rex/ppc/context.h>

namespace {

using RexFn = void (*)(PPCContext&, uint8_t*);

bool TraceEnabled() {
  static const bool enabled = [] {
    const char* v = std::getenv("MERCS2_XAM_TRACE");
    return v && v[0] == '1';
  }();
  return enabled;
}

bool AutoStartEnabled() {
  static const bool enabled = [] {
    const char* v = std::getenv("MERCS2_AUTO_START");
    return v && v[0] == '1';
  }();
  return enabled;
}

double ElapsedSeconds() {
  static const auto t0 = std::chrono::steady_clock::now();
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

RexFn ResolveNext(const char* sym) {
  void* p = dlsym(RTLD_NEXT, sym);
  if (!p) {
    std::fprintf(stderr, "[xam-trace] FATAL: dlsym(RTLD_NEXT, %s) failed: %s\n", sym, dlerror());
    std::abort();
  }
  return reinterpret_cast<RexFn>(p);
}

inline uint32_t LoadBE32(uint8_t* base, uint32_t addr) {
  if (!addr) return 0;
  uint32_t v = 0;
  std::memcpy(&v, base + addr, 4);
  return __builtin_bswap32(v);
}

inline uint16_t LoadBE16(uint8_t* base, uint32_t addr) {
  if (!addr) return 0;
  uint16_t v = 0;
  std::memcpy(&v, base + addr, 2);
  return __builtin_bswap16(v);
}

inline void StoreBE16(uint8_t* base, uint32_t addr, uint16_t v) {
  if (!addr) return;
  uint16_t be = __builtin_bswap16(v);
  std::memcpy(base + addr, &be, 2);
}

inline void StoreBE32(uint8_t* base, uint32_t addr, uint32_t v) {
  if (!addr) return;
  uint32_t be = __builtin_bswap32(v);
  std::memcpy(base + addr, &be, 4);
}

inline const char* SafeCStr(uint8_t* base, uint32_t addr) {
  if (!addr) return "<null>";
  return reinterpret_cast<const char*>(base + addr);
}

}  // namespace

#define FORWARD_NEXT(name) \
  static RexFn next_fn = ResolveNext(#name); \
  next_fn(ctx, base)

extern "C" REX_FUNC(__imp__XamContentCreateEnumerator) {
  const uint32_t user = ctx.r3.u32, dev = ctx.r4.u32, ctype = ctx.r5.u32,
                 cflags = ctx.r6.u32, max_items = ctx.r7.u32,
                 bufsz_ptr = ctx.r8.u32, handle_ptr = ctx.r9.u32,
                 lr = static_cast<uint32_t>(ctx.lr);
  FORWARD_NEXT(__imp__XamContentCreateEnumerator);
  if (TraceEnabled()) {
    std::fprintf(stderr,
                 "[%.3f][xam-trace] XamContentCreateEnumerator(user=%u, dev=%u, type=0x%X, "
                 "flags=0x%X, max=%u, lr=0x%08X) -> 0x%08X (handle=0x%08X, bufsz=%u)\n",
                 ElapsedSeconds(), user, dev, ctype, cflags, max_items, lr, ctx.r3.u32,
                 LoadBE32(base, handle_ptr), LoadBE32(base, bufsz_ptr));
  }
}
static rex::ppc::detail::PPCFuncRegistrar _tr_XamContentCreateEnumerator(
    "__imp__XamContentCreateEnumerator", &__imp__XamContentCreateEnumerator);

extern "C" REX_FUNC(__imp__XamContentCreateEx) {
  const uint32_t user = ctx.r3.u32, root_ptr = ctx.r4.u32, data_ptr = ctx.r5.u32,
                 flags = ctx.r6.u32, disp_ptr = ctx.r7.u32, lic_ptr = ctx.r8.u32,
                 lr = static_cast<uint32_t>(ctx.lr);
  // 9th arg (cache_size) in r9, 10th arg (content_size) in r10, 11th arg (overlapped) at r1+84
  const uint32_t ovl_ptr = LoadBE32(base, ctx.r1.u32 + 84);
  const uint32_t dev_id = data_ptr ? LoadBE32(base, data_ptr + 0) : 0;
  const uint32_t ctype = data_ptr ? LoadBE32(base, data_ptr + 4) : 0;
  const char* fname = data_ptr ? SafeCStr(base, data_ptr + 0x108) : "<null>";
  FORWARD_NEXT(__imp__XamContentCreateEx);
  if (TraceEnabled()) {
    std::fprintf(stderr,
                 "[%.3f][xam-trace] XamContentCreateEx(user=%u, root='%s', dev=%u, type=0x%X, "
                 "file='%s', flags=0x%X, ovl=0x%08X, lr=0x%08X) -> 0x%08X (disp=%u, lic=0x%X)\n",
                 ElapsedSeconds(), user, SafeCStr(base, root_ptr), dev_id, ctype, fname, flags,
                 ovl_ptr, lr, ctx.r3.u32, LoadBE32(base, disp_ptr), LoadBE32(base, lic_ptr));
  }
}
static rex::ppc::detail::PPCFuncRegistrar _tr_XamContentCreateEx(
    "__imp__XamContentCreateEx", &__imp__XamContentCreateEx);

extern "C" REX_FUNC(__imp__XamContentClose) {
  const uint32_t root_ptr = ctx.r3.u32, ovl_ptr = ctx.r4.u32, lr = static_cast<uint32_t>(ctx.lr);
  FORWARD_NEXT(__imp__XamContentClose);
  if (TraceEnabled()) {
    std::fprintf(stderr,
                 "[%.3f][xam-trace] XamContentClose(root='%s', ovl=0x%08X, lr=0x%08X) -> 0x%08X\n",
                 ElapsedSeconds(), SafeCStr(base, root_ptr), ovl_ptr, lr, ctx.r3.u32);
  }
}
static rex::ppc::detail::PPCFuncRegistrar _tr_XamContentClose(
    "__imp__XamContentClose", &__imp__XamContentClose);

extern "C" REX_FUNC(__imp__XamContentGetDeviceState) {
  const uint32_t dev = ctx.r3.u32, ovl = ctx.r4.u32, lr = static_cast<uint32_t>(ctx.lr);
  FORWARD_NEXT(__imp__XamContentGetDeviceState);
  if (TraceEnabled()) {
    std::fprintf(stderr,
                 "[%.3f][xam-trace] XamContentGetDeviceState(dev=%u, ovl=0x%08X, lr=0x%08X) -> "
                 "0x%08X\n",
                 ElapsedSeconds(), dev, ovl, lr, ctx.r3.u32);
  }
}
static rex::ppc::detail::PPCFuncRegistrar _tr_XamContentGetDeviceState(
    "__imp__XamContentGetDeviceState", &__imp__XamContentGetDeviceState);

extern "C" REX_FUNC(__imp__XamContentGetDeviceData) {
  const uint32_t dev = ctx.r3.u32, data_ptr = ctx.r4.u32, lr = static_cast<uint32_t>(ctx.lr);
  FORWARD_NEXT(__imp__XamContentGetDeviceData);
  if (TraceEnabled()) {
    std::fprintf(stderr,
                 "[%.3f][xam-trace] XamContentGetDeviceData(dev=%u, lr=0x%08X) -> 0x%08X "
                 "(out_dev=%u, type=%u)\n",
                 ElapsedSeconds(), dev, lr, ctx.r3.u32, LoadBE32(base, data_ptr),
                 data_ptr ? LoadBE32(base, data_ptr + 4) : 0);
  }
}
static rex::ppc::detail::PPCFuncRegistrar _tr_XamContentGetDeviceData(
    "__imp__XamContentGetDeviceData", &__imp__XamContentGetDeviceData);

extern "C" REX_FUNC(__imp__XamContentGetCreator) {
  const uint32_t user = ctx.r3.u32, data_ptr = ctx.r4.u32, is_cr_ptr = ctx.r5.u32,
                 xuid_ptr = ctx.r6.u32, ovl = ctx.r7.u32, lr = static_cast<uint32_t>(ctx.lr);
  FORWARD_NEXT(__imp__XamContentGetCreator);
  if (TraceEnabled()) {
    std::fprintf(stderr,
                 "[%.3f][xam-trace] XamContentGetCreator(user=%u, data=0x%08X, ovl=0x%08X, "
                 "lr=0x%08X) -> 0x%08X (is_creator=%u)\n",
                 ElapsedSeconds(), user, data_ptr, ovl, lr, ctx.r3.u32,
                 LoadBE32(base, is_cr_ptr));
  }
}
static rex::ppc::detail::PPCFuncRegistrar _tr_XamContentGetCreator(
    "__imp__XamContentGetCreator", &__imp__XamContentGetCreator);

// Note: __imp__XamEnumerate is implemented in stubs.cpp (with Xenia #1862 fix + MERCS2_XAM_TRACE).

extern "C" REX_FUNC(__imp__XamShowDeviceSelectorUI) {
  const uint32_t user = ctx.r3.u32, ctype = ctx.r4.u32, cflags = ctx.r5.u32,
                 dev_ptr = ctx.r7.u32, ovl = ctx.r8.u32, lr = static_cast<uint32_t>(ctx.lr);
  const uint64_t total_req = ctx.r6.u64;
  FORWARD_NEXT(__imp__XamShowDeviceSelectorUI);
  if (TraceEnabled()) {
    std::fprintf(stderr,
                 "[%.3f][xam-trace] XamShowDeviceSelectorUI(user=%u, type=0x%X, flags=0x%X, "
                 "req=%llu, dev_ptr=0x%08X, ovl=0x%08X, lr=0x%08X) -> 0x%08X (dev=%u)\n",
                 ElapsedSeconds(), user, ctype, cflags, (unsigned long long)total_req, dev_ptr,
                 ovl, lr, ctx.r3.u32, LoadBE32(base, dev_ptr));
  }
}
static rex::ppc::detail::PPCFuncRegistrar _tr_XamShowDeviceSelectorUI(
    "__imp__XamShowDeviceSelectorUI", &__imp__XamShowDeviceSelectorUI);

extern "C" REX_FUNC(__imp__XamNotifyCreateListener) {
  const uint64_t mask = ctx.r3.u64;
  const uint32_t is_sys = ctx.r4.u32, ver = ctx.r5.u32, lr = static_cast<uint32_t>(ctx.lr);
  FORWARD_NEXT(__imp__XamNotifyCreateListener);
  if (TraceEnabled()) {
    std::fprintf(stderr,
                 "[%.3f][xam-trace] XamNotifyCreateListener(mask=0x%llX, sys=%u, ver=%u, "
                 "lr=0x%08X) -> 0x%08X\n",
                 ElapsedSeconds(), (unsigned long long)mask, is_sys, ver, lr, ctx.r3.u32);
  }
}
static rex::ppc::detail::PPCFuncRegistrar _tr_XamNotifyCreateListener(
    "__imp__XamNotifyCreateListener", &__imp__XamNotifyCreateListener);

extern "C" REX_FUNC(__imp__XNotifyGetNext) {
  const uint32_t handle = ctx.r3.u32, match = ctx.r4.u32, id_ptr = ctx.r5.u32,
                 param_ptr = ctx.r6.u32, lr = static_cast<uint32_t>(ctx.lr);
  FORWARD_NEXT(__imp__XNotifyGetNext);
  if (TraceEnabled() && ctx.r3.u32 != 0) {
    std::fprintf(stderr,
                 "[%.3f][xam-trace] XNotifyGetNext(handle=0x%08X, match=0x%X, lr=0x%08X) -> %u "
                 "(id=0x%08X, param=0x%08X)\n",
                 ElapsedSeconds(), handle, match, lr, ctx.r3.u32, LoadBE32(base, id_ptr),
                 LoadBE32(base, param_ptr));
  }
}
static rex::ppc::detail::PPCFuncRegistrar _tr_XNotifyGetNext(
    "__imp__XNotifyGetNext", &__imp__XNotifyGetNext);

extern "C" REX_FUNC(__imp__XamUserGetSigninState) {
  const uint32_t user = ctx.r3.u32, lr = static_cast<uint32_t>(ctx.lr);
  FORWARD_NEXT(__imp__XamUserGetSigninState);
  if (TraceEnabled()) {
    static std::atomic<uint32_t> n{0};
    uint32_t c = n.fetch_add(1, std::memory_order_relaxed) + 1;
    if (c <= 8) {
      std::fprintf(stderr,
                   "[%.3f][xam-trace] XamUserGetSigninState(user=%u, lr=0x%08X) -> %u (#%u)\n",
                   ElapsedSeconds(), user, lr, ctx.r3.u32, c);
    }
  }
}
static rex::ppc::detail::PPCFuncRegistrar _tr_XamUserGetSigninState(
    "__imp__XamUserGetSigninState", &__imp__XamUserGetSigninState);

extern "C" REX_FUNC(__imp__XamUserGetXUID) {
  const uint32_t user = ctx.r3.u32, mask = ctx.r4.u32, xuid_ptr = ctx.r5.u32,
                 lr = static_cast<uint32_t>(ctx.lr);
  FORWARD_NEXT(__imp__XamUserGetXUID);
  if (TraceEnabled()) {
    static std::atomic<uint32_t> n{0};
    uint32_t c = n.fetch_add(1, std::memory_order_relaxed) + 1;
    if (c <= 10) {
      std::fprintf(stderr,
                   "[%.3f][xam-trace] XamUserGetXUID(user=%u, mask=0x%X, lr=0x%08X) -> 0x%08X "
                   "(#%u)\n",
                   ElapsedSeconds(), user, mask, lr, ctx.r3.u32, c);
    }
  }
}
static rex::ppc::detail::PPCFuncRegistrar _tr_XamUserGetXUID(
    "__imp__XamUserGetXUID", &__imp__XamUserGetXUID);

extern "C" REX_FUNC(__imp__XamUserReadProfileSettings) {
  const uint32_t title_id = ctx.r3.u32, user = ctx.r4.u32, num_xuids = ctx.r5.u32,
                 num_ids = ctx.r7.u32, ovl = LoadBE32(base, ctx.r1.u32 + 84),
                 lr = static_cast<uint32_t>(ctx.lr);
  FORWARD_NEXT(__imp__XamUserReadProfileSettings);
  if (TraceEnabled()) {
    std::fprintf(stderr,
                 "[%.3f][xam-trace] XamUserReadProfileSettings(title=0x%08X, user=%u, "
                 "nxuids=%u, nids=%u, ovl=0x%08X, lr=0x%08X) -> 0x%08X\n",
                 ElapsedSeconds(), title_id, user, num_xuids, num_ids, ovl, lr, ctx.r3.u32);
  }
}
static rex::ppc::detail::PPCFuncRegistrar _tr_XamUserReadProfileSettings(
    "__imp__XamUserReadProfileSettings", &__imp__XamUserReadProfileSettings);

extern "C" REX_FUNC(__imp__XamUserCheckPrivilege) {
  const uint32_t user = ctx.r3.u32, mask = ctx.r4.u32, out_ptr = ctx.r5.u32,
                 lr = static_cast<uint32_t>(ctx.lr);
  FORWARD_NEXT(__imp__XamUserCheckPrivilege);
  if (TraceEnabled()) {
    static std::atomic<uint32_t> n{0};
    uint32_t c = n.fetch_add(1, std::memory_order_relaxed) + 1;
    if (c <= 10) {
      std::fprintf(stderr,
                   "[%.3f][xam-trace] XamUserCheckPrivilege(user=%u, mask=0x%X, lr=0x%08X) -> "
                   "0x%08X (out=%u, #%u)\n",
                   ElapsedSeconds(), user, mask, lr, ctx.r3.u32, LoadBE32(base, out_ptr), c);
    }
  }
}
static rex::ppc::detail::PPCFuncRegistrar _tr_XamUserCheckPrivilege(
    "__imp__XamUserCheckPrivilege", &__imp__XamUserCheckPrivilege);

extern "C" REX_FUNC(__imp__XamInputGetState) {
  const uint32_t user = ctx.r3.u32, flags = ctx.r4.u32, state_ptr = ctx.r5.u32;
  FORWARD_NEXT(__imp__XamInputGetState);
  static std::atomic<uint32_t> total_calls{0};
  const uint32_t c = total_calls.fetch_add(1, std::memory_order_relaxed) + 1;
  if (TraceEnabled() && (c <= 8 || (c % 600) == 0)) {
    std::fprintf(stderr,
                 "[%.3f][xam-trace] XamInputGetState(user=0x%X, flags=0x%X, state=0x%08X) -> 0x%08X "
                 "(#%u)\n",
                 ElapsedSeconds(), user, flags, state_ptr, ctx.r3.u32, c);
  }
  const bool is_p0 = (user == 0 || (user & 0xFF) == 0xFF);
  if (is_p0 && state_ptr && ctx.r3.u32 == 0) {
    if (AutoStartEnabled()) {
      const double t = ElapsedSeconds();
      uint16_t inject = 0;
      if (t >= 16.0 && t <= 17.0) inject = 0x0010;        // START
      else if (t >= 21.0 && t <= 22.0) inject = 0x1000;  // A
      else if (t >= 25.0 && t <= 26.0) inject = 0x0010;  // START again
      if (inject) {
        uint16_t cur = LoadBE16(base, state_ptr + 4);
        StoreBE16(base, state_ptr + 4, static_cast<uint16_t>(cur | inject));
        static std::atomic<uint32_t> pkt{1000};
        StoreBE32(base, state_ptr + 0, pkt.fetch_add(1, std::memory_order_relaxed));
      }
    }
    if (TraceEnabled()) {
      static uint16_t last_buttons = 0xFFFF;
      uint16_t buttons = LoadBE16(base, state_ptr + 4);
      if (buttons != last_buttons) {
        last_buttons = buttons;
        std::fprintf(stderr, "[%.3f][xam-trace] XamInputGetState(user=0x%X) buttons=0x%04X\n",
                     ElapsedSeconds(), user, buttons);
      }
    }
  }
}
static rex::ppc::detail::PPCFuncRegistrar _tr_XamInputGetState(
    "__imp__XamInputGetState", &__imp__XamInputGetState);

extern "C" REX_FUNC(__imp__XamInputGetKeystroke) {
  const uint32_t user = ctx.r3.u32, ks_ptr = ctx.r5.u32;
  FORWARD_NEXT(__imp__XamInputGetKeystroke);
  if (TraceEnabled() && ctx.r3.u32 == 0 && ks_ptr) {
    std::fprintf(stderr,
                 "[%.3f][xam-trace] XamInputGetKeystroke(user=%u) -> 0 (vk=0x%04X, flags=0x%04X)\n",
                 ElapsedSeconds(), user, LoadBE16(base, ks_ptr), LoadBE16(base, ks_ptr + 4));
  }
}
static rex::ppc::detail::PPCFuncRegistrar _tr_XamInputGetKeystroke(
    "__imp__XamInputGetKeystroke", &__imp__XamInputGetKeystroke);
