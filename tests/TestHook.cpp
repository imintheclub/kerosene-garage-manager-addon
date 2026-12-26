// Only for the standalone binary smoke test, in build\simulation.
// Optional part exports deliberately absent. No real game, no script execution.
#include <windows.h>
#include <cstdint>
#define STUB extern "C" __declspec(dllexport)
STUB void nativeInit(uint64_t) {}
STUB void nativePush64(uint64_t) {}
STUB uint64_t* nativeCall() { static uint64_t empty[8]{}; return empty; }
STUB BOOL nativeExists(uint64_t) { return FALSE; }
STUB int worldGetAll(int,void*,int) { return -1; }
STUB void* getGameBase() { return nullptr; }
