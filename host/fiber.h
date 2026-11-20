// Cooperative fibers for the game-thread scheduler (engine_sched.cpp): exactly one runs at a time and
// control moves only at switchTo. Windows uses its native fibers. Elsewhere (Android's libc has no
// makecontext/swapcontext) each fiber is a thread that waits for its turn, which keeps the same
// one-at-a-time hand-off; a fiber's entry never returns.
#pragma once
#include <cstddef>

namespace j2me::fiber {

using Entry = void (*)(void* arg);

void* convertThread();                                   // the calling thread becomes a fiber
void* create(std::size_t stackBytes, Entry entry, void* arg);
void* current();
void switchTo(void* fiber);

} // namespace j2me::fiber
