cmake_minimum_required(VERSION 3.15)
project(iMacAirPlay VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

# macOS specific settings - Set to 12.0 for Monterey compatibility
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version" FORCE)

# Find required packages
find_package(PkgConfig REQUIRED)

# OpenSSL
find_package(OpenSSL 3.0 REQUIRED)
message(STATUS "OpenSSL version: ${OPENSSL_VERSION}")
message(STATUS "OpenSSL include: ${OPENSSL_INCLUDE_DIR}")

# GStreamer
pkg_check_modules(GSTREAMER REQUIRED gstreamer-1.0>=1.16)
pkg_check_modules(GSTREAMER_APP REQUIRED gstreamer-app-1.0)
pkg_check_modules(GSTREAMER_VIDEO REQUIRED gstreamer-video-1.0)
pkg_check_modules(GSTREAMER_AUDIO REQUIRED gstreamer-audio-1.0)

# libplist
pkg_check_modules(PLIST REQUIRED libplist-2.0)

# DNS-SD (Bonjour) - part of macOS
find_library(DNSSD_LIBRARY dns_sd)
if(NOT DNSSD_LIBRARY)
    # On macOS, dns_sd is part of the system
    if(APPLE)
        set(DNSSD_LIBRARY "")
    else()
        message(FATAL_ERROR "dns_sd library not found")
    endif()
endif()

# Source files
set(LIB_SOURCES
    src/lib/airplay_server.cpp
    src/lib/mdns_service.cpp
    src/lib/raop_server.cpp
    src/lib/mirror_server.cpp
    src/lib/crypto.cpp
    src/lib/fairplay.cpp
    src/lib/video_decoder.cpp
    src/lib/audio_decoder.cpp
    src/lib/mic_streamer.cpp
    src/lib/recorder.cpp
    src/lib/quality_manager.cpp
    src/lib/rtsp_server.cpp
    src/lib/http_parser.cpp
)

set(LIB_HEADERS
    src/lib/airplay_server.h
    src/lib/mdns_service.h
    src/lib/raop_server.h
    src/lib/mirror_server.h
    src/lib/crypto.h
    src/lib/fairplay.h
    src/lib/video_decoder.h
    src/lib/audio_decoder.h
    src/lib/mic_streamer.h
    src/lib/recorder.h
    src/lib/quality_manager.h
    src/lib/rtsp_server.h
    src/lib/http_parser.h
)

# Create static library
add_library(imac_airplay_core STATIC ${LIB_SOURCES} ${LIB_HEADERS})

target_include_directories(imac_airplay_core PUBLIC
    ${CMAKE_SOURCE_DIR}/src/lib
    ${OPENSSL_INCLUDE_DIR}
    ${GSTREAMER_INCLUDE_DIRS}
    ${GSTREAMER_APP_INCLUDE_DIRS}
    ${GSTREAMER_VIDEO_INCLUDE_DIRS}
    ${GSTREAMER_AUDIO_INCLUDE_DIRS}
    ${PLIST_INCLUDE_DIRS}
)

target_link_libraries(imac_airplay_core PUBLIC
    OpenSSL::SSL
    OpenSSL::Crypto
    ${GSTREAMER_LIBRARIES}
    ${GSTREAMER_APP_LIBRARIES}
    ${GSTREAMER_VIDEO_LIBRARIES}
    ${GSTREAMER_AUDIO_LIBRARIES}
    ${PLIST_LIBRARIES}
    ${DNSSD_LIBRARY}
)

# macOS frameworks
if(APPLE)
    target_link_libraries(imac_airplay_core PUBLIC
        "-framework CoreFoundation"
        "-framework CoreAudio"
        "-framework AudioToolbox"
        "-framework VideoToolbox"
        "-framework CoreMedia"
        "-framework CoreVideo"
    )
endif()

# Main executable (CLI version)
add_executable(imac-airplay src/main.cpp)
target_link_libraries(imac-airplay PRIVATE imac_airplay_core)

# Install targets
install(TARGETS imac-airplay RUNTIME DESTINATION bin)
install(TARGETS imac_airplay_core ARCHIVE DESTINATION lib)
install(FILES ${LIB_HEADERS} DESTINATION include/imac_airplay)

# Testing
enable_testing()
add_subdirectory(tests EXCLUDE_FROM_ALL)

message(STATUS "")
message(STATUS "iMac-AirPlay Configuration Summary")
message(STATUS "===================================")
message(STATUS "  Version:        ${PROJECT_VERSION}")
message(STATUS "  Install prefix: ${CMAKE_INSTALL_PREFIX}")
message(STATUS "  C++ Standard:   ${CMAKE_CXX_STANDARD}")
message(STATUS "  macOS Target:   ${CMAKE_OSX_DEPLOYMENT_TARGET}")
message(STATUS "")
