cmake_minimum_required(VERSION 3.15)

project(pyCandle)

find_package(Python COMPONENTS Interpreter Development.Module REQUIRED)
find_package(pybind11 CONFIG REQUIRED)
pybind11_add_module(pyCandle MODULE src/bindings.cpp)

target_link_libraries(pyCandle PRIVATE candle)
install(TARGETS pyCandle LIBRARY DESTINATION .)
