cmake_minimum_required(VERSION 3.15)
project(aqplus_zwackery_diagnostic LANGUAGES CXX)

add_library(zwdg MODULE Diagnostic.cpp)
target_compile_features(zwdg PRIVATE cxx_std_17)
target_include_directories(zwdg PRIVATE ../../fpga_cores)
