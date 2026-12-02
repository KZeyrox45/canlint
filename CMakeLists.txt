cmake_minimum_required(VERSION 3.25)

project(canlint VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(CANLINT_WERROR "Treat compiler warnings as errors" OFF)

if(MSVC)
  set(CANLINT_WARNINGS /W4)
else()
  set(CANLINT_WARNINGS -Wall -Wextra -Wpedantic -Wconversion)
endif()

function(canlint_enable_warnings target)
  target_compile_options(${target} PRIVATE ${CANLINT_WARNINGS})
  if(CANLINT_WERROR)
    if(MSVC)
      target_compile_options(${target} PRIVATE /WX)
    else()
      target_compile_options(${target} PRIVATE -Werror)
    endif()
  endif()
endfunction()

# Everything except src/main.cpp; later tasks add the dbc/ and codec/ sources here.
add_library(canlint_core STATIC
  src/bench/bench.cpp
  src/cli/args.cpp
  src/dbc/bitcodec.cpp
  src/dbc/bits.cpp
  src/dbc/lexer.cpp
  src/dbc/mux.cpp
  src/dbc/parser.cpp
  src/dbc/physical.cpp
  src/dbc/validator.cpp
  src/decode/decoder.cpp
  src/diagnostics.cpp
  src/io/candump_reader.cpp
  src/io/csv_reader.cpp
  src/report/json_report.cpp
)
target_include_directories(canlint_core PUBLIC src)
canlint_enable_warnings(canlint_core)
if(WIN32)
  # PeakWorkingSetSize lives in psapi; a static library propagates the link requirement.
  target_link_libraries(canlint_core PRIVATE psapi)
endif()

add_executable(canlint src/main.cpp)
target_link_libraries(canlint PRIVATE canlint_core)
canlint_enable_warnings(canlint)

enable_testing()
add_subdirectory(tests)
