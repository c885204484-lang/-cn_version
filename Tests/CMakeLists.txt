add_executable(app_logic_tests
  test_app_logic.c
  ../Application/Src/app_time.c
  ../Application/Src/command_parser.c
  ../Application/Src/refresh_policy.c)
target_include_directories(app_logic_tests PRIVATE ../Application/Inc)
if(MSVC)
  target_compile_options(app_logic_tests PRIVATE /W4 /WX)
else()
  target_compile_options(app_logic_tests PRIVATE -Wall -Wextra -Werror)
endif()
add_test(NAME app_logic_tests COMMAND app_logic_tests)
