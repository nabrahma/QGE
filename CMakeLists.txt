# Normally run through ./check, which picks the compiler and the build folder.
cmake_minimum_required(VERSION 3.22)
project(qge C)

option(QGE_SANITIZE "AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(QGE_FUZZ "Build one libFuzzer program per src/*/*_fuzz.c (clang only)" OFF)

if(CMAKE_C_COMPILER_ID STREQUAL "Clang")
  set(min_version 18)
elseif(CMAKE_C_COMPILER_ID STREQUAL "GNU")
  set(min_version 13)
else()
  message(FATAL_ERROR "QGE builds with clang 18+ or gcc 13+, not ${CMAKE_C_COMPILER_ID}")
endif()
if(CMAKE_C_COMPILER_VERSION VERSION_LESS min_version)
  message(FATAL_ERROR "${CMAKE_C_COMPILER_ID} ${CMAKE_C_COMPILER_VERSION} is too old, need ${min_version}")
endif()

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "" FORCE)
endif()
set(QGE_OPTIMIZE "-O2" CACHE STRING "Optimisation flags; ./check full tries several")
set(CMAKE_C_FLAGS_RELWITHDEBINFO "${QGE_OPTIMIZE} -g")   # no -DNDEBUG: programmer mistakes must assert (PRD R9)
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreadedDLL)   # the only Windows runtime AddressSanitizer accepts

add_compile_options(
  -ffp-contract=off                          # PRD R1: the same floats from every compiler
  -Wall -Wextra -Wshadow -Wstrict-prototypes -Wvla -Werror
  "-fmacro-prefix-map=${CMAKE_SOURCE_DIR}/=")   # tests print src/base/x_test.c:12
if(WIN32)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
endif()
if(QGE_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()
if(QGE_FUZZ)
  add_compile_options(-fsanitize=fuzzer-no-link)
endif()

# A module is a folder. Adding src/<name>/<name>.c or <name>_test.c needs no change here.
file(GLOB engine_src CONFIGURE_DEPENDS src/*/*.c)
set(test_src ${engine_src})
set(fuzz_src ${engine_src})
list(FILTER engine_src EXCLUDE REGEX "_(test|bench|fuzz)\\.c$")
list(FILTER test_src INCLUDE REGEX "_test\\.c$")
list(FILTER fuzz_src INCLUDE REGEX "_fuzz\\.c$")

add_library(qge_engine STATIC ${engine_src})
target_include_directories(qge_engine PUBLIC src)
if(NOT WIN32)
  target_link_libraries(qge_engine PUBLIC m ${CMAKE_DL_LIBS})   # miniaudio loads the sound system while running
endif()

# ./check downloads these at the commits pinned in PRD section 4 and passes their folders.
if(QGE_LUA)
  add_library(lua STATIC ${QGE_LUA}/onelua.c)
  target_compile_definitions(lua PRIVATE MAKE_LIB)
  # table.sort reads the clock otherwise. As an option, because CMake drops definitions that take arguments.
  target_compile_options(lua PRIVATE -w "-Dl_randomizePivot(L)=0")
  target_include_directories(lua SYSTEM PUBLIC ${QGE_LUA})
  target_link_libraries(qge_engine PRIVATE lua)
endif()
if(QGE_SDL)
  find_package(SDL3 REQUIRED CONFIG PATHS ${QGE_SDL} NO_DEFAULT_PATH)
  target_link_libraries(qge_engine PUBLIC SDL3::SDL3)
endif()
if(EXISTS ${CMAKE_SOURCE_DIR}/third_party)
  target_include_directories(qge_engine SYSTEM PRIVATE third_party third_party/miniaudio)
endif()

add_executable(qge src/main.c)
target_link_libraries(qge PRIVATE qge_engine)

add_executable(engine_tests tests/main.c ${test_src})
target_link_libraries(engine_tests PRIVATE qge_engine)

if(QGE_FUZZ)
  foreach(source ${fuzz_src})
    get_filename_component(name ${source} NAME_WE)
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE qge_engine)
    target_link_options(${name} PRIVATE -fsanitize=fuzzer)
  endforeach()
endif()
