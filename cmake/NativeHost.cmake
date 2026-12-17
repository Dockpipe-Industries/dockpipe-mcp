# Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0
find_package(Python3 REQUIRED COMPONENTS Interpreter)

foreach(input PIPESERVE_HOST_SHA256 PIPELANG_LINK_SDK PIPELANG_LINK_SDK_SHA256
              PIPELANG_LLC PIPELANG_LINKER PIPESERVE_NATIVE_PROVIDER PIPESERVE_NATIVE_PROVIDER_SHA256
              MCP_CRYPTO_ARCHIVE MCP_CRYPTO_ARCHIVE_SHA256 MCP_CURL_ARCHIVE MCP_CURL_ARCHIVE_SHA256)
    if("${${input}}" STREQUAL "")
        message(FATAL_ERROR "${input} is required for the installed native host")
    endif()
endforeach()

add_executable(dockpipe_mcp_host native/HostLauncher.cpp)
target_include_directories(dockpipe_mcp_host PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(dockpipe_mcp_host PRIVATE dockpipe_mcp_routes PipeLang::JsonReader)
target_compile_features(dockpipe_mcp_host PRIVATE cxx_std_20)
set_target_properties(dockpipe_mcp_host PROPERTIES
    OUTPUT_NAME dockpipe-mcp
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/native-bin")

add_library(dockpipe_mcp_native_dispatch STATIC native/DispatchBinding.cpp native/ValidateIdentity.cpp LoopbackDispatch.cpp)
target_link_libraries(dockpipe_mcp_native_dispatch PRIVATE dockpipe_mcp_pipeserve Dockpipe::RestV1 OpenSSL::Crypto)

set(native_host "${CMAKE_CURRENT_BINARY_DIR}/native-bin/dockpipe-mcp-native")
set(native_source "${CMAKE_CURRENT_SOURCE_DIR}/native-host")
set(native_build_script "${CMAKE_CURRENT_SOURCE_DIR}/workflows/build/assets/scripts/native_host.py")
file(GLOB_RECURSE native_sources CONFIGURE_DEPENDS "${native_source}/src/*.pipe")
get_filename_component(provider_directory "${PIPESERVE_NATIVE_PROVIDER}" DIRECTORY)
file(GLOB provider_archives CONFIGURE_DEPENDS "${provider_directory}/*.a")
add_custom_command(
    OUTPUT "${native_host}"
    COMMAND "${Python3_EXECUTABLE}" "${native_build_script}"
        --output "${native_host}"
        --source "${native_source}"
        --sdk "${PIPELANG_SDK_PREFIX}" --sdk-sha256 "${PIPELANG_SDK_MANIFEST_SHA256}"
        --link-sdk "${PIPELANG_LINK_SDK}" --link-sdk-sha256 "${PIPELANG_LINK_SDK_SHA256}"
        --llc "${PIPELANG_LLC}" --linker "${PIPELANG_LINKER}"
        --host-library "${PIPESERVE_PREFIX}/share/pipeserve/host" --host-sha256 "${PIPESERVE_HOST_SHA256}"
        --provider "${PIPESERVE_NATIVE_PROVIDER}" --provider-sha256 "${PIPESERVE_NATIVE_PROVIDER_SHA256}"
        --curl "${MCP_CURL_ARCHIVE}" --curl-sha256 "${MCP_CURL_ARCHIVE_SHA256}"
        --curl-build-target "$<TARGET_FILE:${DOCKPIPE_REST_CURL_TARGET}>"
        --crypto "${MCP_CRYPTO_ARCHIVE}" --crypto-sha256 "${MCP_CRYPTO_ARCHIVE_SHA256}"
        --application "$<TARGET_FILE:dockpipe_mcp_pipeserve>"
        --dispatch "$<TARGET_FILE:dockpipe_mcp_native_dispatch>"
        --rest "$<TARGET_FILE:dockpipe_rest_v1>"
    DEPENDS dockpipe_mcp_native_dispatch dockpipe_mcp_pipeserve dockpipe_rest_v1
        "${native_build_script}" ${native_sources}
        "${sdk_manifest}" "${PIPELANG_LINK_SDK}/link-sdk.json"
        "${PIPESERVE_PREFIX}/share/pipeserve/host/library.json" "${PIPESERVE_NATIVE_PROVIDER}"
        "${MCP_CURL_ARCHIVE}" "${MCP_CRYPTO_ARCHIVE}" ${provider_archives}
    COMMENT "Build the MCP adapter with the installed PipeLang PipeServe host"
    VERBATIM)
add_custom_target(dockpipe_mcp_native_host DEPENDS "${native_host}")
add_dependencies(dockpipe_mcp_host dockpipe_mcp_native_host)
install(PROGRAMS "${native_host}" DESTINATION bin)
