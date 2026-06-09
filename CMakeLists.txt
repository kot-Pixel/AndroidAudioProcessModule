cmake_minimum_required(VERSION 3.22.1)
project(AndroidAudioProcessModule VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)

# Install output: <project>/dist/
set(AUDIO3A_DIST_DIR "${CMAKE_CURRENT_LIST_DIR}/dist")
set(CMAKE_INSTALL_PREFIX "${AUDIO3A_DIST_DIR}" CACHE PATH "Install prefix" FORCE)

# ------------------------------------------------------------------ #
#  Paths
# ------------------------------------------------------------------ #
set(WEBRTC_APM_ROOT    ${CMAKE_CURRENT_LIST_DIR}/WebRtcApm)
set(WEBRTC_LIB_DIR     ${WEBRTC_APM_ROOT}/lib)
set(WEBRTC_INCLUDE_DIR ${WEBRTC_APM_ROOT}/include)

# ------------------------------------------------------------------ #
#  Imported: WebRTC APM static library
# ------------------------------------------------------------------ #
add_library(webrtc_apm STATIC IMPORTED)
set_target_properties(webrtc_apm PROPERTIES
    IMPORTED_LOCATION ${WEBRTC_LIB_DIR}/libwebrtc_audio_processing.a
)

# ------------------------------------------------------------------ #
#  Source list (shared between .so and .a)
# ------------------------------------------------------------------ #
set(LIB_SOURCES src/audio3a.cpp)

set(LIB_INCLUDES
    PUBLIC  ${CMAKE_CURRENT_LIST_DIR}/include
    PRIVATE ${WEBRTC_INCLUDE_DIR}
    PRIVATE ${WEBRTC_INCLUDE_DIR}/webrtc-audio-processing-2
)

# ------------------------------------------------------------------ #
#  audio3a_shared  →  libaudio3a.so
#  WebRTC APM is statically linked in; only log is a runtime dep.
# ------------------------------------------------------------------ #
add_library(audio3a_shared SHARED ${LIB_SOURCES})
set_target_properties(audio3a_shared PROPERTIES
    OUTPUT_NAME               audio3a
    C_VISIBILITY_PRESET       hidden
    CXX_VISIBILITY_PRESET     hidden
    VISIBILITY_INLINES_HIDDEN ON
    VERSION                   ${PROJECT_VERSION}
    SOVERSION                 1
)
target_include_directories(audio3a_shared ${LIB_INCLUDES})
target_link_libraries(audio3a_shared
    PRIVATE webrtc_apm
    PRIVATE log
)

# ------------------------------------------------------------------ #
#  audio3a_static  →  libaudio3a.a
#  Thin wrapper only; caller must also link libwebrtc_audio_processing.a and log.
# ------------------------------------------------------------------ #
add_library(audio3a_static STATIC ${LIB_SOURCES})
set_target_properties(audio3a_static PROPERTIES
    OUTPUT_NAME audio3a
)
target_include_directories(audio3a_static ${LIB_INCLUDES})

# ------------------------------------------------------------------ #
#  Install  →  dist/include + dist/lib + README
# ------------------------------------------------------------------ #
install(TARGETS audio3a_shared audio3a_static
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib
)
install(FILES include/audio3a.h
    DESTINATION include
)
install(FILES README.md
    DESTINATION .
)
install(FILES ${WEBRTC_LIB_DIR}/libwebrtc_audio_processing.a
    DESTINATION lib
)

# Convenience target: build + install to dist/
add_custom_target(dist
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR}
    COMMAND ${CMAKE_COMMAND} --install ${CMAKE_BINARY_DIR} --prefix ${AUDIO3A_DIST_DIR}
    COMMENT "Build and install to ${AUDIO3A_DIST_DIR}"
)
