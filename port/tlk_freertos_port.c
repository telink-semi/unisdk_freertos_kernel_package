#include "common/include/tlk_init.h"
#include "include/tlk_core.h"
#include "include/tlk_sys.h"
#include "properties/tlk_trap.h"
#include "system/debug/log/tlk_log.h"

#include <FreeRTOS.h>
#include <task.h>

// The heap source file is built according to Kconfig, so a custom FreeRTOSConfig.h must agree
#if defined(CONFIG_TLK_FREERTOS_DYNAMIC_ALLOCATION) != (configSUPPORT_DYNAMIC_ALLOCATION == 1)
#error "configSUPPORT_DYNAMIC_ALLOCATION doesn't match the TLK_FREERTOS_ALLOCATION Kconfig choice"
#endif

TLK_LOG_CREATE(freertos_log, "FREERTOS");

extern void freertos_risc_v_trap_handler(void);
extern void tlk_plic_handle(void);
extern void tlk_swi_handle(void);
extern void tlk_exception_handle(void);

static void tlk_freertos_halt(void)
{
    taskDISABLE_INTERRUPTS();

    while (1)
    {
        _TLK_ASM_NOP_;
    }
}

// Called by configASSERT() of the common FreeRTOSConfig.h
void tlk_freertos_assert_failed(const char* file, int line)
{
    TLK_LOG_PANIC(freertos_log, "Assert failed: %s:%d\n", file, line);
    tlk_freertos_halt();
}

#if (configCHECK_FOR_STACK_OVERFLOW > 0)
void vApplicationStackOverflowHook(TaskHandle_t xTask, char* pcTaskName)
{
    (void) xTask;

    TLK_LOG_PANIC(freertos_log, "Stack overflow in task: %s\n", pcTaskName);
    tlk_freertos_halt();
}
#endif

#if (configSUPPORT_DYNAMIC_ALLOCATION == 1) && (configUSE_MALLOC_FAILED_HOOK == 1)
void vApplicationMallocFailedHook(void)
{
    TLK_LOG_PANIC(freertos_log, "Heap allocation failed, %zu bytes free\n", xPortGetFreeHeapSize());
    tlk_freertos_halt();
}
#endif

#ifdef CONFIG_TLK_FREERTOS_IDLE_WFI
void vApplicationIdleHook(void)
{
    tlk_core_enter_wfi();
}
#endif

#ifdef CONFIG_TLK_FREERTOS_TICKLESS_IDLE

#include "core/include/tlk_mtimer.h"
#include "core/include/tlk_pm.h"
#include "properties/tlk_mtimer.h"
#include "properties/tlk_pm.h"
#include "properties/tlk_stimer.h"

#if configUSE_TICKLESS_IDLE != 2
#error "TLK_FREERTOS_TICKLESS_IDLE needs configUSE_TICKLESS_IDLE 2 and portSUPPRESS_TICKS_AND_SLEEP"
#endif

_Static_assert(sizeof(TickType_t) == sizeof(uint32_t),
               "portSUPPRESS_TICKS_AND_SLEEP is declared with a 32-bit tick in FreeRTOSConfig.h");

/* The RISC-V port's tick state: ullNextTime is one period after the pending MTIMECMP value */
extern uint64_t     ullNextTime;
extern const size_t uxTimerIncrementsForOneTick;

/* The longest suspend the PM accepts, in the MTIMER ticks */
#define TLK_FREERTOS_MAX_SLEEP_MTIME                                                               \
    ((uint64_t) UNISDK_PM_MAX_SLEEP_DURATION_TIMER_TICKS * UNISDK_MTIMER_CYCLES_PER_SECOND /       \
     UNISDK_STIMER_CLOCK)

#ifdef CONFIG_TLK_FREERTOS_TICKLESS_DEEP_RETENTION
/* PM refuses a deep retention not longer than its minimal duration plus the wakeup cost */
#define TLK_FREERTOS_MIN_RETENTION_STIMER                                                          \
    ((uint64_t) (CONFIG_TLK_PM_DEEP_RETENTION_MIN_DURATION_MS +                                    \
                 CONFIG_TLK_PM_DEEP_RETENTION_WAKEUP_COST_MS) *                                    \
     UNISDK_STIMER_CLOCK / 1000)
#endif

/* Returns true if the chip slept, so the MTIMER PM hooks have run */
static bool tlk_freertos_pm_sleep(struct tlk_pm_sleep_tick sleep_tick)
{
    enum tlk_pm_sleep_status status;

#ifdef CONFIG_TLK_FREERTOS_TICKLESS_DEEP_RETENTION
    if (sleep_tick.ticks > TLK_FREERTOS_MIN_RETENTION_STIMER)
    {
        /* Execution continues here after the retention wakeup, the context is restored */
        status = tlk_pm_sleep(TLK_PM_SLEEP_MODE_DEEP_RETENTION, sleep_tick);

        /* The fallback (if enabled) is the suspend, chosen when a driver prevents the deep sleep */
        if ((status == TLK_PM_SLEEP_OK) || (status == TLK_PM_SLEEP_SUSPEND_FALLBACK))
        {
            return true;
        }

        /* Prevented without the fallback, the suspend may still be allowed. Other statuses
         * (e.g. a pending wakeup source) mean no sleep now. */
        if (status != TLK_PM_SLEEP_DENIED)
        {
            return false;
        }
    }
#endif

    status = tlk_pm_sleep(TLK_PM_SLEEP_MODE_SUSPEND, sleep_tick);

    return status == TLK_PM_SLEEP_OK;
}

/*
 * Called by the idle task with the scheduler suspended.
 *
 * The wakeup time is absolute (MTIMER), and the tick count is corrected from the time that really
 * elapsed, so a wakeup before the kernel timeout (an interrupt, later a sleep limit) is handled.
 */
void tlk_freertos_suppress_ticks_and_sleep(TickType_t expected_idle_ticks)
{
    const uint64_t tick_period = uxTimerIncrementsForOneTick;

    /*
     * Interrupts stay disabled from the sleep decision to the tick correction. A counted critical
     * section, not a plain interrupt disable: the PM hooks take and give the driver mutexes, and
     * their critical section exit would enable the interrupts at nesting 0.
     */
    taskENTER_CRITICAL();

    /* A task could become ready (e.g. from an ISR) after the kernel decided to sleep */
    if (eTaskConfirmSleepModeStatus() == eAbortSleep)
    {
        taskEXIT_CRITICAL();
        return;
    }

    /* The MTIMER time when the current tick (xTickCount) started */
    const uint64_t tick_start = ullNextTime - 2 * tick_period;
    /* portMAX_DELAY (no timeout) still fits, the duration is limited below */
    const uint64_t wakeup = tick_start + (uint64_t) expected_idle_ticks * tick_period;
    /* TODO: limit the wakeup by the registered sleep limits (e.g. the BLE stack) */

    const uint64_t now      = tlk_mtimer_get_mtime();
    uint64_t       duration = (wakeup > now) ? (wakeup - now) : 0;

    if (duration > TLK_FREERTOS_MAX_SLEEP_MTIME)
    {
        duration = TLK_FREERTOS_MAX_SLEEP_MTIME;
    }

    const struct tlk_pm_sleep_tick sleep_tick = {
        .ticks     = (uint32_t) (duration * UNISDK_STIMER_CLOCK / UNISDK_MTIMER_CYCLES_PER_SECOND),
        .tick_base = UNISDK_STIMER_CLOCK,
        .mode      = PM_TICK_STIMER,
    };

    if (!tlk_freertos_pm_sleep(sleep_tick))
    {
        /* Too short or prevented: the tick wasn't touched, wait for any interrupt instead */
        tlk_core_enter_wfi();
        taskEXIT_CRITICAL();
        return;
    }

    /*
     * The MTIMER PM hooks moved the time forward and restored the compare value, which is in the
     * past now. Step the tick count by the elapsed whole ticks, up to the kernel timeout.
     */
    const uint64_t   elapsed = (tlk_mtimer_get_mtime() - tick_start) / tick_period;
    const TickType_t jump =
        (elapsed < expected_idle_ticks) ? (TickType_t) elapsed : expected_idle_ticks;

    if (jump > 0)
    {
        vTaskStepTick(jump);
    }

    /*
     * Continue the tick grid from the stepped count. If the sleep overshot the timeout, this
     * compare value is already in the past, so the tick interrupt delivers the missing ticks.
     */
    const uint64_t next_tick = tick_start + ((uint64_t) jump + 1) * tick_period;
    tlk_mtimer_set_mtime_compare(next_tick);
    ullNextTime = next_tick + tick_period;

    taskEXIT_CRITICAL();
}

#endif

/*
 * Non-zero while SDK code runs in a trap (ISR or exception), read by tlk_osal_priv_is_in_isr().
 * The port handles the MTIMER tick and ecall itself, the SDK code runs only through the handlers
 * below. A counter, not a flag, in case nesting gets supported.
 */
volatile uint32_t tlk_freertos_trap_nesting;

// The port's trap handler calls this on the ISR stack with the task context already saved
// a0 still holds mcause
void freertos_risc_v_application_interrupt_handler(uint32_t mcause)
{
    /*
     * The ISR stack is the main stack: an interrupt before the scheduler start would overwrite
     * main()'s frames (the kernel keeps the interrupts disabled from its first API call on).
     */
    configASSERT(xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED);

    tlk_freertos_trap_nesting++;

    switch (mcause & UNISDK_TRAP_MCAUSE_EXCEPTION_CODE_MASK)
    {
    case UNISDK_TRAP_MCAUSE_EXCEPTION_CODE_MEI:
        tlk_plic_handle();
        break;
#if TLK_IS_ENABLED(CONFIG_TLK_SWI)
    case UNISDK_TRAP_MCAUSE_EXCEPTION_CODE_MSI:
        tlk_swi_handle();
        break;
#endif
    default:
        tlk_exception_handle();
        break;
    }

    tlk_freertos_trap_nesting--;
}

void freertos_risc_v_application_exception_handler(uint32_t mcause)
{
    (void) mcause;

    tlk_freertos_trap_nesting++;
    tlk_exception_handle();
    tlk_freertos_trap_nesting--;
}

// TODO: fix this workaround
void tlk_freertos_install_trap_handler(void)
{
    tlk_write_csr(NDS_MTVEC, (uint32_t) freertos_risc_v_trap_handler);
}

TLK_REGISTER_PRE_INIT(tlk_freertos_install_trap_handler, TLK_INIT_LEVEL_SYSTEM,
                      TLK_INIT_PRIORITY_HIGH)
