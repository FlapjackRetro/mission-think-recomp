cmake_minimum_required(VERSION 3.26)
project(MissionThinkRecomp LANGUAGES C RC)

if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "Configure with Visual Studio and -A Win32")
endif()
set(CMAKE_C_STANDARD 17)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
find_package(Git REQUIRED)
set(PCRECOMP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../pcrecomp" CACHE PATH "Pinned pcrecomp checkout")
set(DISC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../think-cd" CACHE PATH "Original Windows CD directory")
get_filename_component(PCRECOMP_DIR "${PCRECOMP_DIR}" ABSOLUTE)
get_filename_component(DISC_DIR "${DISC_DIR}" ABSOLUTE)
set(retail "${DISC_DIR}/SSMWIN32.EXE")
set(rt "${PCRECOMP_DIR}/runtime")
set(gen "${CMAKE_CURRENT_BINARY_DIR}/gen")
set(run "${CMAKE_CURRENT_BINARY_DIR}/run")
set(pin d1790149efe5e0608374c0e65b78893d0f26d6cc)

# Recheck the inputs on incremental builds, including after switching checkout revisions.
add_custom_target(check_inputs
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/lift.py"
            check "${retail}" "${PCRECOMP_DIR}" "${pin}" "${GIT_EXECUTABLE}"
    VERBATIM)
set(chunks)
foreach(i RANGE 0 7)
    list(APPEND chunks "${gen}/recomp_000${i}.c")
endforeach()
add_custom_command(OUTPUT "${gen}/ready"
    BYPRODUCTS ${chunks} "${gen}/recomp_dispatch.c" "${gen}/recomp_funcs.h"
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/lift.py"
            generate "${retail}" "${PCRECOMP_DIR}" "${gen}"
    COMMAND "${CMAKE_COMMAND}" -E touch "${gen}/ready"
    DEPENDS "${retail}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/lift.py" "${CMAKE_CURRENT_SOURCE_DIR}/CMakeLists.txt"
    VERBATIM)
add_custom_target(lift DEPENDS "${gen}/ready")
add_dependencies(lift check_inputs)

add_custom_command(OUTPUT "${gen}/mission_icon.rc" "${gen}/mission.ico"
    COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/extract_icon.py"
            "${retail}" "${gen}"
    DEPENDS "${retail}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/extract_icon.py"
    VERBATIM)
add_executable(thinkrecomp src/main.c src/window.c "${gen}/mission_icon.rc" ${chunks} "${gen}/recomp_dispatch.c"
    "${rt}/native32/native32.c" "${rt}/recomp32/image_loader.c" "${rt}/recomp32/recomp_trace.c")
add_dependencies(thinkrecomp lift)
target_include_directories(thinkrecomp PRIVATE "${gen}" "${rt}/native32" "${rt}/recomp32")
target_compile_definitions(thinkrecomp PRIVATE RECOMP_FLAT_MEMORY RECOMP_TRACE)
# The translator emits direct calls before their definitions.
set_source_files_properties(${chunks} PROPERTIES COMPILE_OPTIONS "/FIrecomp_funcs.h")
target_compile_options(thinkrecomp PRIVATE /bigobj /W1 /MP)
# Leave the original image base free. The guest runs on its own large worker stack.
target_link_options(thinkrecomp PRIVATE /BASE:0x60000000 /DYNAMICBASE:NO /STACK:262144 /LARGEADDRESSAWARE)
target_link_libraries(thinkrecomp PRIVATE kernel32 user32 gdi32 advapi32 shell32 ole32 winmm dbghelp comctl32)
set_target_properties(thinkrecomp PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${run}/$<CONFIG>")
add_custom_target(stage ALL
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${retail}" "${DISC_DIR}/SMACKW32.DLL"
            "${DISC_DIR}/LICENSE.TXT"
            "${CMAKE_CURRENT_SOURCE_DIR}/config/SSMWINCD.INI"
            "${CMAKE_CURRENT_SOURCE_DIR}/config/tlc.ini" "$<TARGET_FILE_DIR:thinkrecomp>"
    COMMAND "${CMAKE_COMMAND}" "-DSOURCE=${DISC_DIR}/MISSION.DAT"
            "-DDESTINATION=$<TARGET_FILE_DIR:thinkrecomp>/MISSION.DAT"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/seed_mission_data.cmake"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory_if_different "${DISC_DIR}/DATA" "$<TARGET_FILE_DIR:thinkrecomp>/DATA"
    DEPENDS thinkrecomp VERBATIM)

enable_testing()
add_test(NAME translated_startup
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_startup.py"
            "$<TARGET_FILE:thinkrecomp>")
