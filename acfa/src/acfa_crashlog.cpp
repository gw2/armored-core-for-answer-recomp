// When the game writes through a null guest pointer (every crash the menu tests have hit did), write the host call chain with symbol names to
// the log before the process goes. The recompiled functions are named after the guest addresses, so the chain is the guest call chain.
#include <rex/logging.h>

#include <windows.h>
#include <dbghelp.h>

#include <atomic>
#include <cstdint>

#pragma comment(lib, "dbghelp.lib")

namespace {

LONG CALLBACK LogNullWrite(EXCEPTION_POINTERS* info) {
  const EXCEPTION_RECORD& record = *info->ExceptionRecord;
  if (record.ExceptionCode != EXCEPTION_ACCESS_VIOLATION || record.NumberParameters < 2) return EXCEPTION_CONTINUE_SEARCH;
  // Guest memory starts at host 4 GB; its first page is never mapped. Other access violations are left alone (some are handled on purpose).
  const uint64_t address = record.ExceptionInformation[1];
  if (address < 0x100000000ull || address >= 0x100001000ull) return EXCEPTION_CONTINUE_SEARCH;
  static std::atomic<int> reports{0};
  if (reports.fetch_add(1) >= 3) return EXCEPTION_CONTINUE_SEARCH;

  const HANDLE process = GetCurrentProcess();
  SymSetOptions(SYMOPT_UNDNAME | SYMOPT_LOAD_LINES | SYMOPT_DEFERRED_LOADS);
  SymInitialize(process, nullptr, TRUE);
  REXLOG_ERROR("[acfa] crash: {} of guest {:08X} on thread {}", record.ExceptionInformation[0] ? "write" : "read",
               uint32_t(address - 0x100000000ull), GetCurrentThreadId());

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
  return EXCEPTION_CONTINUE_SEARCH;
}

}  // namespace

// Called from the game's input read, so after the SDK has put its own handlers in: this one goes in front of them (it only looks and passes on).
void AcfaCrashLogInstall() {
  static const bool installed = AddVectoredExceptionHandler(1, LogNullWrite) != nullptr;
  (void)installed;
}
