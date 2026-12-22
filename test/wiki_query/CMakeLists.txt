add_executable(WikiQueryTest WikiQueryTest.cpp)
target_link_libraries(WikiQueryTest PRIVATE crosspoint_test_common GTest::gtest_main)
target_include_directories(WikiQueryTest PRIVATE ${REPO_ROOT}/src)
gtest_discover_tests(WikiQueryTest)
