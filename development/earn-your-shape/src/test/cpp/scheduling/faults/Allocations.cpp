#include "Allocations.hpp"
#include <cstdlib>
#include <new>
#ifdef _WIN32
#include <malloc.h>
#endif

// Fault injection belongs only to this standalone test executable. After setup,
// Deferred owns the only non-main thread. No production fault callback or STL
// allocation ordinal is needed: all of that thread's allocation attempts fail.
namespace worker_fault {
void allocation(std::size_t size) {
    const bool main = std::this_thread::get_id() == mainThread;
    if (!main && recordSizes.load(std::memory_order_acquire)) {
        const auto count = knownCount.load(std::memory_order_acquire);
        bool known{};
        for (std::size_t i = 0; i < count; ++i) if (knownSizes[i] == size) known = true;
        if (!known && count < knownSizes.size()) {
            knownSizes[count] = size;
            knownCount.store(count + 1, std::memory_order_release);
        }
    }
    if (!enabled.load(std::memory_order_acquire) || main != mainOnly.load(std::memory_order_acquire)) return;
    if (novelSizesOnly.load(std::memory_order_acquire)) {
        const auto count = knownCount.load(std::memory_order_acquire);
        for (std::size_t i = 0; i < count; ++i) if (knownSizes[i] == size) return;
    }
    if (const auto remaining = permitted.load(std::memory_order_acquire); remaining) {
        permitted.store(remaining - 1, std::memory_order_release);
        return;
    }
    const auto index = failures.fetch_add(1, std::memory_order_acq_rel);
    const auto now = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count();
    if (index == 0) firstFailure.store(now, std::memory_order_release);
    if (index == 1) secondFailure.store(now, std::memory_order_release);
    entered.store(true, std::memory_order_release);
    while (hold.load(std::memory_order_acquire) && enabled.load(std::memory_order_acquire))
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    throw std::bad_alloc{};
}
void* allocate(std::size_t size) {
    allocation(size);
    if (auto* result = std::malloc(size ? size : 1)) return result;
    throw std::bad_alloc{};
}
void* aligned(std::size_t size, std::size_t alignment) {
    allocation(size);
#ifdef _WIN32
    if (auto* result = _aligned_malloc(size ? size : 1, alignment)) return result;
#else
    void* result{};
    if (posix_memalign(&result, alignment, size ? size : 1) == 0) return result;
#endif
    throw std::bad_alloc{};
}
void freeAligned(void* pointer) noexcept {
#ifdef _WIN32
    _aligned_free(pointer);
#else
    std::free(pointer);
#endif
}
} // namespace worker_fault

void* operator new(std::size_t size) { return worker_fault::allocate(size); }
void* operator new[](std::size_t size) { return worker_fault::allocate(size); }
void operator delete(void* pointer) noexcept { std::free(pointer); }
void operator delete[](void* pointer) noexcept { std::free(pointer); }
void operator delete(void* pointer, std::size_t) noexcept { std::free(pointer); }
void operator delete[](void* pointer, std::size_t) noexcept { std::free(pointer); }
void* operator new(std::size_t size, std::align_val_t alignment) { return worker_fault::aligned(size, static_cast<std::size_t>(alignment)); }
void* operator new[](std::size_t size, std::align_val_t alignment) { return worker_fault::aligned(size, static_cast<std::size_t>(alignment)); }
void operator delete(void* pointer, std::align_val_t) noexcept { worker_fault::freeAligned(pointer); }
void operator delete[](void* pointer, std::align_val_t) noexcept { worker_fault::freeAligned(pointer); }
void operator delete(void* pointer, std::size_t, std::align_val_t) noexcept { worker_fault::freeAligned(pointer); }
void operator delete[](void* pointer, std::size_t, std::align_val_t) noexcept { worker_fault::freeAligned(pointer); }
void* operator new(std::size_t size, const std::nothrow_t&) noexcept { try { return ::operator new(size); } catch (...) { return nullptr; } }
void* operator new[](std::size_t size, const std::nothrow_t&) noexcept { try { return ::operator new[](size); } catch (...) { return nullptr; } }
void operator delete(void* pointer, const std::nothrow_t&) noexcept { std::free(pointer); }
void operator delete[](void* pointer, const std::nothrow_t&) noexcept { std::free(pointer); }
void* operator new(std::size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept { try { return ::operator new(size, alignment); } catch (...) { return nullptr; } }
void* operator new[](std::size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept { try { return ::operator new[](size, alignment); } catch (...) { return nullptr; } }
void operator delete(void* pointer, std::align_val_t, const std::nothrow_t&) noexcept { worker_fault::freeAligned(pointer); }
void operator delete[](void* pointer, std::align_val_t, const std::nothrow_t&) noexcept { worker_fault::freeAligned(pointer); }
