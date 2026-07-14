cmake_minimum_required(VERSION 3.20)
project(EventQueryLang)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

file(GLOB_RECURSE SOURCES "src/*.cpp")
add_executable(eql main.cpp ${SOURCES})
target_include_directories(eql PRIVATE src)

if (MSVC)
    target_compile_options(eql PRIVATE /W4)
else()
    target_compile_options(eql PRIVATE -Wall -Wextra -Wpedantic)
endif()
