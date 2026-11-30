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

include(GoogleTest)
gtest_discover_tests(canlint_tests TEST_PREFIX "args.")
