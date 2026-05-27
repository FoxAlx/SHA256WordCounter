cmake_minimum_required(VERSION 3.10.0)
project(SHA256WordCounter VERSION 0.1.0 LANGUAGES C CXX)

add_executable(SHA256WordCounter main.cpp)

set_property(TARGET SHA256WordCounter PROPERTY CXX_STANDARD 17)