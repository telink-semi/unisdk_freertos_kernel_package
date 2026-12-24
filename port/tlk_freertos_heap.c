/*
 * The C library allocator on top of the kernel heap, so the SDK has a single, thread-safe heap in
 * the ._user_heap section (sized by the common heap configuration). The picolibc malloc isn't
 * locked and takes the same RAM through _sbrk.
 *
 * Only these functions are replaced. memalign(), aligned_alloc(), posix_memalign() and
 * malloc_usable_size() stay in picolibc on top of its own allocator: using them pulls the picolibc
 * malloc as well and the link fails with a duplicate definition, instead of two heaps silently.
 *
 * Task-only, like the kernel heap (it suspends the scheduler).
 */

#include "common/include/tlk_init.h"
#include "system/debug/log/tlk_log.h"
#include "system/osal/tlk_osal_priv.h"

#include <FreeRTOS.h>
#include <stdlib.h>
#include <string.h>

TLK_LOG_CREATE(freertos_heap_log, "HEAP");

extern uint8_t __tlk_heap_start[];
extern uint8_t __tlk_heap_end[];

#if defined(CONFIG_TLK_FREERTOS_HEAP_1) || defined(CONFIG_TLK_FREERTOS_HEAP_2) ||                  \
    defined(CONFIG_TLK_FREERTOS_HEAP_4)

#if configAPPLICATION_ALLOCATED_HEAP != 1
#error "The heap must be in the ._user_heap section: set configAPPLICATION_ALLOCATED_HEAP to 1"
#endif

uint8_t ucHeap[configTOTAL_HEAP_SIZE] __attribute__((section(".user_heap")));

#elif defined(CONFIG_TLK_FREERTOS_HEAP_5)

/* Before main(), so before the first allocation (the SDK runs no C++ static constructors) */
static void tlk_freertos_heap_init(void)
{
    const HeapRegion_t regions[] = {
        {__tlk_heap_start, (size_t) (__tlk_heap_end - __tlk_heap_start)},
        {NULL, 0},
    };

    vPortDefineHeapRegions(regions);
}
TLK_REGISTER_PRE_INIT(tlk_freertos_heap_init, TLK_INIT_LEVEL_SYSTEM, TLK_INIT_PRIORITY_NORMAL)

#endif

void* malloc(size_t size)
{
    TLK_OSAL_PRIV_ASSERT_TASK_USAGE();

    void* ptr = pvPortMalloc(size);

    TLK_LOG_DEBUG(freertos_heap_log, "Allocate %zu bytes at %p\n", size, ptr);
    return ptr;
}

void* calloc(size_t num, size_t size)
{
    size_t total;

    /* A wrapped size would allocate less than the caller writes */
    if (__builtin_mul_overflow(num, size, &total))
    {
        return NULL;
    }

    TLK_OSAL_PRIV_ASSERT_TASK_USAGE();

    /* Not malloc(): GCC merges malloc() + memset(0) into calloc(), an endless recursion here */
    void* ptr = pvPortMalloc(total);

    TLK_LOG_DEBUG(freertos_heap_log, "Allocate %zu zeroed bytes at %p\n", total, ptr);

    if (ptr != NULL)
    {
        memset(ptr, 0, total);
    }

    return ptr;
}

void* realloc(void* ptr, size_t size)
{
    if (ptr == NULL)
    {
        return malloc(size);
    }

    if (size == 0)
    {
        free(ptr);
        return NULL;
    }

    TLK_OSAL_PRIV_ASSERT_TASK_USAGE();

    void* ptr_new = pvPortMalloc(size);

    if (ptr_new != NULL)
    {
        /*
         * The kernel heap doesn't expose the old block size: copy the new size, but never past the
         * heap end. The bytes beyond the old block are garbage, which realloc() allows.
         */
        const size_t to_heap_end = (size_t) (__tlk_heap_end - (uint8_t*) ptr);

        memcpy(ptr_new, ptr, (size < to_heap_end) ? size : to_heap_end);
        vPortFree(ptr);
    }

    TLK_LOG_DEBUG(freertos_heap_log, "Reallocate %p to %zu bytes at %p\n", ptr, size, ptr_new);
    return ptr_new;
}

void free(void* ptr)
{
    TLK_OSAL_PRIV_ASSERT_TASK_USAGE();

    TLK_LOG_DEBUG(freertos_heap_log, "Free memory at %p\n", ptr);
    vPortFree(ptr);
}
