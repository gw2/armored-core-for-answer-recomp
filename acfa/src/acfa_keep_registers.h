#pragma once
// Our code inside a hook calls game functions with the hooked function's own registers. Whoever runs afterwards (the original function, or the
// game after a return) must see what it would have seen without us: arguments left over from our calls are used as they are. The command
// handler's fifth argument (r7) is an address it writes a record to when it is not zero; a leftover there wrote over a free block of the
// sound heap and the game crashed later, in the allocator (found with the menu test suite and a write watch).
// Needs rex/ppc.h (PPCContext) before it.
struct AcfaKeepRegisters {
  PPCContext& ctx;
  const PPCContext saved;
  explicit AcfaKeepRegisters(PPCContext& c) : ctx(c), saved(c) {}
  ~AcfaKeepRegisters() { ctx = saved; }
};
