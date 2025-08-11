cmake_minimum_required(VERSION 3.20)
project(distcache VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Options
option(BUILD_TESTS "Build tests" ON)
option(BUILD_BENCHMARKS "Build benchmarks" OFF)
option(ENABLE_SANITIZERS "Enable sanitizers" OFF)

# Export compile commands for tooling
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Set default build type if not specified
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Compiler flags
set(CMAKE_CXX_FLAGS_DEBUG "-g -O0")
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG")

if(ENABLE_SANITIZERS)
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fsanitize=address,undefined -fno-omit-frame-pointer")
  set(CMAKE_LINKER_FLAGS "${CMAKE_LINKER_FLAGS} -fsanitize=address,undefined")
endif()

# Find packages
find_package(Threads REQUIRED)

# Optional packages - we'll add them as we implement features
find_package(fmt CONFIG)
find_package(spdlog CONFIG)
find_package(Protobuf CONFIG)
find_package(gRPC CONFIG)

if(BUILD_TESTS)
  find_package(GTest CONFIG)
  if(GTest_FOUND)
    enable_testing()
  endif()
endif()

# Include directories
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include)

# Proto files (only if protobuf and gRPC are found)
if(Protobuf_FOUND AND gRPC_FOUND)
  file(GLOB_RECURSE PROTO_FILES ${CMAKE_CURRENT_SOURCE_DIR}/proto/*.proto)
  if(PROTO_FILES)
    protobuf_generate_cpp(PROTO_SRCS PROTO_HDRS ${PROTO_FILES})
    grpc_generate_cpp(GRPC_SRCS GRPC_HDRS ${CMAKE_CURRENT_SOURCE_DIR}/proto ${PROTO_FILES})
  endif()
endif()

# Library sources
file(GLOB_RECURSE LIB_SOURCES 
  ${CMAKE_CURRENT_SOURCE_DIR}/src/common/*.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/store/*.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/network/*.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/eviction/*.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/consensus/*.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/metrics/*.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/replication/*.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/router/*.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/admin/*.cpp
)

# Create static library (only if we have sources)
if(LIB_SOURCES)
  add_library(distcache_lib STATIC ${LIB_SOURCES})
  
  target_link_libraries(distcache_lib
    PUBLIC
      Threads::Threads
  )
  
  if(spdlog_FOUND)
    target_link_libraries(distcache_lib PUBLIC spdlog::spdlog)
    target_compile_definitions(distcache_lib PUBLIC HAS_SPDLOG)
  endif()
  
  if(fmt_FOUND)
    target_link_libraries(distcache_lib PUBLIC fmt::fmt)
    target_compile_definitions(distcache_lib PUBLIC HAS_FMT)
  endif()
  
  target_include_directories(distcache_lib
    PUBLIC
      ${CMAKE_CURRENT_SOURCE_DIR}/include
      ${CMAKE_CURRENT_BINARY_DIR}
  )
endif()

# Main executable
add_executable(distcache src/main.cpp)
if(TARGET distcache_lib)
  target_link_libraries(distcache PRIVATE distcache_lib)
else()
  target_link_libraries(distcache PRIVATE Threads::Threads)
  if(spdlog_FOUND)
    target_link_libraries(distcache PRIVATE spdlog::spdlog)
    target_compile_definitions(distcache PRIVATE HAS_SPDLOG)
  endif()
endif()

# Tests
if(BUILD_TESTS)
  add_subdirectory(tests)
endif()

# Benchmarks
if(BUILD_BENCHMARKS)
  add_subdirectory(benchmarks)
endif()

# Install targets
install(TARGETS distcache
  RUNTIME DESTINATION bin
)

install(DIRECTORY include/
  DESTINATION include
  FILES_MATCHING PATTERN "*.h"
)