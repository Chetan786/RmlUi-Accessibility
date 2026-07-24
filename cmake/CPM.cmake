include_guard(GLOBAL)

# Keep the package manager itself outside the source tree. The hash makes the
# bootstrap reproducible and prevents executing a modified download.
set(_rmlui_accessibility_cpm_version "0.40.2")
set(_rmlui_accessibility_cpm_sha256 "c8cdc32c03816538ce22781ed72964dc864b2a34a310d3b7104812a5ca2d835d")
set(_rmlui_accessibility_cpm_file "${CMAKE_BINARY_DIR}/_deps/cpm-${_rmlui_accessibility_cpm_version}.cmake")
set(_rmlui_accessibility_download_cpm TRUE)

if(EXISTS "${_rmlui_accessibility_cpm_file}")
    file(SHA256 "${_rmlui_accessibility_cpm_file}" _rmlui_accessibility_cpm_actual_sha256)
    if(_rmlui_accessibility_cpm_actual_sha256 STREQUAL _rmlui_accessibility_cpm_sha256)
        set(_rmlui_accessibility_download_cpm FALSE)
    endif()
endif()

if(_rmlui_accessibility_download_cpm)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/_deps")
    file(REMOVE "${_rmlui_accessibility_cpm_file}")
    file(
        DOWNLOAD
        "https://github.com/cpm-cmake/CPM.cmake/releases/download/v${_rmlui_accessibility_cpm_version}/CPM.cmake"
        "${_rmlui_accessibility_cpm_file}"
        EXPECTED_HASH "SHA256=${_rmlui_accessibility_cpm_sha256}"
        TLS_VERIFY ON
        STATUS _rmlui_accessibility_cpm_download_status
    )

    list(GET _rmlui_accessibility_cpm_download_status 0 _rmlui_accessibility_cpm_download_code)
    list(GET _rmlui_accessibility_cpm_download_status 1 _rmlui_accessibility_cpm_download_message)
    if(NOT _rmlui_accessibility_cpm_download_code EQUAL 0)
        file(REMOVE "${_rmlui_accessibility_cpm_file}")
        message(FATAL_ERROR "Could not download CPM.cmake: ${_rmlui_accessibility_cpm_download_message}")
    endif()
endif()

include("${_rmlui_accessibility_cpm_file}")

unset(_rmlui_accessibility_cpm_actual_sha256)
unset(_rmlui_accessibility_cpm_download_code)
unset(_rmlui_accessibility_cpm_download_message)
unset(_rmlui_accessibility_cpm_download_status)
unset(_rmlui_accessibility_cpm_file)
unset(_rmlui_accessibility_cpm_sha256)
unset(_rmlui_accessibility_cpm_version)
unset(_rmlui_accessibility_download_cpm)
