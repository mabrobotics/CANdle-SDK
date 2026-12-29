cmake_minimum_required(VERSION 3.8...3.25)
project(commons)

add_subdirectory(shared_data)

add_library(logger STATIC logger/logger.cpp)
target_include_directories(logger PUBLIC logger)
target_compile_options(logger PRIVATE -fPIC)

if(NOT CANDLESDK_BUILD_PYTHON AND MAKE_TESTS)
  set(INSTALL_GTEST OFF)
  add_subdirectory(googletest)
  add_subdirectory(unit_test_runner)
endif()

if(MAKE_TESTS)
  add_unit_test_executable(logger_test logger/logger_test.cpp)
  target_link_libraries(logger_test PUBLIC logger)

  add_unit_test_executable(candle_frame_dto_test
                           candle_frame_dto_test/candle_frame_dto_test.cpp)
  target_link_libraries(candle_frame_dto_test PUBLIC shared_data)
endif()
