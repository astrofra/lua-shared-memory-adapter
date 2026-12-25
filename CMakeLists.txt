cmake_minimum_required(VERSION 3.22)
project(lua-shm VERSION 1.0.0 LANGUAGES C CXX)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "lua-shm currently supports 64-bit Windows")
endif()

if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
  set(CMAKE_INSTALL_PREFIX "${PROJECT_SOURCE_DIR}/installs" CACHE PATH "Install directory" FORCE)
endif()

add_library(shm SHARED src/shm.cpp)
option(SHM_BUILD_LUA "Include the Lua 5.4 extension" ON)
if(SHM_BUILD_LUA)
  set(SHM_FABGEN_PATH "" CACHE PATH "Directory containing FABGen bind.py")
  if(NOT EXISTS "${SHM_FABGEN_PATH}/bind.py")
    message(FATAL_ERROR "Set SHM_FABGEN_PATH to FABGen or use SHM_BUILD_LUA=OFF")
  endif()
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  find_package(Lua 5.4 EXACT REQUIRED)
  set(generated "${CMAKE_CURRENT_BINARY_DIR}/generated")
  add_custom_command(
    OUTPUT "${generated}/bind_Lua.cpp" "${generated}/bind_Lua.h" "${generated}/fabgen.h"
    COMMAND Python3::Interpreter -B "${SHM_FABGEN_PATH}/bind.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/binding/bind_shm.py"
            --lua --out "${generated}" --prefix lua_shm
    DEPENDS binding/bind_shm.py "${SHM_FABGEN_PATH}/bind.py" "${SHM_FABGEN_PATH}/gen.py"
            "${SHM_FABGEN_PATH}/lang/lua.py" "${SHM_FABGEN_PATH}/lib/lua/std.py"
    VERBATIM)
  target_sources(shm PRIVATE "${generated}/bind_Lua.cpp")
  if(MSVC)
    # FABGen emits optional conversion functions and unused callback arguments.
    set_source_files_properties("${generated}/bind_Lua.cpp" PROPERTIES COMPILE_OPTIONS "/wd4100;/wd4505")
  endif()
  target_include_directories(shm PRIVATE binding "${LUA_INCLUDE_DIR}")
  target_link_libraries(shm PRIVATE ${LUA_LIBRARIES})
endif()
target_compile_features(shm PRIVATE cxx_std_17)
target_compile_definitions(shm PRIVATE SHM_BUILD WIN32_LEAN_AND_MEAN NOMINMAX)
target_include_directories(shm PUBLIC include)
set_target_properties(shm PROPERTIES PREFIX "")
if(MSVC)
  target_compile_options(shm PRIVATE /W4 /utf-8)
endif()

install(TARGETS shm RUNTIME DESTINATION . ARCHIVE DESTINATION lib)
install(FILES include/shm.h DESTINATION include)
install(FILES README.md LICENSE VALIDATION.md THIRD_PARTY.md DESTINATION .)
install(DIRECTORY examples/ DESTINATION examples)

include(CTest)
if(BUILD_TESTING)
  add_executable(shm_peer examples/exchange.c)
  target_link_libraries(shm_peer PRIVATE shm)
  add_executable(shm_benchmark tests/benchmark.c)
  target_link_libraries(shm_benchmark PRIVATE shm)
  add_executable(test_native tests/native.c)
  target_link_libraries(test_native PRIVATE shm)
  add_test(NAME native COMMAND test_native)
  set(peers c)
  if(SHM_BUILD_LUA)
    list(APPEND peers lua)
    find_program(SHM_LUA_EXECUTABLE NAMES lua54 lua5.4 lua REQUIRED)
    get_filename_component(lua_dir "${SHM_LUA_EXECUTABLE}" DIRECTORY)
    add_test(NAME lua_api COMMAND "${SHM_LUA_EXECUTABLE}" -E
             "${CMAKE_CURRENT_SOURCE_DIR}/tests/lua_api.lua")
    add_test(NAME windows_ipc COMMAND Python3::Interpreter -B
             "${CMAKE_CURRENT_SOURCE_DIR}/tests/windows.py" "${SHM_LUA_EXECUTABLE}")
    set_tests_properties(lua_api windows_ipc PROPERTIES
                         WORKING_DIRECTORY "$<TARGET_FILE_DIR:shm>" TIMEOUT 25)
    set_tests_properties(native PROPERTIES ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${lua_dir}")
  endif()
  foreach(from IN LISTS peers)
    foreach(to IN LISTS peers)
      set(test "exchange_${from}_${to}")
      add_test(NAME ${test} COMMAND ${CMAKE_COMMAND}
               "-DPEER=$<TARGET_FILE:shm_peer>" "-DLUA=${SHM_LUA_EXECUTABLE}"
               "-DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/examples/exchange.lua"
               "-DFROM=${from}" "-DTO=${to}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/exchange.cmake")
      set_tests_properties(${test} PROPERTIES WORKING_DIRECTORY "$<TARGET_FILE_DIR:shm>" TIMEOUT 30)
      if(SHM_BUILD_LUA)
        set_tests_properties(${test} PROPERTIES ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${lua_dir}")
      endif()
    endforeach()
  endforeach()
endif()
