cmake_minimum_required(VERSION 3.20)

# The Nintendo Switch build is opt-in: -DCMAKE_TOOLCHAIN_FILE=
# cmake/switch-toolchain.cmake (docs/SWITCH_BUILD.md). Its SDK is checked
# here, before project() reads that file, so a missing tool is reported by
# name and not by the errors CMake raises after a toolchain file has failed.
if(CMAKE_TOOLCHAIN_FILE MATCHES "switch-toolchain[.]cmake$")
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/switch-sdk.cmake)
    nfsu_switch_sdk_locate(NFSU_SWITCH_SDK_PROBLEM)
    if(NOT NFSU_SWITCH_SDK_PROBLEM STREQUAL "")
        message(FATAL_ERROR "${NFSU_SWITCH_SDK_PROBLEM}")
    endif()
endif()

project(nfsu_host LANGUAGES CXX)

# One arithmetic policy before any target or subdirectory (issue #175).
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/floating_point.cmake)

set(NFSU_BUILD_TESTS OFF)

# Host-only offline shader data correction; never linked into a target.
if(NINTENDO_SWITCH OR NFSU_BUILD_TESTS)
    find_package(Python3 3.8 REQUIRED COMPONENTS Interpreter)
endif()

function(nfsu_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

# The car path - the parsers, the stock assembly, the texture decode, the
# CPU reference renderer and the stock-car frame built from them - is
# declared in one file that both configures read, so the Switch build
# compiles those libraries from the same source lists and with the same
# options as the desktop build. cmake/car_libraries.cmake says which they
# are and why each is there.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/car_libraries.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/draw_libraries.cmake)
# The zone decoder and the race route (issue #61), for both configures.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/race_libraries.cmake)
# The section streamer (issue #157), for both configures.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/residency_libraries.cmake)
# The retail asset manifest, its check and the console's file system (issue
# #47), for both configures; it links nfsu_sha256 from cmake/car_libraries.cmake.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/asset_libraries.cmake)
# The vehicle model of issue #58, for both configures as well; it links
# nfsu_sha256 from cmake/car_libraries.cmake, so it is included after it.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/vehicle_libraries.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/car_contact_libraries.cmake)
# The driving controls and the chase camera of issue #59, for both configures;
# they link nfsu_input and nfsu_render from cmake/car_libraries.cmake and
# nfsu_vehicle from the file above, so they are included after both.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/drive_libraries.cmake)
# The vehicle on the track (issue #60) and the track contact queries it
# steps on (issue #158), for both configures; it links the draw, race and
# vehicle libraries above, so it is included after them.
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/vehicle_track_libraries.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/race_session_libraries.cmake)

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/track_slice_libraries.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/race_run_libraries.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/audio_libraries.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/frontend_libraries.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/intro_movie_libraries.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/lan_libraries.cmake)

# Standalone data converters link to the PC reference library set.
foreach(unit IN ITEMS arg_path track_render track_budget track_probe platform
        platform_fakes platform_desktop path_follow)
    add_library(nfsu_${unit} STATIC src/${unit}.cpp)
    target_include_directories(nfsu_${unit} PUBLIC include ${CMAKE_CURRENT_BINARY_DIR}/generated)
    target_compile_features(nfsu_${unit} PUBLIC cxx_std_17)
    add_dependencies(nfsu_${unit} nfsu_shader_manifest)
endforeach()
if(WIN32)
    set(window win32)
else()
    set(window none)
endif()
add_library(nfsu_inspect_window STATIC src/inspect_window_common.cpp src/inspect_window_${window}.cpp)
target_link_libraries(nfsu_inspect_window PUBLIC nfsu_inspect)

# Opt in explicitly so the SD builder only builds its converter libraries.
if(NFSU_RETAIL_ROOT)
    enable_testing()
    add_executable(nfsu_traffic_start tests/traffic_start_retail_tests.cpp)
    target_link_libraries(nfsu_traffic_start PRIVATE nfsu_race_run nfsu_frontend
        nfsu_posix_file_system nfsu_arg_path nfsu_platform)
    nfsu_enable_warnings(nfsu_traffic_start)
    foreach(mode before after)
        add_test(NAME nfsu_retail_manifest_${mode}
            COMMAND ${CMAKE_COMMAND} -DMODE=${mode} "-DROOT=${NFSU_RETAIL_ROOT}"
                "-DMANIFEST=${CMAKE_CURRENT_BINARY_DIR}/traffic-manifest.txt"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/retail_manifest.cmake)
    endforeach()
    set_tests_properties(nfsu_retail_manifest_before PROPERTIES FIXTURES_SETUP retail LABELS retail)
    set_tests_properties(nfsu_retail_manifest_after PROPERTIES FIXTURES_CLEANUP retail LABELS retail)
    function(traffic_start event mode round)
        set(name nfsu_traffic_${event}_${mode}_${round})
        add_test(NAME ${name} COMMAND nfsu_traffic_start "${NFSU_RETAIL_ROOT}" ${event} ${mode} ${round})
        set_tests_properties(${name} PROPERTIES LABELS retail FIXTURES_REQUIRED retail TIMEOUT 1800)
    endfunction()
    foreach(event 5 12 11 29 70 78)
        traffic_start(${event} reference-start 0)
    endforeach()
    foreach(event 5 9 80)
        traffic_start(${event} retry 0)
    endforeach()
    traffic_start(78 clock-start 0)
    traffic_start(9 retry 1)
    traffic_start(70 fallback-start 0)
    traffic_start(80 fallback-start 1)
    traffic_start(98 fallback-start 0)
    traffic_start(12 ordinary-start 0)
    traffic_start(14 ordinary-start 1)
endif()

# Run the handheld start path against an unpacked SD build. The regular
# converter needs neither the ARM bridge nor any prepared SD files.
if(NFSU_3DS_ROMFS AND NFSU_3DS_WORLDS)
    enable_testing()
    set(handheld "${CMAKE_CURRENT_SOURCE_DIR}/..")
    file(STRINGS "${handheld}/sources.txt" gameplay REGEX "^(bridge46|core/src)/")
    list(FILTER gameplay EXCLUDE REGEX "/(career[^/]*|frontend[^/]*|intro_movie|intro_player|movie_audio|screen_text|render|draw_commands|race_hud|race_lap_hud[^/]*|race_minimap_hud|minimap|drift_hud_animation|[^/]*audio)\\.cpp$")
    # Sources above the CMake root would put the absolute checkout path
    # into object names. Keep one local translation unit per handheld file.
    add_executable(nfsu_3ds_drag_countdown)
    foreach(unit IN ITEMS tests50/drag_countdown.cpp core/src/remote_engine_audio.cpp ${gameplay})
        set(wrapper "${CMAKE_CURRENT_BINARY_DIR}/handheld/${unit}")
        file(GENERATE OUTPUT "${wrapper}" CONTENT "#include \"${unit}\"\n")
        target_sources(nfsu_3ds_drag_countdown PRIVATE "${wrapper}")
    endforeach()
    target_compile_features(nfsu_3ds_drag_countdown PRIVATE cxx_std_20)
    if(MSVC)
        target_compile_options(nfsu_3ds_drag_countdown PRIVATE /Zc:char8_t-)
    else()
        target_compile_options(nfsu_3ds_drag_countdown PRIVATE -fno-char8_t)
    endif()
    target_include_directories(nfsu_3ds_drag_countdown BEFORE PRIVATE
        "${handheld}" "${handheld}/port" "${handheld}/core/include" "${handheld}/core/src")
    target_link_libraries(nfsu_3ds_drag_countdown PRIVATE nfsu_draw_commands)
    if(MINGW)
        target_link_options(nfsu_3ds_drag_countdown PRIVATE -Wl,--stack,16777216)
    endif()
    add_test(NAME nfsu_3ds_traffic_clock
        COMMAND nfsu_3ds_drag_countdown "${NFSU_3DS_ROMFS}" "${NFSU_3DS_WORLDS}" clock)
    add_test(NAME nfsu_3ds_traffic_release
        COMMAND nfsu_3ds_drag_countdown "${NFSU_3DS_ROMFS}" "${NFSU_3DS_WORLDS}" release)
    add_test(NAME nfsu_3ds_traffic_recovery
        COMMAND nfsu_3ds_drag_countdown "${NFSU_3DS_ROMFS}" "${NFSU_3DS_WORLDS}" recovery)
    add_test(NAME nfsu_3ds_drag_countdown
        COMMAND nfsu_3ds_drag_countdown "${NFSU_3DS_ROMFS}" "${NFSU_3DS_WORLDS}")
endif()
