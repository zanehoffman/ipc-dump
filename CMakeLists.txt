cmake_minimum_required(VERSION 3.16)

project(ipc_dump C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

option(IPC_DUMP_FETCH_BCC "Fetch BCC from upstream during configure" ON)

add_executable(ipc-dump
  src/ipc_dump.c
)

add_executable(uds-test-server
  test/uds_test_server.c
)

add_executable(uds-test-client
  test/uds_test_client.c
)

target_include_directories(ipc-dump PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_definitions(ipc-dump PRIVATE
  IPC_DUMP_BPF_SOURCE="${CMAKE_INSTALL_PREFIX}/share/ipc-dump/bpf/ipc_dump.bpf.c"
)

if(IPC_DUMP_FETCH_BCC)
  include(FetchBCC)

  set(ENABLE_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(ENABLE_MAN OFF CACHE BOOL "" FORCE)
  set(ENABLE_TESTS OFF CACHE BOOL "" FORCE)
  set(ENABLE_CPP_API OFF CACHE BOOL "" FORCE)
  set(ENABLE_USDT OFF CACHE BOOL "" FORCE)
  set(ENABLE_LIBDEBUGINFOD OFF CACHE BOOL "" FORCE)
  set(ENABLE_LLVM_SHARED ON CACHE BOOL "" FORCE)
  set(ENABLE_PYTHON_BINDINGS OFF CACHE BOOL "" FORCE)
  set(ENABLE_LUA_BINDINGS OFF CACHE BOOL "" FORCE)
  set(REVISION "0.0.0+e1446ea4" CACHE STRING "" FORCE)
  set(REVISION_LAST "0.0.0" CACHE STRING "" FORCE)

  ipc_dump_fetch_bcc(BCC_SOURCE_DIR BCC_BINARY_DIR)
  add_subdirectory("${BCC_SOURCE_DIR}" "${BCC_BINARY_DIR}")

  target_include_directories(ipc-dump PRIVATE
    ${BCC_SOURCE_DIR}/src/cc
    ${BCC_BINARY_DIR}/src/cc
  )
  target_link_libraries(ipc-dump PRIVATE bcc-static)
else()
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(BCC REQUIRED bcc)

  target_include_directories(ipc-dump PRIVATE ${BCC_INCLUDE_DIRS})
  target_link_directories(ipc-dump PRIVATE ${BCC_LIBRARY_DIRS})
  target_link_libraries(ipc-dump PRIVATE ${BCC_LIBRARIES})
  target_compile_options(ipc-dump PRIVATE ${BCC_CFLAGS_OTHER})
endif()

install(TARGETS ipc-dump RUNTIME DESTINATION bin)
install(TARGETS uds-test-server uds-test-client RUNTIME DESTINATION bin)
install(FILES bpf/ipc_dump.bpf.c DESTINATION share/ipc-dump/bpf)
