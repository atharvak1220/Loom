add_test([=[BasicTest.OnePlusOneIsTwo]=]  [==[/home/atharvak/Loom project/Loom/build-asan/loom-tests]==] [==[--gtest_filter=BasicTest.OnePlusOneIsTwo]==] --gtest_also_run_disabled_tests)
set_tests_properties([=[BasicTest.OnePlusOneIsTwo]=]
  PROPERTIES
    
    DEF_SOURCE_LINE [==[/home/atharvak/Loom project/Loom/tests/test_main.cpp:3]==]
    WORKING_DIRECTORY [==[/home/atharvak/Loom project/Loom/build-asan]==]
    SKIP_REGULAR_EXPRESSION [==[\[  SKIPPED \]]==]
    
)
set(loom-tests_TESTS [==[BasicTest.OnePlusOneIsTwo]==])
