cmake_minimum_required(VERSION 3.22)

option(BUILD_HOST_TESTS "Build platform-independent unit tests" OFF)
option(EPAPER_TRICOLOR "Build for the black/white/red panel" ON)

if(BUILD_HOST_TESTS)
  project(xiaotian_host_tests LANGUAGES C)
  enable_testing()
  add_subdirectory(Tests)
  return()
endif()

project(xiaotian_epaper_cn LANGUAGES C ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(MCU_FLAGS
  -mcpu=cortex-m3
  -mthumb
  -mfloat-abi=soft
)

file(GLOB_RECURSE HAL_SOURCES CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/Drivers/STM32F1xx_HAL_Driver/Src/*.c")
file(GLOB FREERTOS_CORE_SOURCES CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/Middlewares/Third_Party/FreeRTOS/Source/*.c")
file(GLOB FREERTOS_CMSIS_SOURCES CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/Middlewares/Third_Party/FreeRTOS/Source/CMSIS_RTOS_V2/*.c")
file(GLOB_RECURSE APP_SOURCES CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/Application/Src/*.c")
file(GLOB_RECURSE LIBRARY_SOURCES CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/Libraries/*.c")
list(FILTER LIBRARY_SOURCES EXCLUDE REGEX ".*/mytasks/task_(init|read|run)\\.c$")

set(FIRMWARE_SOURCES
  Core/Startup/startup_stm32f103cbtx.s
  Core/Src/main.c
  Core/Src/gpio.c
  Core/Src/usart.c
  Core/Src/spi.c
  Core/Src/iwdg.c
  Core/Src/freertos.c
  Core/Src/stm32f1xx_hal_msp.c
  Core/Src/stm32f1xx_hal_timebase_tim.c
  Core/Src/stm32f1xx_it.c
  Core/Src/system_stm32f1xx.c
  Core/Src/syscalls.c
  Core/Src/sysmem.c
  ${HAL_SOURCES}
  ${FREERTOS_CORE_SOURCES}
  ${FREERTOS_CMSIS_SOURCES}
  Middlewares/Third_Party/FreeRTOS/Source/portable/GCC/ARM_CM3/port.c
  Middlewares/Third_Party/FreeRTOS/Source/portable/MemMang/heap_4.c
  ${LIBRARY_SOURCES}
  ${APP_SOURCES}
)

add_executable(xiaotian_epaper_cn.elf ${FIRMWARE_SOURCES})

target_include_directories(xiaotian_epaper_cn.elf PRIVATE
  Core/Inc
  Application/Inc
  Libraries/include
  Drivers/STM32F1xx_HAL_Driver/Inc
  Drivers/STM32F1xx_HAL_Driver/Inc/Legacy
  Drivers/CMSIS/Device/ST/STM32F1xx/Include
  Drivers/CMSIS/Include
  Middlewares/Third_Party/FreeRTOS/Source/include
  Middlewares/Third_Party/FreeRTOS/Source/CMSIS_RTOS_V2
  Middlewares/Third_Party/FreeRTOS/Source/portable/GCC/ARM_CM3
)

target_compile_definitions(xiaotian_epaper_cn.elf PRIVATE
  USE_HAL_DRIVER
  STM32F103xB
  $<$<BOOL:${EPAPER_TRICOLOR}>:EPAPER_TRICOLOR=1>
  $<$<NOT:$<BOOL:${EPAPER_TRICOLOR}>>:EPAPER_MONO=1>
)

target_compile_options(xiaotian_epaper_cn.elf PRIVATE
  ${MCU_FLAGS}
  -ffunction-sections
  -fdata-sections
  -Wall
  -Wextra
  -Wshadow
  -Wundef
  $<$<CONFIG:Debug>:-Og;-g3>
  $<$<CONFIG:Release>:-Os>
  $<$<CONFIG:RelWithDebInfo>:-Os;-g3>
)

target_link_options(xiaotian_epaper_cn.elf PRIVATE
  ${MCU_FLAGS}
  -T${CMAKE_CURRENT_SOURCE_DIR}/STM32F103CBTX_FLASH.ld
  --specs=nano.specs
  --specs=nosys.specs
  -Wl,--gc-sections
  -Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/xiaotian_epaper_cn.map
  -Wl,--print-memory-usage
  -Wl,--start-group
  -lc
  -lm
  -Wl,--end-group
)

set_target_properties(xiaotian_epaper_cn.elf PROPERTIES
  OUTPUT_NAME xiaotian_epaper_cn
  SUFFIX ".elf")

add_custom_command(TARGET xiaotian_epaper_cn.elf POST_BUILD
  COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:xiaotian_epaper_cn.elf>
          ${CMAKE_CURRENT_BINARY_DIR}/xiaotian_epaper_cn.hex
  COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:xiaotian_epaper_cn.elf>
          ${CMAKE_CURRENT_BINARY_DIR}/xiaotian_epaper_cn.bin
  COMMAND ${CMAKE_COMMAND}
          -DOBJDUMP=${CMAKE_OBJDUMP}
          -DELF_FILE=$<TARGET_FILE:xiaotian_epaper_cn.elf>
          -DOUTPUT_FILE=${CMAKE_CURRENT_BINARY_DIR}/xiaotian_epaper_cn.list
          -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/objdump.cmake
  COMMAND ${CMAKE_SIZE} $<TARGET_FILE:xiaotian_epaper_cn.elf>
  COMMENT "Generating HEX, BIN, listing and size report")

add_custom_target(flash
  COMMAND ${CMAKE_COMMAND}
          -DELF_FILE=$<TARGET_FILE:xiaotian_epaper_cn.elf>
          -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/flash-stlink.cmake
  DEPENDS xiaotian_epaper_cn.elf
  USES_TERMINAL)
