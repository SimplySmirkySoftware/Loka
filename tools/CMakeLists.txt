cmake_minimum_required(VERSION 3.15)
project(LokaHostTools LANGUAGES CXX)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
foreach(config IN LISTS CMAKE_CONFIGURATION_TYPES)
  string(TOUPPER "${config}" suffix)
  set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${suffix} "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
endforeach()

add_subdirectory(lrpc)
if(CMAKE_HOST_SYSTEM_NAME MATCHES "^(Darwin|Linux)$" AND NOT CMAKE_CROSSCOMPILING)
  add_subdirectory(pictgen)
endif()
