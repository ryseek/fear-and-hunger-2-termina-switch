// switch-v8 15.0.243-9 uses separate writable and executable views of its
// JIT arena. MemoryAllocator::AllocatePage translates the MemoryChunk header
// address before construction. AllocateLargePage misses that translation.
#include <cstdint>
#include <v8-version.h>

static_assert(sizeof(uintptr_t) == 8 && V8_MAJOR_VERSION == 15 && V8_MINOR_VERSION == 0 &&
              V8_BUILD_NUMBER == 243 && V8_PATCH_LEVEL == 0,
              "Recheck the Horizon MemoryChunk constructor ABI for this V8 build");

// The Horizon helper returns zero for ordinary data and for code addresses
// that already point at the writable view. No mapping permissions change.
extern "C" uintptr_t horizon_jit_rw_delta(uintptr_t address);
extern "C" void real_chunk_ctor(uintptr_t address, uintptr_t flags, void* page)
    asm("__real_" V8_CHUNK_CTOR);
extern "C" void horizon_chunk_ctor(uintptr_t address, uintptr_t flags, void* page)
    asm("__wrap_" V8_CHUNK_CTOR);

extern "C" void horizon_chunk_ctor(uintptr_t address, uintptr_t flags, void* page) {
  real_chunk_ctor(address + horizon_jit_rw_delta(address), flags, page);
}
