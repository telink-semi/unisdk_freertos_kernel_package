/*
 * C++ allocation on the kernel heap through malloc()/free() from tlk_freertos_heap.c (logs and
 * checks included). Replacing them also keeps the libstdc++ operators out of the image: they would
 * pull the exception support for std::bad_alloc, while the SDK builds with -fno-exceptions.
 *
 * Allocation failure doesn't return here: the kernel's malloc failed hook halts. The aligned
 * (std::align_val_t) variants aren't replaced: using them fails the link (see the C file).
 */

#include <cstdlib>
#include <new>

void* operator new(std::size_t count)
{
    return std::malloc(count);
}

void* operator new(std::size_t count, const std::nothrow_t&) noexcept
{
    return std::malloc(count);
}

void* operator new[](std::size_t count)
{
    return std::malloc(count);
}

void* operator new[](std::size_t count, const std::nothrow_t&) noexcept
{
    return std::malloc(count);
}

void operator delete(void* ptr) noexcept
{
    std::free(ptr);
}

void operator delete[](void* ptr) noexcept
{
    std::free(ptr);
}

void operator delete(void* ptr, const std::nothrow_t&) noexcept
{
    std::free(ptr);
}

void operator delete[](void* ptr, const std::nothrow_t&) noexcept
{
    std::free(ptr);
}

void operator delete(void* ptr, std::size_t) noexcept
{
    std::free(ptr);
}

void operator delete[](void* ptr, std::size_t) noexcept
{
    std::free(ptr);
}
