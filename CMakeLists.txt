cmake_minimum_required(VERSION 3.21)
project(SecureVault LANGUAGES CXX)
option(SV_CONTRACT_ONLY "Compile only layout and API checks" OFF)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
  add_compile_options(/utf-8 /W4 /permissive- /EHsc)
  add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
endif()
option(BUILD_TESTING "Build tests" ON)
if(BUILD_TESTING)
  enable_testing()
endif()

add_library(sv_contract INTERFACE)
target_include_directories(sv_contract INTERFACE include)
if(BUILD_TESTING)
  add_executable(sv_format_checks tests/format_checks.cpp)
  target_link_libraries(sv_format_checks PRIVATE sv_contract)
  add_test(NAME v1_format COMMAND sv_format_checks)
  add_library(sv_scenario_objects OBJECT tests/scenarios.cpp)
  target_link_libraries(sv_scenario_objects PRIVATE sv_contract)
endif()

if(SV_CONTRACT_ONLY)
  message(STATUS "Layout only: no encryption, vault executable or integration test")
  return()
endif()

find_package(unofficial-sodium CONFIG REQUIRED)
add_library(vault_core STATIC
  src/vault.cpp src/crypto.cpp src/storage.cpp src/codec.cpp)
target_link_libraries(vault_core PUBLIC sv_contract PRIVATE unofficial-sodium::sodium)
add_executable(SecureVault WIN32 src/app.rc src/main.cpp src/gui.cpp src/file_dialog.cpp)
target_compile_definitions(SecureVault PRIVATE UNICODE _UNICODE)
target_include_directories(SecureVault PRIVATE src)
target_link_libraries(SecureVault PRIVATE gdiplus comctl32)
target_link_libraries(SecureVault PRIVATE vault_core unofficial-sodium::sodium ole32 uuid)
set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT SecureVault)

if(BUILD_TESTING)
  add_executable(sv_console tests/console_main.cpp src/console.cpp src/file_dialog.cpp)
  target_link_libraries(sv_console PRIVATE vault_core unofficial-sodium::sodium ole32 uuid)
  find_program(SV_POWERSHELL NAMES pwsh.exe powershell.exe REQUIRED)
  add_executable(sv_scenarios $<TARGET_OBJECTS:sv_scenario_objects>)
  target_link_libraries(sv_scenarios PRIVATE vault_core)
  add_test(NAME vault_restart_and_failures
    COMMAND "${SV_POWERSHELL}" -NoProfile -NonInteractive
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/Run-Demo.ps1"
            -Runner "$<TARGET_FILE:sv_scenarios>")
  set_tests_properties(vault_restart_and_failures PROPERTIES TIMEOUT 180)
  add_executable(sv_edges tests/edges.cpp)
  target_link_libraries(sv_edges PRIVATE vault_core unofficial-sodium::sodium)
  add_test(NAME vault_edges COMMAND sv_edges)
  add_executable(sv_menu tests/menu.cpp)
  target_link_libraries(sv_menu PRIVATE vault_core unofficial-sodium::sodium)
  add_test(NAME vault_menu COMMAND sv_menu "$<TARGET_FILE:sv_console>")
  add_dependencies(sv_menu sv_console)
  add_test(NAME vault_large
    COMMAND "${SV_POWERSHELL}" -NoProfile -NonInteractive
            -File "${CMAKE_CURRENT_SOURCE_DIR}/tests/Large.ps1"
            -App "$<TARGET_FILE:sv_console>")
  set_tests_properties(vault_menu vault_large PROPERTIES TIMEOUT 90)
endif()



if(BUILD_TESTING)
  add_executable(sv_gui tests/gui.cpp)
  target_link_libraries(sv_gui PRIVATE vault_core unofficial-sodium::sodium gdiplus)
  add_dependencies(sv_gui SecureVault)
  add_test(NAME vault_gui COMMAND sv_gui "$<TARGET_FILE:SecureVault>")
  set_tests_properties(vault_gui vault_menu PROPERTIES RUN_SERIAL TRUE TIMEOUT 100)
endif()

