include_guard(GLOBAL)

# Keep the package manager itself outside the source tree.  The hash makes the
# bootstrap reproducible and prevents executing a modified download.
set(_lege_cpm_version "0.40.2")
set(_lege_cpm_sha256 "c8cdc32c03816538ce22781ed72964dc864b2a34a310d3b7104812a5ca2d835d")
set(_lege_cpm_file "${CMAKE_BINARY_DIR}/_deps/cpm-${_lege_cpm_version}.cmake")
set(_lege_download_cpm TRUE)

if(EXISTS "${_lege_cpm_file}")
    file(SHA256 "${_lege_cpm_file}" _lege_cpm_actual_sha256)
    if(_lege_cpm_actual_sha256 STREQUAL _lege_cpm_sha256)
        set(_lege_download_cpm FALSE)
    endif()
endif()

if(_lege_download_cpm)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/_deps")
    file(REMOVE "${_lege_cpm_file}")
    file(
        DOWNLOAD
        "https://github.com/cpm-cmake/CPM.cmake/releases/download/v${_lege_cpm_version}/CPM.cmake"
        "${_lege_cpm_file}"
        EXPECTED_HASH "SHA256=${_lege_cpm_sha256}"
        TLS_VERIFY ON
        STATUS _lege_cpm_download_status
    )

    list(GET _lege_cpm_download_status 0 _lege_cpm_download_code)
    list(GET _lege_cpm_download_status 1 _lege_cpm_download_message)
    if(NOT _lege_cpm_download_code EQUAL 0)
        file(REMOVE "${_lege_cpm_file}")
        message(FATAL_ERROR "Could not download CPM.cmake: ${_lege_cpm_download_message}")
    endif()
endif()

include("${_lege_cpm_file}")

unset(_lege_cpm_actual_sha256)
unset(_lege_cpm_download_code)
unset(_lege_cpm_download_message)
unset(_lege_cpm_download_status)
unset(_lege_cpm_file)
unset(_lege_cpm_sha256)
unset(_lege_cpm_version)
unset(_lege_download_cpm)
