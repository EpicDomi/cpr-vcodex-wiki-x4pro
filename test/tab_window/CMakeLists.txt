add_executable(TabWindowTest TabWindowTest.cpp)
target_link_libraries(TabWindowTest PRIVATE crosspoint_test_common GTest::gtest_main)
target_include_directories(TabWindowTest PRIVATE ${REPO_ROOT}/src)
gtest_discover_tests(TabWindowTest)
