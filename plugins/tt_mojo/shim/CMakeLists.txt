cmake_minimum_required(VERSION 3.22)
project(tt_shim LANGUAGES C CXX)

find_package(TT-Metalium REQUIRED)
add_library(mojo_tt_shim SHARED tt_shim.cpp)
target_compile_features(mojo_tt_shim PRIVATE cxx_std_20)
target_link_libraries(mojo_tt_shim PRIVATE TT::Metalium)
