if(NOT CONFIG_TLK_FREERTOS_KERNEL)
    return()
endif()

add_library(freertos_config INTERFACE)
if(CONFIG_TLK_FREERTOS_USE_COMMON_CONFIG)
    set(TLK_FREERTOS_CONFIG ${CMAKE_CURRENT_SOURCE_DIR}/config)
else()
    if(NOT TLK_FREERTOS_CONFIG)
        message(FATAL_ERROR
            "The CONFIG_TLK_FREERTOS_USE_COMMON_CONFIG is unset, but TLK_FREERTOS_CONFIG variable is not provided. "
            "Set the TLK_FREERTOS_CONFIG variable to the directory containing your FreeRTOSConfig.h or use the common one.")
    endif()
endif()
target_include_directories(freertos_config SYSTEM INTERFACE ${TLK_FREERTOS_CONFIG})

# portASM.S never sees FreeRTOSConfig.h, so FPU context saving must be set here
if(TLK_TOOLCHAIN_EXTRA_FLAGS MATCHES "ilp32f")
    target_compile_definitions(freertos_config INTERFACE configENABLE_FPU=1)
endif()

set(FREERTOS_PORT GCC_RISC_V_GENERIC CACHE STRING "" FORCE)
set(FREERTOS_RISCV_EXTENSION RISCV_MTIME_CLINT_no_extensions CACHE STRING "" FORCE)

if(CONFIG_TLK_FREERTOS_HEAP_1)
    set(FREERTOS_HEAP 1)
elseif(CONFIG_TLK_FREERTOS_HEAP_2)
    set(FREERTOS_HEAP 2)
elseif(CONFIG_TLK_FREERTOS_HEAP_4)
    set(FREERTOS_HEAP 4)
elseif(CONFIG_TLK_FREERTOS_HEAP_5)
    set(FREERTOS_HEAP 5)
endif()

add_subdirectory(repo)

# Kernel headers trigger SDK warnings (e.g. -Wredundant-decls) in every file including them,
# so mark them as system headers for consumers (add_subdirectory SYSTEM needs CMake 3.25)
foreach(target freertos_kernel_include freertos_kernel_port_headers)
    get_target_property(dirs ${target} INTERFACE_INCLUDE_DIRECTORIES)
    set_property(TARGET ${target} APPEND PROPERTY INTERFACE_SYSTEM_INCLUDE_DIRECTORIES ${dirs})
endforeach()

# Upstream targets don't inherit the SDK's per-target flags (arch/ABI, autoconf.h)
foreach(target freertos_kernel freertos_kernel_port)
    telink_apply_compiler_options(${target})
    target_compile_options(${target} PRIVATE -Wno-redundant-decls)

    add_dependencies(${target} generate_autoconf check_pinmux generate_git_version)

    # FreeRTOSConfig.h includes SDK headers (e.g. generated properties/registers) - use the
    # same include directories as the SDK target, they differ between dev and exported SDK
    target_include_directories(${target} PRIVATE $<TARGET_PROPERTY:${TARGET_NAME},INCLUDE_DIRECTORIES>)
    if(TARGET generate_headers)
        add_dependencies(${target} generate_headers)
    endif()
endforeach()

target_link_libraries(${TARGET_NAME} PRIVATE freertos_kernel)

target_sources(${TARGET_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/port/tlk_freertos_port.c)

# The ISRs reuse the main stack (TLK_MEMORY_STACK_SIZE), idle once the scheduler has started
target_link_options(${TARGET_NAME} PRIVATE -Wl,--defsym=__freertos_irq_stack_top=_STACK_TOP)

if(CONFIG_TLK_FREERTOS_DYNAMIC_ALLOCATION)
    target_sources(${TARGET_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/port/tlk_freertos_heap.c)

    get_property(TLK_FREERTOS_LANGUAGES GLOBAL PROPERTY ENABLED_LANGUAGES)
    if("CXX" IN_LIST TLK_FREERTOS_LANGUAGES)
        target_sources(${TARGET_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/port/tlk_freertos_heap.cpp)
    endif()
endif()
