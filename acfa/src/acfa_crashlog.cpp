// When the game crashes, write the host call chain with symbol names to the log before the process goes. The recompiled functions are named
// after the guest addresses, so the chain is the guest call chain. A write through a null guest pointer (the game's own fatal assert does one)
// is reported at once; anything else once nobody has handled it, as some access violations are handled on purpose.
#include <rex/logging.h>

#include <windows.h>
#include <dbghelp.h>

#include <atomic>
#include <csignal>
#include <cstdint>

#pragma comment(lib, "dbghelp.lib")

namespace {

constexpr uint64_t kGuest = 0x100000000ull;  // where guest memory starts in this process
std::atomic<int> g_reports{0};

void LogStack(EXCEPTION_POINTERS* info) {
  if (g_reports.fetch_add(1) >= 3) return;
  const EXCEPTION_RECORD& record = *info->ExceptionRecord;
  const HANDLE process = GetCurrentProcess();
  SymSetOptions(SYMOPT_UNDNAME | SYMOPT_LOAD_LINES | SYMOPT_DEFERRED_LOADS);
  SymInitialize(process, nullptr, TRUE);
  if (record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record.NumberParameters >= 2) {
    const uint64_t address = record.ExceptionInformation[1];
    const bool guest = address >= kGuest && address < kGuest + 0x100000000ull;
    REXLOG_ERROR("[acfa] crash: {} of {} {:08X} on thread {}", record.ExceptionInformation[0] ? "write" : "read", guest ? "guest" : "host",
                 guest ? address - kGuest : address, GetCurrentThreadId());
  } else {
    REXLOG_ERROR("[acfa] crash: exception {:08X} on thread {}", uint32_t(record.ExceptionCode), GetCurrentThreadId());
  }

  CONTEXT context = *info->ContextRecord;
  STACKFRAME64 frame{};
  frame.AddrPC.Offset = context.Rip;
  frame.AddrFrame.Offset = context.Rbp;
  frame.AddrStack.Offset = context.Rsp;
  frame.AddrPC.Mode = frame.AddrFrame.Mode = frame.AddrStack.Mode = AddrModeFlat;
  for (int depth = 0; depth < 48; ++depth) {
    if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, GetCurrentThread(), &frame, &context, nullptr, SymFunctionTableAccess64,
                     SymGetModuleBase64, nullptr) ||
        !frame.AddrPC.Offset)
      break;
    alignas(SYMBOL_INFO) char buffer[sizeof(SYMBOL_INFO) + 512];
    SYMBOL_INFO* symbol = reinterpret_cast<SYMBOL_INFO*>(buffer);
    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol->MaxNameLen = 511;
    DWORD64 displacement = 0;
    const bool named = SymFromAddr(process, frame.AddrPC.Offset, &displacement, symbol);
    REXLOG_ERROR("[acfa] crash:   #{} {} +0x{:X} ({:X})", depth, named ? symbol->Name : "?", uint64_t(displacement), uint64_t(frame.AddrPC.Offset));
  }
  if (auto logger = rex::GetLogger()) logger->flush();
}

// Guest memory's first page is never mapped.
LONG CALLBACK LogNullAccess(EXCEPTION_POINTERS* info) {
  const EXCEPTION_RECORD& record = *info->ExceptionRecord;
  if (record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record.NumberParameters >= 2 && record.ExceptionInformation[1] >= kGuest &&
      record.ExceptionInformation[1] < kGuest + 0x1000)
    LogStack(info);
  return EXCEPTION_CONTINUE_SEARCH;
}

LPTOP_LEVEL_EXCEPTION_FILTER g_next = nullptr;
LONG WINAPI LogUnhandled(EXCEPTION_POINTERS* info) {
  if (g_reports.load() == 0) LogStack(info);
  return g_next ? g_next(info) : EXCEPTION_CONTINUE_SEARCH;
}

// The SDK ends the program itself when the game calls a function that is not there (a damaged pointer, say).
void LogAbort(int) {
  CONTEXT context{};
  RtlCaptureContext(&context);
  EXCEPTION_RECORD record{};
  record.ExceptionCode = DWORD(0xE0000000);  // (not one of Windows')
  EXCEPTION_POINTERS info{&record, &context};
  LogStack(&info);
}

}  // namespace

// Called from the game's input read, so after the SDK has put its own handlers in: this one goes in front of them (it only looks and passes on).
void AcfaCrashLogInstall() {
  static const bool installed = [] {
    g_next = SetUnhandledExceptionFilter(LogUnhandled);
    std::signal(SIGABRT, LogAbort);
    return AddVectoredExceptionHandler(1, LogNullAccess) != nullptr;
  }();
  (void)installed;
}
