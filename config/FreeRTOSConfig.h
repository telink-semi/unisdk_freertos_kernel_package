/*
 * FreeRTOS Kernel V11.3.2
 * Copyright (C) 2021 Amazon.com, Inc. or its affiliates. All Rights Reserved.
 * Modified by Telink for UniSDK
 *
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of
 * this software and associated documentation files (the "Software"), to deal in
 * the Software without restriction, including without limitation the rights to
 * use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
 * the Software, and to permit persons to whom the Software is furnished to do so,
 * subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
 * FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
 * COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
 * IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
 * CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 * https://www.FreeRTOS.org
 * https://github.com/FreeRTOS
 *
 */

#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#include "properties/tlk_mtimer.h"
#include "registers/tlk_mtimer.h"

/******************************************************************************/
/* Hardware description related definitions. **********************************/
/******************************************************************************/

#define configCPU_CLOCK_HZ          (UNISDK_MTIMER_CYCLES_PER_SECOND)
#define configMTIME_BASE_ADDRESS    (TLK_MTIMER_BASE_ADDR + 0x00)
#define configMTIMECMP_BASE_ADDRESS (TLK_MTIMER_BASE_ADDR + 0x08)

/******************************************************************************/
/* Scheduling behaviour related definitions. **********************************/
/******************************************************************************/

#define configTICK_RATE_HZ   (CONFIG_TLK_FREERTOS_TICK_RATE_HZ)
#define configUSE_PREEMPTION 1
// #define configUSE_TIME_SLICING 1
// #define configUSE_PORT_OPTIMISED_TASK_SELECTION    0
#ifdef CONFIG_TLK_FREERTOS_TICKLESS_IDLE
#define configUSE_TICKLESS_IDLE 2
/* Implemented in port/tlk_freertos_port.c, TickType_t is 32-bit and isn't defined here yet */
void tlk_freertos_suppress_ticks_and_sleep(uint32_t expected_idle_ticks);
#define portSUPPRESS_TICKS_AND_SLEEP(x) tlk_freertos_suppress_ticks_and_sleep(x)
/*
 * PM refuses a suspend not longer than its minimal duration plus the wakeup cost, and the sleep
 * may start up to a tick after the current one began, so don't try shorter idle periods.
 */
#define configEXPECTED_IDLE_TIME_BEFORE_SLEEP                                                      \
    (((CONFIG_TLK_PM_SUSPEND_MIN_DURATION_MS + CONFIG_TLK_PM_SUSPEND_WAKEUP_COST_MS) *             \
      CONFIG_TLK_FREERTOS_TICK_RATE_HZ / 1000) +                                                   \
     2)
#else
#define configUSE_TICKLESS_IDLE 0
#endif
#define configMAX_PRIORITIES     (CONFIG_TLK_FREERTOS_MAX_PRIORITIES)
#define configMINIMAL_STACK_SIZE (CONFIG_TLK_FREERTOS_IDLE_STACK_SIZE / sizeof(StackType_t))
// #define configMAX_TASK_NAME_LEN                    4U
#define configTICK_TYPE_WIDTH_IN_BITS TICK_TYPE_WIDTH_32_BITS
// #define configIDLE_SHOULD_YIELD                    1
// #define configTASK_NOTIFICATION_ARRAY_ENTRIES      1U
// #define configQUEUE_REGISTRY_SIZE                  0U
// #define configENABLE_BACKWARD_COMPATIBILITY        1
// #define configNUM_THREAD_LOCAL_STORAGE_POINTERS    0
// #define configSTACK_DEPTH_TYPE                     size_t
// #define configMESSAGE_BUFFER_LENGTH_TYPE           size_t
// #define configUSE_NEWLIB_REENTRANT                 0
/* No configISR_STACK_SIZE_WORDS: the ISRs reuse the main stack (__freertos_irq_stack_top, CMake) */

/* The tick is derived from mtime, so a rate that doesn't divide its frequency would drift */
#if (UNISDK_MTIMER_CYCLES_PER_SECOND % CONFIG_TLK_FREERTOS_TICK_RATE_HZ) != 0
#error "TLK_FREERTOS_TICK_RATE_HZ must divide the mtime frequency evenly"
#endif

/******************************************************************************/
/* Software timer related definitions. ****************************************/
/******************************************************************************/

#ifdef CONFIG_TLK_FREERTOS_TIMERS
#define configUSE_TIMERS          1
#define configTIMER_TASK_PRIORITY (configMAX_PRIORITIES - 1U)
#define configTIMER_TASK_STACK_DEPTH                                                               \
    (CONFIG_TLK_FREERTOS_TIMER_TASK_STACK_SIZE / sizeof(StackType_t))
#define configTIMER_QUEUE_LENGTH 8U
#else
#define configUSE_TIMERS 0
#endif

/******************************************************************************/
/* Memory allocation related definitions. *************************************/
/******************************************************************************/

#ifdef CONFIG_TLK_FREERTOS_STATIC_ALLOCATION
#define configSUPPORT_STATIC_ALLOCATION     1
#define configKERNEL_PROVIDED_STATIC_MEMORY 1
#else
#define configSUPPORT_STATIC_ALLOCATION 0
#endif

#ifdef CONFIG_TLK_FREERTOS_DYNAMIC_ALLOCATION
#define configSUPPORT_DYNAMIC_ALLOCATION 1
/* The common heap configuration, heap_5 takes the region from the linker script instead */
#define configTOTAL_HEAP_SIZE (CONFIG_TLK_MEMORY_HEAP_SIZE * 1024)
#else
#define configSUPPORT_DYNAMIC_ALLOCATION 0
#endif
#if defined(CONFIG_TLK_FREERTOS_HEAP_1) || defined(CONFIG_TLK_FREERTOS_HEAP_2) ||                  \
    defined(CONFIG_TLK_FREERTOS_HEAP_4)
/* ucHeap is defined in port/tlk_freertos_heap.c, placed in the ._user_heap section */
#define configAPPLICATION_ALLOCATED_HEAP 1
#endif
// #define configSTACK_ALLOCATION_FROM_SEPARATE_HEAP    0
// #define configUSE_MINI_LIST_ITEM                     0

/******************************************************************************/
/* Interrupt nesting behaviour configuration. *********************************/
/******************************************************************************/

// #define configKERNEL_INTERRUPT_PRIORITY          0U
// #define configMAX_SYSCALL_INTERRUPT_PRIORITY     0U
// #define configMAX_API_CALL_INTERRUPT_PRIORITY    0U

/******************************************************************************/
/* Hook and callback function related definitions. ****************************/
/******************************************************************************/

#ifdef CONFIG_TLK_FREERTOS_IDLE_WFI
#define configUSE_IDLE_HOOK 1
#else
#define configUSE_IDLE_HOOK 0
#endif
#define configUSE_TICK_HOOK          0
#define configUSE_MALLOC_FAILED_HOOK configSUPPORT_DYNAMIC_ALLOCATION
// #define configUSE_DAEMON_TASK_STARTUP_HOOK    0
#define configCHECK_FOR_STACK_OVERFLOW (CONFIG_TLK_FREERTOS_STACK_OVERFLOW_CHECK_METHOD)

/******************************************************************************/
/* Run time and task stats gathering related definitions. *********************/
/******************************************************************************/

// #define configGENERATE_RUN_TIME_STATS           0
// #define configUSE_TRACE_FACILITY                0
// #define configUSE_STATS_FORMATTING_FUNCTIONS    0

/******************************************************************************/
/* Definitions that include or exclude functionality. *************************/
/******************************************************************************/

#define configUSE_TASK_NOTIFICATIONS        1
#define configUSE_MUTEXES                   1
#define configUSE_RECURSIVE_MUTEXES         1
#define configUSE_COUNTING_SEMAPHORES       1
#define configUSE_QUEUE_SETS                0
#define configUSE_APPLICATION_TASK_TAG      0
#define INCLUDE_vTaskPrioritySet            1
#define INCLUDE_uxTaskPriorityGet           1
#define INCLUDE_vTaskDelete                 1
#define INCLUDE_vTaskSuspend                1
#define INCLUDE_vTaskDelayUntil             1
#define INCLUDE_vTaskDelay                  1
#define INCLUDE_xTaskGetSchedulerState      1
#define INCLUDE_xTaskGetCurrentTaskHandle   1
#define INCLUDE_uxTaskGetStackHighWaterMark 1
#define INCLUDE_xTaskGetIdleTaskHandle      1
#define INCLUDE_eTaskGetState               1
#define INCLUDE_xTimerPendFunctionCall      configUSE_TIMERS
#define INCLUDE_xTaskAbortDelay             1
#define INCLUDE_xTaskGetHandle              1
#define INCLUDE_xTaskResumeFromISR          1
/******************************************************************************/
/* Debugging assistance. ******************************************************/
/******************************************************************************/

#ifdef CONFIG_TLK_FREERTOS_ASSERT
/* Logs the location and halts, implemented in port/tlk_freertos_port.c */
void tlk_freertos_assert_failed(const char* file, int line);

#define configASSERT(x)                                                                            \
    do                                                                                             \
    {                                                                                              \
        if ((x) == 0)                                                                              \
        {                                                                                          \
            tlk_freertos_assert_failed(__FILE__, __LINE__);                                        \
        }                                                                                          \
    } while (0)
#endif

#endif /* FREERTOS_CONFIG_H */
