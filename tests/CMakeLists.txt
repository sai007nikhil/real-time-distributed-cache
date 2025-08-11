if(GTest_FOUND)
  # Unit tests
  add_executable(store_test unit/store_test.cpp)
  target_link_libraries(store_test 
    PRIVATE 
      distcache_lib
      GTest::gtest
      GTest::gtest_main
  )
  add_test(NAME store_test COMMAND store_test)
  
  # Add more test executables here as we create them
endif()