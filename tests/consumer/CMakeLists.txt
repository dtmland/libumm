cmake_minimum_required(VERSION 3.24)
project(umm_consumer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT DEFINED UMM_CONSUMER_VERSION)
  set(UMM_CONSUMER_VERSION 0.3)
endif()
find_package(umm ${UMM_CONSUMER_VERSION} CONFIG REQUIRED)

add_executable(umm_consumer main.cpp)
target_link_libraries(umm_consumer PRIVATE umm::umm)
