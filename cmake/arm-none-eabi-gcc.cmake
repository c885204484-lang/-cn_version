set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(_tool_hints)
if(DEFINED ENV{LOCALAPPDATA})
  file(GLOB _cube_gcc_bins LIST_DIRECTORIES true
    "$ENV{LOCALAPPDATA}/stm32cube/bundles/gnu-tools-for-stm32/*/bin")
  list(APPEND _tool_hints ${_cube_gcc_bins})
endif()
foreach(_root "$ENV{STM32CubeCLT_PATH}" "$ENV{ARM_GCC_ROOT}")
  if(_root)
    list(APPEND _tool_hints
      "${_root}/bin"
      "${_root}/GNU-tools-for-STM32/bin"
      "${_root}/GNU-tools-for-STM32.12.3.rel1/bin")
  endif()
endforeach()

find_program(CMAKE_C_COMPILER arm-none-eabi-gcc HINTS ${_tool_hints} REQUIRED)
find_program(CMAKE_ASM_COMPILER arm-none-eabi-gcc HINTS ${_tool_hints} REQUIRED)
find_program(CMAKE_AR arm-none-eabi-ar HINTS ${_tool_hints} REQUIRED)
find_program(CMAKE_OBJCOPY arm-none-eabi-objcopy HINTS ${_tool_hints} REQUIRED)
find_program(CMAKE_OBJDUMP arm-none-eabi-objdump HINTS ${_tool_hints} REQUIRED)
find_program(CMAKE_SIZE arm-none-eabi-size HINTS ${_tool_hints} REQUIRED)

set(CMAKE_EXECUTABLE_SUFFIX ".elf")
