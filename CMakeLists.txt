cmake_minimum_required(VERSION 3.20)

project(ParallelLogLab VERSION 0.1.0 LANGUAGES CXX)

include(CTest)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
foreach(config ${CMAKE_CONFIGURATION_TYPES})
  string(TOUPPER "${config}" config_upper)
  set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${config_upper} "${CMAKE_BINARY_DIR}")
endforeach()

find_package(Threads REQUIRED)

set(PLL_CORE_SOURCES
    src/core/log_parser.cpp
    src/core/analyzer.cpp
    src/core/json_writer.cpp
    src/threading/thread_pool.cpp
    src/threading/parallel_analyzer.cpp)

add_library(pll_core STATIC ${PLL_CORE_SOURCES})
target_include_directories(pll_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(pll_core PUBLIC cxx_std_20)
target_link_libraries(pll_core PUBLIC Threads::Threads)

add_executable(pll src/cli/main.cpp)
target_link_libraries(pll PRIVATE pll_core)

add_executable(pll_log_generator tools/log_generator.cpp)
target_compile_features(pll_log_generator PRIVATE cxx_std_20)

if(BUILD_TESTING)
  file(GLOB PLL_TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp)
  add_executable(pll_tests ${PLL_TEST_SOURCES})
  target_link_libraries(pll_tests PRIVATE pll_core)
  add_test(NAME pll_tests COMMAND pll_tests)
  set_tests_properties(pll_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")
endif()
