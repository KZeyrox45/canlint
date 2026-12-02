include(FetchContent)

# GoogleTest is a development-only dependency; the shipped binary does not link it.
FetchContent_Declare(
  googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG v1.14.0
  GIT_SHALLOW TRUE
)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_executable(canlint_tests
  test_args.cpp
)
target_link_libraries(canlint_tests PRIVATE canlint_core GTest::gtest_main)
canlint_enable_warnings(canlint_tests)

# A separate executable keeps the "args." prefix honest: gtest_discover_tests applies
# TEST_PREFIX to every test in its target, so lexer tests in canlint_tests would be
# registered as "args.Lexer.*".
add_executable(canlint_lexer_tests
  test_lexer.cpp
)
target_link_libraries(canlint_lexer_tests PRIVATE canlint_core GTest::gtest_main)
canlint_enable_warnings(canlint_lexer_tests)

add_executable(canlint_parser_tests
  test_parser.cpp
)
target_link_libraries(canlint_parser_tests PRIVATE canlint_core GTest::gtest_main)
canlint_enable_warnings(canlint_parser_tests)
target_compile_definitions(canlint_parser_tests PRIVATE
  CANLINT_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

add_executable(canlint_validator_tests
  test_validator.cpp
)
target_link_libraries(canlint_validator_tests PRIVATE canlint_core GTest::gtest_main)
canlint_enable_warnings(canlint_validator_tests)

add_executable(canlint_bitcodec_tests
  test_bitcodec.cpp
)
target_link_libraries(canlint_bitcodec_tests PRIVATE canlint_core GTest::gtest_main)
canlint_enable_warnings(canlint_bitcodec_tests)

add_executable(canlint_physical_tests
  test_physical.cpp
)
target_link_libraries(canlint_physical_tests PRIVATE canlint_core GTest::gtest_main)
canlint_enable_warnings(canlint_physical_tests)

add_executable(canlint_mux_tests
  test_mux.cpp
)
target_link_libraries(canlint_mux_tests PRIVATE canlint_core GTest::gtest_main)
canlint_enable_warnings(canlint_mux_tests)

add_executable(canlint_logreader_tests
  test_logreader.cpp
)
target_link_libraries(canlint_logreader_tests PRIVATE canlint_core GTest::gtest_main)
canlint_enable_warnings(canlint_logreader_tests)

add_executable(canlint_decoder_tests
  test_decoder.cpp
)
target_link_libraries(canlint_decoder_tests PRIVATE canlint_core GTest::gtest_main)
canlint_enable_warnings(canlint_decoder_tests)

add_executable(canlint_differential_tests
  test_differential_smoke.cpp
)
target_link_libraries(canlint_differential_tests PRIVATE canlint_core GTest::gtest_main)
canlint_enable_warnings(canlint_differential_tests)
target_compile_definitions(canlint_differential_tests PRIVATE
  CANLINT_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

add_executable(canlint_bench_tests
  test_bench.cpp
)
target_link_libraries(canlint_bench_tests PRIVATE canlint_core GTest::gtest_main)
canlint_enable_warnings(canlint_bench_tests)
target_compile_definitions(canlint_bench_tests PRIVATE
  CANLINT_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")

include(GoogleTest)
gtest_discover_tests(canlint_tests TEST_PREFIX "args.")
gtest_discover_tests(canlint_lexer_tests TEST_PREFIX "lexer.")
gtest_discover_tests(canlint_parser_tests TEST_PREFIX "parser.")
gtest_discover_tests(canlint_validator_tests TEST_PREFIX "validator.")
gtest_discover_tests(canlint_bitcodec_tests TEST_PREFIX "bitcodec.")
gtest_discover_tests(canlint_physical_tests TEST_PREFIX "physical.")
gtest_discover_tests(canlint_mux_tests TEST_PREFIX "mux.")
gtest_discover_tests(canlint_logreader_tests TEST_PREFIX "logreader.")
gtest_discover_tests(canlint_decoder_tests TEST_PREFIX "decoder.")
gtest_discover_tests(canlint_differential_tests TEST_PREFIX "differential.")
gtest_discover_tests(canlint_bench_tests TEST_PREFIX "bench.")
