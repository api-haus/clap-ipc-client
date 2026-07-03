cmake_minimum_required(VERSION 3.20)
project(clap_ipc_client LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT TARGET music_router)
  set(MUSIC_ROUTER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  add_subdirectory(third_party/music-router music-router)
endif()

set(CLAP_IPC_CLIENT_SOURCES
  src/session.cpp
  src/abi.cpp)

if(WIN32)
  list(APPEND CLAP_IPC_CLIENT_SOURCES
    src/shm_win.cpp
    src/control_pipe_win.cpp)
else()
  list(APPEND CLAP_IPC_CLIENT_SOURCES
    src/shm_posix.cpp
    src/control_uds.cpp)
endif()

add_library(clap_ipc_client SHARED ${CLAP_IPC_CLIENT_SOURCES})
add_library(clap_ipc_client::clap_ipc_client ALIAS clap_ipc_client)

set_target_properties(clap_ipc_client PROPERTIES
  OUTPUT_NAME clap_ipc_client
  C_VISIBILITY_PRESET hidden
  CXX_VISIBILITY_PRESET hidden)

target_include_directories(clap_ipc_client PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)

target_compile_definitions(clap_ipc_client PRIVATE MR_CLIENT_BUILD)

target_link_libraries(clap_ipc_client PRIVATE music_router::music_router)

if(UNIX AND NOT APPLE)
  target_link_libraries(clap_ipc_client PRIVATE rt pthread)
endif()
