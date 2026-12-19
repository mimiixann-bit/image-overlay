cmake_minimum_required(VERSION 3.21)
if(CMAKE_SYSTEM_NAME STREQUAL "iOS" OR IOS)
    execute_process(
        COMMAND xcrun --sdk iphoneos --show-sdk-path
        OUTPUT_VARIABLE IOS_SDKROOT
        OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE IOS_SDKROOT_RESULT
    )
    if (NOT "${IOS_SDKROOT_RESULT}" STREQUAL "0" OR IOS_SDKROOT STREQUAL "")
        message(FATAL_ERROR "Unable to locate the iPhoneOS SDK using xcrun.")
    endif()
    set(CMAKE_OSX_SYSROOT "${IOS_SDKROOT}" CACHE STRING "" FORCE)
    set(CMAKE_APPLE_ARCH_SYSROOTS "${IOS_SDKROOT}" CACHE STRING "" FORCE)
    set(HAS_NULLPTR_WARNING FALSE CACHE BOOL "" FORCE)
endif()
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if (CMAKE_SYSTEM_NAME STREQUAL "iOS" OR GEODE_TARGET_PLATFORM STREQUAL "iOS")
    set(CMAKE_OSX_ARCHITECTURES "arm64")
else()
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64")
endif()
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_DISABLE_PRECOMPILE_HEADERS ON)
project(ImageOverlay VERSION 1.0.0)
file(GLOB SOURCES src/*.cpp)
if (MSVC)
    set_source_files_properties(src/ImageOverlay.cpp PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
endif()
add_library(${PROJECT_NAME} SHARED ${SOURCES})
set_target_properties(${PROJECT_NAME} PROPERTIES UNITY_BUILD OFF)
if (DEFINED ENV{CMAKE_PREFIX_PATH})
    file(TO_CMAKE_PATH "$ENV{CMAKE_PREFIX_PATH}" FFMPEG_ENV_PREFIX_PATHS)
    list(APPEND CMAKE_PREFIX_PATH ${FFMPEG_ENV_PREFIX_PATHS})
endif()
foreach(FFMPEG_PREFIX IN LISTS CMAKE_PREFIX_PATH)
    list(PREPEND CMAKE_MODULE_PATH "${FFMPEG_PREFIX}/share/ffmpeg")
endforeach()
if (CMAKE_CROSSCOMPILING)
    foreach(FFMPEG_FIND_MODE INCLUDE LIBRARY)
        if (DEFINED CMAKE_FIND_ROOT_PATH_MODE_${FFMPEG_FIND_MODE})
            set(_FFMPEG_SAVED_FIND_ROOT_PATH_MODE_${FFMPEG_FIND_MODE}
                "${CMAKE_FIND_ROOT_PATH_MODE_${FFMPEG_FIND_MODE}}")
            set(_FFMPEG_HAD_FIND_ROOT_PATH_MODE_${FFMPEG_FIND_MODE} TRUE)
        endif()
        set(CMAKE_FIND_ROOT_PATH_MODE_${FFMPEG_FIND_MODE} BOTH)
    endforeach()
endif()
find_package(FFMPEG REQUIRED)
if (CMAKE_CROSSCOMPILING)
    foreach(FFMPEG_FIND_MODE INCLUDE LIBRARY)
        if (_FFMPEG_HAD_FIND_ROOT_PATH_MODE_${FFMPEG_FIND_MODE})
            set(CMAKE_FIND_ROOT_PATH_MODE_${FFMPEG_FIND_MODE}
                "${_FFMPEG_SAVED_FIND_ROOT_PATH_MODE_${FFMPEG_FIND_MODE}}")
        else()
            unset(CMAKE_FIND_ROOT_PATH_MODE_${FFMPEG_FIND_MODE})
        endif()
    endforeach()
endif()
target_include_directories(${PROJECT_NAME} PRIVATE ${FFMPEG_INCLUDE_DIRS})
target_link_directories(${PROJECT_NAME} PRIVATE ${FFMPEG_LIBRARY_DIRS})
target_link_libraries(${PROJECT_NAME} ${FFMPEG_LIBRARIES})
if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "Unable to find Geode SDK! Set GEODE_SDK env var.")
endif()
add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)
if (CMAKE_SYSTEM_NAME STREQUAL "iOS" OR IOS)
    target_precompile_headers(GeodeBindings PRIVATE "<Geode/Bindings.hpp>")
endif()
setup_geode_mod(${PROJECT_NAME})

if (WIN32 AND VCPKG_INSTALLED_DIR AND VCPKG_TARGET_TRIPLET)
    set(FFMPEG_RUNTIME_DIR "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/bin")
    file(GLOB FFMPEG_RUNTIME_DLLS
        "${FFMPEG_RUNTIME_DIR}/avcodec-*.dll"
        "${FFMPEG_RUNTIME_DIR}/avformat-*.dll"
        "${FFMPEG_RUNTIME_DIR}/avutil-*.dll"
        "${FFMPEG_RUNTIME_DIR}/swscale-*.dll"
    )
    if (FFMPEG_RUNTIME_DLLS)
        find_program(POWERSHELL_EXECUTABLE powershell.exe REQUIRED)
        file(READ "${CMAKE_CURRENT_SOURCE_DIR}/mod.json" MOD_JSON)
        string(JSON MOD_ID GET "${MOD_JSON}" id)
        add_custom_target(${PROJECT_NAME}_BUNDLE_FFMPEG ALL
            COMMAND "${POWERSHELL_EXECUTABLE}" -NoProfile -ExecutionPolicy Bypass
                -File "${CMAKE_CURRENT_SOURCE_DIR}/scripts/bundle_ffmpeg.ps1"
                -Package "${CMAKE_CURRENT_BINARY_DIR}/${MOD_ID}.geode"
                -FfmpegBin "${FFMPEG_RUNTIME_DIR}"
            DEPENDS ${PROJECT_NAME}_PACKAGE ${FFMPEG_RUNTIME_DLLS}
            VERBATIM
        )
    endif()
endif()
