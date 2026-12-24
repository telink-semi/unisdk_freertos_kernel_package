# FreeRTOS Kernel

Telink port of the [FreeRTOS kernel](https://github.com/FreeRTOS/FreeRTOS-Kernel) (V11.3.2) for the
RISC-V chips: TL721X, TL321X and B92. The upstream kernel is fetched into `repo/` (see
`tlkpkg.yaml`) and built with the `GCC/RISC-V` port; this module adds the configuration and the
glue to the SDK (`port/`).

Samples: `samples/freertos_demo/` (`tasks`, `isr_semaphore`, `tickless_pm`).

## Features

- Kernel tick on the MTIMER, trap handling through the kernel port (the SDK PLIC and exception
  handlers are called from it).
- Interrupts reuse the main stack (`CONFIG_TLK_MEMORY_STACK_SIZE`) once the scheduler has started,
  so there is no separate ISR stack. An interrupt before the scheduler start asserts.
- One heap for the kernel and the C/C++ runtime: `malloc`/`free`/`realloc` and `new`/`delete` are
  routed to the kernel heap, so they are thread-safe.
- Idle WFI and tickless idle: when the tasks are blocked long enough, the idle task enters the PM
  suspend (or the deep retention) until the next kernel timeout. The tick count is corrected on
  wakeup, so an earlier wakeup (e.g. a GPIO) is handled.
- SDK drivers are thread-safe through the OSAL (driver mutexes, storage mutex, counted critical
  section). `tlk_api_sleep()` delays the calling task.
- tinyUSB runs in its own SDK task (`CONFIG_TLK_TINY_USB_TASK`).
- Debug checks: kernel asserts, stack overflow check, malloc failed hook, OSAL usage assert. All of
  them log and halt.

## Kconfig

Enable with `CONFIG_TLK_FREERTOS_KERNEL=y`. The options below exist with the common config
(`CONFIG_TLK_FREERTOS_USE_COMMON_CONFIG=y`, default).

| Option | Default | Description |
|---|---|---|
| `TLK_FREERTOS_ALLOCATION_DYNAMIC` / `_STATIC` / `_BOTH` | dynamic | Kernel object allocation |
| `TLK_FREERTOS_HEAP_1` / `_2` / `_4` / `_5` | heap_5 | Heap implementation. heap_5 takes the RAM up to its end, the others are fixed |
| `TLK_MEMORY_HEAP_SIZE` | 16 | Heap size in KB (the minimum with heap_5). Task stacks live there |
| `TLK_MEMORY_STACK_SIZE` | 4 | Main stack in KB: startup, `main()`, then the ISRs |
| `TLK_FREERTOS_TICK_RATE_HZ` | 1000 | Must divide the MTIMER frequency |
| `TLK_FREERTOS_MAX_PRIORITIES` | 5 | Number of task priorities |
| `TLK_FREERTOS_IDLE_STACK_SIZE` | 512 (1024 tickless) | Idle task stack in bytes. The PM hooks run on it |
| `TLK_FREERTOS_TIMERS` | y | Software timers and the timer task stack |
| `TLK_FREERTOS_IDLE_WFI` | y | WFI in the idle hook |
| `TLK_FREERTOS_TICKLESS_IDLE` | n | Tickless idle, needs `TLK_PM_SUSPEND` |
| `TLK_FREERTOS_TICKLESS_DEEP_RETENTION` | y | Deep retention for long idle periods, needs `TLK_PM_RAM_RETENTION_ENABLE` |
| `TLK_FREERTOS_ASSERT` | y | `configASSERT()` logs the file and line, then halts |
| `TLK_FREERTOS_STACK_OVERFLOW_CHECK_*` | none | Stack overflow check method 1 or 2 |
| `TLK_OSAL_USAGE_ASSERT` | y | Asserts on SDK OS calls from an ISR or a raw interrupt-disabled section |

With the deep retention, the heap (task stacks included) must be in the retention memory as well,
e.g. `CONFIG_TLK_PM_RETENTION_MEMORY_SIZE_64K=y`.

## Custom FreeRTOSConfig.h

Set `CONFIG_TLK_FREERTOS_USE_COMMON_CONFIG=n` and the CMake variable `TLK_FREERTOS_CONFIG` to the
directory with your `FreeRTOSConfig.h`. Start from `config/FreeRTOSConfig.h` and keep:

- `configCPU_CLOCK_HZ`, `configMTIME_BASE_ADDRESS`, `configMTIMECMP_BASE_ADDRESS` from the MTIMER
  properties/registers.
- `configSUPPORT_DYNAMIC_ALLOCATION` matching the `TLK_FREERTOS_ALLOCATION` choice (checked at
  build time). With heap_1/2/4, `configAPPLICATION_ALLOCATED_HEAP 1` (`ucHeap` is defined by the
  port) and `configTOTAL_HEAP_SIZE` equal to `CONFIG_TLK_MEMORY_HEAP_SIZE * 1024`.
- No `configISR_STACK_SIZE_WORDS`: the ISRs use the main stack.
- `INCLUDE_xTaskGetSchedulerState 1` (used by the trap glue in `port/`).
- `configASSERT()` calling `tlk_freertos_assert_failed()` if the asserts are wanted (the OSAL usage
  assert relies on it).
- For the tickless idle: `configUSE_TICKLESS_IDLE 2` and
  `portSUPPRESS_TICKS_AND_SLEEP(x)` → `tlk_freertos_suppress_ticks_and_sleep(x)`, 32-bit ticks.

The kernel options of the table are hidden then (the allocation, the heap, the memory sizes and the
OSAL usage assert stay): the idle hook, tickless and the checks are set in the custom file.

## Rules for the application

- Don't call public driver APIs or blocking OS services from an ISR or a driver callback (driver
  callbacks run in the interrupt context). Signal a task instead (`...FromISR` APIs).
- Don't block on the OS (delay, queue, semaphore) while holding a driver, e.g. inside a PM hook.
- Don't call OS services inside `tlk_core_interrupt_disable()`/`restore()`: the kernel would enable
  the interrupts. Use `taskENTER_CRITICAL()`/`taskEXIT_CRITICAL()` instead.
- Size the task stacks for the logger: the printf core alone takes about 1.5 KB.

## Not implemented yet

- mbedtls thread safety: mbedtls must be used from a single task.
- FlashDB lock: each `fdb_kvdb` (the BLE host one too) must be used from a single task.
- BLE controller with FreeRTOS (its OS hooks aren't wired), and no sleep-limit provider for the
  tickless idle, so a subsystem can't limit the sleep duration.
- Public OSAL API for applications: use the FreeRTOS API directly.
- Nested interrupts.
- Run-time stats and trace facility.
- heap_3, extra heap_5 regions.
- Trap path in RAM (interrupt latency during flash write/erase and PM).
- Multicore (SMP/AMP).
