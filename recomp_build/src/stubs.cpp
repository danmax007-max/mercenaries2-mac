// stubs.cpp -- Mercenaries 2 unique network / XAM / kernel stub overrides.
//
// Overrides the 6 unique SDK_STUB imports identified in XEX_ANALYSIS.md so EA FESL,
// DirtySock, and Massive Inc. AdClient (CMassiveClientCore) fail fast offline with
// clean Xbox/Winsock error codes instead of hanging boot, and cache:\ dismount succeeds.
//
// Project object files link before librexruntime.dylib, so these extern "C" definitions
// cleanly override the dylib's default REX_EXPORT_STUB symbols without duplicate-symbol
// linker conflicts, and PPCFuncRegistrar updates the runtime's ordinal dispatch registry.

#include <dlfcn.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xenumerator.h>
#include <rex/system/xthread.h>
#include <rex/system/xtypes.h>

namespace {

// Standard Winsock / Xbox 360 error codes
constexpr uint32_t kSocketError = 0xFFFFFFFFu;
constexpr uint32_t kWsaENetDown = 10050u;   // WSAENETDOWN
constexpr uint32_t kWsaENotConn = 10057u;   // WSAENOTCONN
constexpr uint32_t kXStatusSuccess = 0x00000000u;
constexpr uint32_t kXErrorCancelled = 0x000004C7u;  // ERROR_CANCELLED
constexpr uint32_t kXErrorNotLoggedOn = 0x800704DDu;  // HRESULT_FROM_WIN32(ERROR_NOT_LOGGED_ON)

void LogStubCall(const char* name, std::atomic<uint32_t>& counter, uint32_t retval,
                 const char* detail, uint32_t lr) {
  uint32_t count = counter.fetch_add(1, std::memory_order_relaxed) + 1;
  if (count <= 5 || (count % 100) == 0) {
    REXKRNL_WARN("[mercs2-stub] {} (#{}, lr=0x{:08X}) -> {:#x} ({})", name, count, lr, retval,
                 detail);
    std::fprintf(stderr, "[mercs2-stub] %s (#%u, lr=0x%08X) -> 0x%08X (%s)\n", name, count, lr,
                 retval, detail);
  }
}

}  // namespace

// 1. NetDll_getpeername (xam ordinal 0x000A) -> SOCKET_ERROR + WSAENOTCONN
extern "C" REX_FUNC(__imp__NetDll_getpeername) {
  (void)base;
  static std::atomic<uint32_t> calls{0};
  rex::system::XThread::SetLastError(kWsaENotConn);
  LogStubCall("NetDll_getpeername", calls, kSocketError, "SOCKET_ERROR / WSAENOTCONN",
              static_cast<uint32_t>(ctx.lr));
  ctx.r3.u64 = kSocketError;
}
static rex::ppc::detail::PPCFuncRegistrar _mercs2_reg_NetDll_getpeername(
    "__imp__NetDll_getpeername", &__imp__NetDll_getpeername);

// 2. NetDll_WSARecv (xam ordinal 0x0013) -> SOCKET_ERROR + WSAENOTCONN
extern "C" REX_FUNC(__imp__NetDll_WSARecv) {
  (void)base;
  static std::atomic<uint32_t> calls{0};
  rex::system::XThread::SetLastError(kWsaENotConn);
  LogStubCall("NetDll_WSARecv", calls, kSocketError, "SOCKET_ERROR / WSAENOTCONN",
              static_cast<uint32_t>(ctx.lr));
  ctx.r3.u64 = kSocketError;
}
static rex::ppc::detail::PPCFuncRegistrar _mercs2_reg_NetDll_WSARecv(
    "__imp__NetDll_WSARecv", &__imp__NetDll_WSARecv);

// 3. NetDll_XNetServerToInAddr (xam ordinal 0x003A) -> WSAENETDOWN (fails EA FESL fast)
extern "C" REX_FUNC(__imp__NetDll_XNetServerToInAddr) {
  (void)base;
  static std::atomic<uint32_t> calls{0};
  rex::system::XThread::SetLastError(kWsaENetDown);
  LogStubCall("NetDll_XNetServerToInAddr", calls, kWsaENetDown, "WSAENETDOWN (offline)",
              static_cast<uint32_t>(ctx.lr));
  ctx.r3.u64 = kWsaENetDown;
}
static rex::ppc::detail::PPCFuncRegistrar _mercs2_reg_NetDll_XNetServerToInAddr(
    "__imp__NetDll_XNetServerToInAddr", &__imp__NetDll_XNetServerToInAddr);

// 4. XNetLogonGetMachineID (xam ordinal 0x0135) -> HRESULT ERROR_NOT_LOGGED_ON
extern "C" REX_FUNC(__imp__XNetLogonGetMachineID) {
  (void)base;
  static std::atomic<uint32_t> calls{0};
  LogStubCall("XNetLogonGetMachineID", calls, kXErrorNotLoggedOn,
              "ERROR_NOT_LOGGED_ON (offline)", static_cast<uint32_t>(ctx.lr));
  ctx.r3.u64 = kXErrorNotLoggedOn;
}
static rex::ppc::detail::PPCFuncRegistrar _mercs2_reg_XNetLogonGetMachineID(
    "__imp__XNetLogonGetMachineID", &__imp__XNetLogonGetMachineID);

// 5. XamShowMarketplaceDownloadItemsUI (xam ordinal 0x02E7) -> ERROR_CANCELLED
extern "C" REX_FUNC(__imp__XamShowMarketplaceDownloadItemsUI) {
  (void)base;
  static std::atomic<uint32_t> calls{0};
  LogStubCall("XamShowMarketplaceDownloadItemsUI", calls, kXErrorCancelled,
              "ERROR_CANCELLED (offline)", static_cast<uint32_t>(ctx.lr));
  ctx.r3.u64 = kXErrorCancelled;
}
static rex::ppc::detail::PPCFuncRegistrar _mercs2_reg_XamShowMarketplaceDownloadItemsUI(
    "__imp__XamShowMarketplaceDownloadItemsUI", &__imp__XamShowMarketplaceDownloadItemsUI);

// 6. IoDismountVolume (xboxkrnl ordinal 0x003B) -> STATUS_SUCCESS
extern "C" REX_FUNC(__imp__IoDismountVolume) {
  (void)base;
  static std::atomic<uint32_t> calls{0};
  LogStubCall("IoDismountVolume", calls, kXStatusSuccess, "STATUS_SUCCESS",
              static_cast<uint32_t>(ctx.lr));
  ctx.r3.u64 = kXStatusSuccess;
}
static rex::ppc::detail::PPCFuncRegistrar _mercs2_reg_IoDismountVolume(
    "__imp__IoDismountVolume", &__imp__IoDismountVolume);

// 7. XamEnumerate (xam ordinal 0x0250) -- Fix for 45410828 / Xenia #1862:
// On real Xbox 360 hardware, asynchronous XamEnumerate (overlapped != 0) completes with
// InternalLow = X_ERROR_FUNCTION_FAILED (1627 / 0x65B) and
// dwExtendedError = X_HRESULT_FROM_WIN32(result) when WriteItems fails (e.g. X_ERROR_NO_MORE_FILES
// = 18 on an empty save directory). ReXGlue SDK v0.10.1 writes InternalLow = 18 directly, which
// causes Mercenaries 2's sub_8227D458 (checking r3 == 1627 && (ext & 0xFFFF) == 18) to fail with
// "Notice: Load failed." on a fresh profile.
extern "C" REX_FUNC(__imp__XamEnumerate) {
  using rex::X_HRESULT;
  using rex::X_RESULT;
  const uint32_t handle = ctx.r3.u32;
  const uint32_t flags = ctx.r4.u32;
  const uint32_t buf_addr = ctx.r5.u32;
  const uint32_t buf_len = ctx.r6.u32;
  const uint32_t items_ptr = ctx.r7.u32;
  const uint32_t ovl_ptr = ctx.r8.u32;
  const uint32_t lr = static_cast<uint32_t>(ctx.lr);

  static const bool trace_env = [] {
    const char* v = std::getenv("MERCS2_XAM_TRACE");
    return v && v[0] == '1';
  }();
  const bool trace = trace_env;

  // Synchronous calls (e.g., achievement enumeration): forward untouched to SDK.
  if (!ovl_ptr) {
    using RexFn = void (*)(PPCContext&, uint8_t*);
    static RexFn next_fn = reinterpret_cast<RexFn>(dlsym(RTLD_NEXT, "__imp__XamEnumerate"));
    next_fn(ctx, base);
    if (trace) {
      std::fprintf(stderr,
                   "[xam-fix] XamEnumerate SYNC(handle=0x%08X, buf=0x%08X, len=%u, lr=0x%08X) -> "
                   "0x%08X\n",
                   handle, buf_addr, buf_len, lr, ctx.r3.u32);
    }
    return;
  }

  auto* ks = REX_KERNEL_STATE();
  auto e = ks->object_table()->LookupObject<rex::system::XEnumerator>(handle);
  if (!e) {
    ctx.r3.u64 = X_ERROR_INVALID_HANDLE;
    return;
  }

  uint8_t* host_buf = buf_addr ? (base + buf_addr) : nullptr;
  auto run = [e, buf_addr, host_buf, trace](uint32_t& extended_error,
                                            uint32_t& length) -> X_RESULT {
    X_RESULT result;
    uint32_t item_count = 0;
    if (!host_buf) {
      result = X_ERROR_INVALID_PARAMETER;
    } else {
      result = e->WriteItems(buf_addr, host_buf, &item_count);
    }
    extended_error = X_HRESULT_FROM_WIN32(result);
    length = item_count;
    const X_RESULT final_res = (result == X_ERROR_SUCCESS) ? X_ERROR_SUCCESS : X_ERROR_FUNCTION_FAILED;
    if (trace) {
      std::fprintf(stderr,
                   "[xam-fix] XamEnumerate ASYNC complete: write_res=0x%X -> result=0x%X (%u), "
                   "ext=0x%08X, items=%u\n",
                   static_cast<uint32_t>(result), static_cast<uint32_t>(final_res),
                   static_cast<uint32_t>(final_res), extended_error, item_count);
    }
    return final_res;
  };

  ks->CompleteOverlappedDeferredEx(run, ovl_ptr);
  if (trace) {
    std::fprintf(stderr,
                 "[xam-fix] XamEnumerate ASYNC(handle=0x%08X, flags=0x%X, buf=0x%08X, len=%u, "
                 "items_ptr=0x%08X, ovl=0x%08X, lr=0x%08X) -> 0x000003E5 (IO_PENDING)\n",
                 handle, flags, buf_addr, buf_len, items_ptr, ovl_ptr, lr);
  }
  ctx.r3.u64 = X_ERROR_IO_PENDING;
}
static rex::ppc::detail::PPCFuncRegistrar _mercs2_reg_XamEnumerate(
    "__imp__XamEnumerate", &__imp__XamEnumerate);
