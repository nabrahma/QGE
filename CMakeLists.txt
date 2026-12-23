# Normally run through ./check, which picks the compiler and the build folder.
cmake_minimum_required(VERSION 3.22)
if(NOT CMAKE_BUILD_TYPE)   # before project(), which picks Debug by itself for clang on Windows
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "")
endif()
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

set(QGE_OPTIMIZE "-O2" CACHE STRING "Optimisation flags; ./check full tries several")
set(CMAKE_C_FLAGS_RELWITHDEBINFO "${QGE_OPTIMIZE} -g")   # no -DNDEBUG: programmer mistakes must assert (PRD R9)
set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreadedDLL)   # the only Windows runtime AddressSanitizer accepts

add_compile_options(
  -ffp-contract=off                          # PRD R1: the same floats from every compiler
  -Wall -Wextra -Wshadow $<$<COMPILE_LANGUAGE:C>:-Wstrict-prototypes> -Wvla -Werror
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
set(bench_src ${engine_src})
list(FILTER engine_src EXCLUDE REGEX "_(test|bench|fuzz)\\.c$")
list(FILTER test_src INCLUDE REGEX "_test\\.c$")
list(FILTER fuzz_src INCLUDE REGEX "_fuzz\\.c$")
list(FILTER bench_src INCLUDE REGEX "_bench\\.c$")

add_library(qge_engine STATIC ${engine_src})
target_include_directories(qge_engine PUBLIC src)
if(NOT WIN32)
  target_link_libraries(qge_engine PUBLIC m ${CMAKE_DL_LIBS})   # miniaudio loads the sound system while running
endif()

# ./check downloads these at the commits pinned in PRD section 4 and passes their folders.
if(QGE_LUA)
  add_library(lua STATIC ${QGE_LUA}/onelua.c)
  target_compile_definitions(lua PRIVATE MAKE_LIB)
  target_compile_options(lua PRIVATE -w "SHELL:-include \"${CMAKE_SOURCE_DIR}/src/script/lua_config.h\"")   # same results everywhere
  target_include_directories(lua SYSTEM PUBLIC ${QGE_LUA})
  target_link_libraries(qge_engine PRIVATE lua)
endif()
if(QGE_SDL)
  find_package(SDL3 REQUIRED CONFIG PATHS ${QGE_SDL} NO_DEFAULT_PATH)
  target_link_libraries(qge_engine PUBLIC SDL3::SDL3)
endif()
if(EXISTS ${CMAKE_SOURCE_DIR}/third_party)
  target_include_directories(qge_engine SYSTEM PRIVATE third_party third_party/kb third_party/miniaudio)
endif()

add_executable(qge src/main.c)
target_link_libraries(qge PRIVATE qge_engine)

file(GLOB cross_test_src CONFIGURE_DEPENDS tests/*_test.c)   # tests of several modules together
add_executable(engine_tests tests/main.c ${test_src} ${cross_test_src})
target_link_libraries(engine_tests PRIVATE qge_engine)
target_compile_definitions(engine_tests PRIVATE "QGE_BUILD=\"${CMAKE_BINARY_DIR}\"")   # where tests find shaders and leave images
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/images ${CMAKE_BINARY_DIR}/reload ${CMAKE_BINARY_DIR}/app_test)

add_executable(shots tests/shots.c)   # pictures of the game for people, ./check slice
target_link_libraries(shots PRIVATE qge_engine)
add_executable(room_shots tests/room_shots.c)   # pictures of src/draw3d in a test room, for people
target_link_libraries(room_shots PRIVATE qge_engine)
target_compile_definitions(room_shots PRIVATE "QGE_BUILD=\"${CMAKE_BINARY_DIR}\"")

add_executable(editor_shots tests/editor_shots.c)   # the same for the editor: editor_shots <folder>
target_link_libraries(editor_shots PRIVATE qge_engine)

# What the editor finds next to the program: the help, and what new projects start from. The template "desk" is the game itself.
file(GLOB_RECURSE editor_files CONFIGURE_DEPENDS api/*.lua templates/* game/*.lua)
add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/editor_files.stamp DEPENDS ${editor_files} VERBATIM
  COMMAND ${CMAKE_COMMAND} -E rm -rf ${CMAKE_BINARY_DIR}/api ${CMAKE_BINARY_DIR}/templates
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/api ${CMAKE_BINARY_DIR}/api
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/templates ${CMAKE_BINARY_DIR}/templates
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/game ${CMAKE_BINARY_DIR}/templates/desk
  COMMAND ${CMAKE_COMMAND} -E touch ${CMAKE_BINARY_DIR}/editor_files.stamp)
add_custom_target(editor_files ALL DEPENDS ${CMAKE_BINARY_DIR}/editor_files.stamp)
add_dependencies(engine_tests editor_files)

if(bench_src)
  add_executable(engine_bench tests/main.c ${bench_src})
  target_link_libraries(engine_bench PRIVATE qge_engine)
  target_compile_definitions(engine_bench PRIVATE "QGE_BUILD=\"${CMAKE_BINARY_DIR}\"")   # where they find shaders
endif()

# shaders/<name>.hlsl becomes shaders/<name>.vert.spv and .frag.spv in the build folder. A bad shader never replaces a good one.
file(GLOB shader_src CONFIGURE_DEPENDS shaders/*.hlsl)
file(GLOB shader_includes CONFIGURE_DEPENDS shaders/*.hlsli)
find_program(GLSLC glslc)
find_program(SPIRV_VAL spirv-val)
if(GLSLC)
  set(validate ${CMAKE_COMMAND} -E echo not validated:)
  if(SPIRV_VAL)
    set(validate ${SPIRV_VAL})
  endif()
  set(shaders)
  foreach(source ${shader_src})
    get_filename_component(name ${source} NAME_WE)
    foreach(stage vert frag)
      string(SUBSTRING ${stage} 0 1 letter)
      set(out ${CMAKE_BINARY_DIR}/shaders/${name}.${stage}.spv)
      add_custom_command(OUTPUT ${out} DEPENDS ${source} ${shader_includes} VERBATIM
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/shaders
        COMMAND ${GLSLC} -x hlsl -O -fshader-stage=${stage} -fentry-point=${letter}s_main ${source} -o ${out}.new
        COMMAND ${validate} ${out}.new
        COMMAND ${CMAKE_COMMAND} -E rename ${out}.new ${out})
      list(APPEND shaders ${out})
    endforeach()
  endforeach()
  add_custom_target(shaders ALL DEPENDS ${shaders})
endif()

# The cook tool, the only C++ (PRD section 2). Every build cooks assets/ into its own assets folder, so the tools are always
# optimised and never sanitised.
if(QGE_MSDFGEN)
  string(REGEX REPLACE "clang([^/]*)$" "clang++\\1" cxx "${CMAKE_C_COMPILER}")
  string(REGEX REPLACE "gcc([^/]*)$" "g++\\1" cxx "${cxx}")
  set(CMAKE_CXX_COMPILER "${cxx}")
  enable_language(CXX)
  set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "-O2 -g")
  set(CMAKE_CXX_STANDARD 17)
  set(CMAKE_CXX_EXTENSIONS OFF)

  file(GLOB msdfgen_src ${QGE_MSDFGEN}/core/*.cpp)
  add_library(msdfgen STATIC ${msdfgen_src})
  target_include_directories(msdfgen SYSTEM PUBLIC ${QGE_MSDFGEN})
  target_compile_definitions(msdfgen PUBLIC MSDFGEN_PUBLIC=)
  target_compile_options(msdfgen PRIVATE -w -fno-sanitize=all)

  add_executable(cook tools/cook/main.cpp tools/cook/font.cpp tools/cook/image.cpp tools/cook/sound.cpp src/base/base.c src/assets/blob.c)
  add_executable(cook_font EXCLUDE_FROM_ALL tools/cook/check/cook_font.cpp tools/cook/font.cpp src/base/base.c)   # makes tests/corpus/font_fuzz
  foreach(tool cook cook_font)
    target_include_directories(${tool} PRIVATE src)
    target_include_directories(${tool} SYSTEM PRIVATE third_party)
    target_link_libraries(${tool} PRIVATE msdfgen)
    target_compile_options(${tool} PRIVATE -fno-sanitize=all)
    target_link_options(${tool} PRIVATE -fno-sanitize=all)
  endforeach()

  file(GLOB_RECURSE asset_src CONFIGURE_DEPENDS assets/* game/*.lua)
  set(cooked ${CMAKE_BINARY_DIR}/assets/cooked.stamp)
  add_custom_command(OUTPUT ${cooked} DEPENDS cook ${asset_src} VERBATIM
    COMMAND cook ${CMAKE_SOURCE_DIR}/assets ${CMAKE_BINARY_DIR}/assets ${CMAKE_SOURCE_DIR}/game
    COMMAND ${CMAKE_COMMAND} -E touch ${cooked})
  add_custom_target(assets ALL DEPENDS ${cooked})
  add_dependencies(engine_tests assets)
  target_include_directories(engine_tests SYSTEM PRIVATE third_party/stb)
  target_compile_definitions(engine_tests PRIVATE "QGE_TEST_FONT=\"${CMAKE_BINARY_DIR}/assets/fonts/noto-sans.blob\"" "QGE_SOURCE=\"${CMAKE_SOURCE_DIR}\"")

  if(NOT QGE_SANITIZE)   # ./check text
    add_executable(font_check tools/cook/check/font_check.cpp)
    target_include_directories(font_check SYSTEM PRIVATE third_party)
    target_link_libraries(font_check PRIVATE qge_engine)
  endif()
endif()

if(QGE_FUZZ)
  foreach(source ${fuzz_src})
    get_filename_component(name ${source} NAME_WE)
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE qge_engine)
    target_link_options(${name} PRIVATE -fsanitize=fuzzer)
  endforeach()
endif()
