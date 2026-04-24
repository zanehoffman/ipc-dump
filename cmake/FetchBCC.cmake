include(FetchContent)

set(IPC_DUMP_BCC_GIT_REPOSITORY "https://github.com/iovisor/bcc.git" CACHE STRING "BCC git repository")
set(IPC_DUMP_BCC_GIT_TAG "e1446ea4139495a029fcacb22ae02c0e00e5914e" CACHE STRING "Pinned BCC git revision")

function(ipc_dump_patch_bcc_tree bcc_source_dir)
  set(bcc_src_cmakelists "${bcc_source_dir}/src/CMakeLists.txt")
  file(READ "${bcc_src_cmakelists}" bcc_src_contents)

  set(old_block "if(ENABLE_CLANG_JIT)\nadd_subdirectory(python)\nadd_subdirectory(lua)\nendif()")
  set(new_block "option(ENABLE_PYTHON_BINDINGS \"Build BCC Python bindings\" OFF)\noption(ENABLE_LUA_BINDINGS \"Build BCC Lua bindings\" OFF)\n\nif(ENABLE_CLANG_JIT)\nif(ENABLE_PYTHON_BINDINGS)\nadd_subdirectory(python)\nendif()\nif(ENABLE_LUA_BINDINGS)\nadd_subdirectory(lua)\nendif()\nendif()")

  string(FIND "${bcc_src_contents}" "${old_block}" old_block_pos)
  if(old_block_pos EQUAL -1)
    string(FIND "${bcc_src_contents}" "${new_block}" new_block_pos)
    if(NOT new_block_pos EQUAL -1)
      return()
    endif()
    message(FATAL_ERROR "Unable to patch BCC src/CMakeLists.txt; expected block not found")
  endif()

  string(REPLACE "${old_block}" "${new_block}" bcc_src_contents "${bcc_src_contents}")
  file(WRITE "${bcc_src_cmakelists}" "${bcc_src_contents}")
endfunction()

function(ipc_dump_fetch_bcc out_source_dir out_binary_dir)
  FetchContent_Declare(
    bcc
    GIT_REPOSITORY "${IPC_DUMP_BCC_GIT_REPOSITORY}"
    GIT_TAG "${IPC_DUMP_BCC_GIT_TAG}"
    GIT_SHALLOW TRUE
    GIT_SUBMODULES_RECURSE TRUE
  )

  FetchContent_GetProperties(bcc)
  if(NOT bcc_POPULATED)
    FetchContent_Populate(bcc)
    ipc_dump_patch_bcc_tree("${bcc_SOURCE_DIR}")
  endif()

  set(${out_source_dir} "${bcc_SOURCE_DIR}" PARENT_SCOPE)
  set(${out_binary_dir} "${bcc_BINARY_DIR}" PARENT_SCOPE)
endfunction()
