# No game files needed: configure this folder by itself (cmake -S tests -B build/tests -G Ninja).
cmake_minimum_required(VERSION 3.20)
project(mku_tests C)
enable_testing()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(CASES ${CMAKE_BINARY_DIR}/interp_cases.c)
add_custom_command(OUTPUT ${CASES}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/gen_interp_cases.py ${CASES}
    DEPENDS gen_interp_cases.py ${ROOT}/recomp/emit.py ${ROOT}/recomp/mips.py)
# same flags as the game: generated code relies on wrapping arithmetic
add_compile_options(-O2 -fwrapv -fno-strict-aliasing -Wall -Wno-unused-label -Wno-unused-variable
                    -Wno-parentheses-equality -Wno-tautological-compare -Wno-empty-body)
include_directories(${ROOT}/runtime ${CMAKE_CURRENT_SOURCE_DIR})
link_libraries(-static)
add_executable(test_interp test_interp.c ${ROOT}/runtime/interp.c ${CASES})
add_executable(test_coro test_coro.c ${ROOT}/runtime/coro.c)
target_link_libraries(test_coro PRIVATE psapi)
add_executable(test_savedata test_savedata.c ${ROOT}/runtime/hle/utility.c ${ROOT}/runtime/hle/io.c)
target_include_directories(test_savedata PRIVATE ${ROOT}/runtime/win)
target_compile_options(test_savedata PRIVATE -include ${ROOT}/runtime/win/compat.h)
add_test(NAME interp COMMAND test_interp)
add_test(NAME coro COMMAND test_coro)
add_test(NAME savedata COMMAND test_savedata)
