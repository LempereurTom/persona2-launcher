cmake_minimum_required(VERSION 3.24)
project(Persona2Launcher VERSION 1.1.0 LANGUAGES C CXX ASM)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(P2L_STATIC "Link SDL3, SDL3_ttf and the C++ runtime statically (single exe)" ON)

add_subdirectory(launcher)
