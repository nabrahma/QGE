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
# The runtimes are linked in: the program needs nothing but the system (PRD section 12). AddressSanitizer accepts neither.
if(QGE_SANITIZE)
  set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreadedDLL)
else()
  set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)
  if(NOT WIN32)
    add_link_options(-static-libgcc $<$<LINK_LANGUAGE:CXX>:-static-libstdc++>)
  endif()
endif()
if(WIN32)
  add_link_options(LINKER:/Brepro LINKER:/PDBALTPATH:%_PDB%)   # neither a time nor a folder of this PC in the file: the same code gives the same program
endif()

add_compile_options(
  -ffp-contract=off                          # PRD R1: the same floats from every compiler
  -Wall -Wextra -Wshadow $<$<COMPILE_LANGUAGE:C>:-Wstrict-prototypes> -Wvla -Werror
  -Wframe-larger-than=800000                 # a stack on Windows is 1 MB, here it is 8: what overflows there must not pass here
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

# A file that goes away changes no time. So what is made of many files also depends on a list of them, which is written when it changes.
function(keep_list file)
  list(JOIN ARGN "\n" text)
  set(before)
  if(EXISTS ${file})
    file(READ ${file} before)
  endif()
  if(NOT "${before}" STREQUAL "${text}\n")
    file(WRITE ${file} "${text}\n")
  endif()
endfunction()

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

file(GLOB cross_test_src CONFIGURE_DEPENDS tests/*_test.c)   # tests of several modules together
add_executable(engine_tests tests/main.c ${test_src} ${cross_test_src})
target_link_libraries(engine_tests PRIVATE qge_engine)
add_library(fake_steam SHARED tests/fake_steam.c)            # what src/ship/steam.c talks to in its test
add_dependencies(engine_tests fake_steam)
target_compile_definitions(engine_tests PRIVATE "QGE_FAKE_STEAM=\"$<TARGET_FILE:fake_steam>\"")
target_compile_definitions(engine_tests PRIVATE "QGE_BUILD=\"${CMAKE_BINARY_DIR}\"")   # where tests find shaders and leave images
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/images ${CMAKE_BINARY_DIR}/reload ${CMAKE_BINARY_DIR}/app_test)

add_executable(shots tests/shots.c)   # pictures of the game for people, ./check slice
target_link_libraries(shots PRIVATE qge_engine)
add_executable(room_shots tests/room_shots.c)   # pictures of src/draw3d in a test room, for people
target_link_libraries(room_shots PRIVATE qge_engine)
target_compile_definitions(room_shots PRIVATE "QGE_BUILD=\"${CMAKE_BINARY_DIR}\"")

add_executable(editor_shots tests/editor_shots.c)   # the same for the editor: editor_shots <folder>
target_link_libraries(editor_shots PRIVATE qge_engine)

add_executable(ship_shots tests/ship_shots.c)   # the pause screen of a finished game: ship_shots <game> <folder>
target_link_libraries(ship_shots PRIVATE qge_engine)

# What the editor finds next to the program: the help, and what new projects start from. The template "desk" is the game itself.
file(GLOB_RECURSE editor_files CONFIGURE_DEPENDS api/*.lua kit/* parts/*.lua templates/* game/*.lua game/*.doc licences.txt)
add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/editor_files.stamp DEPENDS ${editor_files} VERBATIM
  COMMAND ${CMAKE_COMMAND} -E rm -rf ${CMAKE_BINARY_DIR}/api ${CMAKE_BINARY_DIR}/kit ${CMAKE_BINARY_DIR}/parts ${CMAKE_BINARY_DIR}/templates
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/api ${CMAKE_BINARY_DIR}/api
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/kit ${CMAKE_BINARY_DIR}/kit
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/parts ${CMAKE_BINARY_DIR}/parts
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/templates ${CMAKE_BINARY_DIR}/templates
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/game ${CMAKE_BINARY_DIR}/templates/desk
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_SOURCE_DIR}/licences.txt ${CMAKE_BINARY_DIR}/licences.txt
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
else()
  message(STATUS "no glslc: the program will have no shaders inside and cannot draw")
endif()

# The cook tool, the only C++ (PRD section 2). It is part of the program, as `qge cook`. The build uses it by itself, as `cook`,
# so a change of the engine cooks nothing again. It is always optimised and never sanitised, so the builds that ./check makes only
# to run the tests once more pass the one that is there already in QGE_COOK. They have no program of their own.
if(QGE_COOK)
  add_executable(cook IMPORTED)
  set_target_properties(cook PROPERTIES IMPORTED_LOCATION ${QGE_COOK})
else()
if(NOT QGE_MSDFGEN)
  message(FATAL_ERROR "Run ./check fast instead of cmake: it downloads what QGE needs and says where it is")
endif()
string(REGEX REPLACE "clang([^/]*)$" "clang++\\1" cxx "${CMAKE_C_COMPILER}")
string(REGEX REPLACE "gcc([^/]*)$" "g++\\1" cxx "${cxx}")
set(CMAKE_CXX_COMPILER "${cxx}")
enable_language(CXX)
set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "-O2 -g")
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_EXTENSIONS OFF)
find_package(Threads REQUIRED)

file(GLOB msdfgen_src ${QGE_MSDFGEN}/core/*.cpp)
add_library(msdfgen STATIC ${msdfgen_src})
target_include_directories(msdfgen SYSTEM PUBLIC ${QGE_MSDFGEN})
target_compile_definitions(msdfgen PUBLIC MSDFGEN_PUBLIC=)
target_compile_options(msdfgen PRIVATE -w -fno-sanitize=all)

file(GLOB cooker_src CONFIGURE_DEPENDS tools/cook/*.cpp)
list(REMOVE_ITEM cooker_src ${CMAKE_SOURCE_DIR}/tools/cook/tool.cpp)
add_library(cookers STATIC ${cooker_src})   # calls a few functions of the engine: base, blob_valid, pack
target_include_directories(cookers PUBLIC src)
target_include_directories(cookers SYSTEM PUBLIC third_party)
target_compile_options(cookers PRIVATE -fno-sanitize=all -fwrapv)   # -fwrapv: stb_image counts on it when a file is damaged
target_link_libraries(cookers PUBLIC msdfgen Threads::Threads)

set(engine_parts src/text/letters.c src/base/base.c src/base/qoa.c src/assets/blob.c src/assets/model.c src/platform/pack.c)
add_executable(cook tools/cook/tool.cpp ${engine_parts})
add_executable(cook_font EXCLUDE_FROM_ALL tools/cook/check/cook_font.cpp ${engine_parts})   # makes tests/corpus/text_font_fuzz
foreach(tool cook cook_font)
  target_link_libraries(${tool} PRIVATE cookers)
  target_compile_options(${tool} PRIVATE -fno-sanitize=all)
  target_link_options(${tool} PRIVATE -fno-sanitize=all)
endforeach()
endif()

file(GLOB_RECURSE asset_src CONFIGURE_DEPENDS assets/*)
set(cooked ${CMAKE_BINARY_DIR}/assets/cooked.txt)   # written only when a blob changed, and then ninja goes on with the pack
keep_list(${CMAKE_BINARY_DIR}/assets.list ${asset_src})
add_custom_command(OUTPUT ${cooked} DEPENDS cook ${QGE_COOK} ${asset_src} ${CMAKE_BINARY_DIR}/assets.list VERBATIM
  COMMAND cook ${CMAKE_SOURCE_DIR}/assets ${CMAKE_BINARY_DIR}/assets)
add_custom_target(assets ALL DEPENDS ${cooked})
add_dependencies(engine_tests assets)
target_include_directories(engine_tests SYSTEM PRIVATE third_party/stb)
target_compile_definitions(engine_tests PRIVATE "QGE_TEST_FONT=\"${CMAKE_BINARY_DIR}/assets/fonts/noto-sans.blob\"" "QGE_SOURCE=\"${CMAKE_SOURCE_DIR}\"")

if(NOT QGE_COOK)
if(NOT QGE_SANITIZE)   # ./check text
  add_executable(font_check tools/cook/check/font_check.cpp)
  target_include_directories(font_check SYSTEM PRIVATE third_party)
  target_link_libraries(font_check PRIVATE qge_engine)
endif()

# The program: linked to bare/qge, then written to qge with its files behind it (src/platform/pack.h). Files next to the
# program win over those inside, so during development a changed shader or font is seen at once.
add_executable(bare_qge src/main.c)
target_link_libraries(bare_qge PRIVATE qge_engine cookers)
set_target_properties(bare_qge PROPERTIES OUTPUT_NAME qge RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bare)
if(WIN32)
  target_sources(bare_qge PRIVATE tools/cook/qge.manifest)
  target_sources(cook PRIVATE tools/cook/qge.manifest)
endif()
file(GLOB_RECURSE packed_src CONFIGURE_DEPENDS templates/* parts/* game/* api/* kit/* licences.txt assets/letters/cjk.ttc)
set(packed "assets=${CMAKE_BINARY_DIR}/assets*.blob")   # cook takes away the blobs that have no source any more
foreach(file ${packed_src} ${shaders})   # <name in the pack>=<file>, and only what has a source today: old shaders stay in the build folder
  file(RELATIVE_PATH name ${CMAKE_SOURCE_DIR} ${file})
  string(REGEX REPLACE "^game/" "templates/desk/" name ${name})
  if(file IN_LIST shaders)
    file(RELATIVE_PATH name ${CMAKE_BINARY_DIR} ${file})
  endif()
  if(NOT name MATCHES "/(test_[^/]*$|\\.|export/)")     # nor what playing and exporting left in these folders
    list(APPEND packed "${name}=${file}")
  endif()
endforeach()
keep_list(${CMAKE_BINARY_DIR}/pack.list ${packed})
set(pack ${CMAKE_BINARY_DIR}/qge.pack)
set(program ${CMAKE_BINARY_DIR}/qge${CMAKE_EXECUTABLE_SUFFIX})
# Squeezing takes seconds, so it waits for a change of the files or of the code that packs, and not for every change of `cook`.
add_custom_command(OUTPUT ${pack} DEPENDS src/platform/pack.c src/platform/pack.h tools/cook/pack.cpp ${CMAKE_BINARY_DIR}/pack.list ${shaders} ${cooked} ${packed_src} VERBATIM
  COMMAND cook pack ${pack} ${CMAKE_BINARY_DIR}/pack.list)
set(bare $<TARGET_FILE:bare_qge>)
if(NOT WIN32 AND NOT QGE_SANITIZE)     # Windows keeps what a debugger needs in qge.pdb, here it is most of the file; bare/qge keeps it
  set(strip COMMAND ${CMAKE_STRIP} --strip-debug -o ${CMAKE_BINARY_DIR}/bare/small ${bare})
  set(bare ${CMAKE_BINARY_DIR}/bare/small)
endif()
add_custom_command(OUTPUT ${program} DEPENDS cook bare_qge ${pack} VERBATIM ${strip} COMMAND cook join ${bare} ${pack} ${program})
add_custom_target(one_file ALL DEPENDS ${program})
endif()

if(fuzz_src)
  add_library(fuzz_sources OBJECT ${fuzz_src})   # not linked: only so that every compiler sees them, also where there is no libFuzzer
  target_link_libraries(fuzz_sources PRIVATE qge_engine)
  target_compile_definitions(fuzz_sources PRIVATE "QGE_SOURCE=\"${CMAKE_SOURCE_DIR}\"")
endif()
if(QGE_FUZZ)
  foreach(source ${fuzz_src})
    string(REGEX REPLACE "^.*/([^/]+)/([^/]+)\\.c$" "\\1_\\2" name ${source})   # src/text/font_fuzz.c is text_font_fuzz: two modules may read one format
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE qge_engine)
    target_compile_definitions(${name} PRIVATE "QGE_SOURCE=\"${CMAKE_SOURCE_DIR}\"")
    target_link_options(${name} PRIVATE -fsanitize=fuzzer)
    add_dependencies(${name} editor_files assets)          # agent_scan_fuzz compares with api/ and the names of the sounds
  endforeach()
endif()
