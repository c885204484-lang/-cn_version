if(NOT DEFINED ELF_FILE OR NOT EXISTS "${ELF_FILE}")
  message(FATAL_ERROR "ELF_FILE does not exist: ${ELF_FILE}")
endif()

set(_programmer_hints)
if(DEFINED ENV{LOCALAPPDATA})
  file(GLOB _cube_programmer_bins LIST_DIRECTORIES true
    "$ENV{LOCALAPPDATA}/stm32cube/bundles/programmer/*/bin")
  list(APPEND _programmer_hints ${_cube_programmer_bins})
endif()
if(DEFINED ENV{STM32CubeCLT_PATH})
  list(APPEND _programmer_hints
    "$ENV{STM32CubeCLT_PATH}/STM32CubeProgrammer/bin"
    "$ENV{STM32CubeCLT_PATH}/bin")
endif()

find_program(STM32_PROGRAMMER_CLI
  NAMES STM32_Programmer_CLI STM32_Programmer_CLI.exe
  HINTS ${_programmer_hints})

if(NOT STM32_PROGRAMMER_CLI)
  message(FATAL_ERROR
    "STM32_Programmer_CLI was not found. Configure STM32CubeCLT_PATH or add it to PATH.")
endif()

execute_process(
  COMMAND "${STM32_PROGRAMMER_CLI}" -c port=SWD -w "${ELF_FILE}" -v -rst
  COMMAND_ERROR_IS_FATAL ANY)
