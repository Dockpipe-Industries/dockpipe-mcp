cmake_minimum_required(VERSION 3.21.1)
project(DockpipeMcpPipeServe VERSION 0.1.0 LANGUAGES CXX)

option(DOCKPIPE_MCP_BUILD_HOST "Build the standalone DockPipe MCP host" ON)
option(DOCKPIPE_MCP_BUILD_NATIVE_HOST "Build the PipeLang application with installed dependencies" ON)
if(DOCKPIPE_MCP_BUILD_HOST AND NOT DOCKPIPE_MCP_BUILD_NATIVE_HOST)
    message(FATAL_ERROR "The MCP host requires PipeLang. Remove the cached DOCKPIPE_MCP_BUILD_NATIVE_HOST=OFF or disable DOCKPIPE_MCP_BUILD_HOST.")
endif()

include(CTest)

foreach(input PIPELANG_SDK_PREFIX PIPELANG_SDK_MANIFEST_SHA256 PIPESERVE_PREFIX)
    if("${${input}}" STREQUAL "")
        message(FATAL_ERROR "${input} is required")
    endif()
endforeach()
if(NOT IS_ABSOLUTE "${PIPELANG_SDK_PREFIX}" OR NOT IS_ABSOLUTE "${PIPESERVE_PREFIX}")
    message(FATAL_ERROR "PipeLang and PipeServe require explicit installed prefixes")
endif()
set(sdk_manifest "${PIPELANG_SDK_PREFIX}/share/pipelang-model/sdk-manifest.json")
file(SHA256 "${sdk_manifest}" actual_sdk_sha256)
if(NOT actual_sdk_sha256 STREQUAL PIPELANG_SDK_MANIFEST_SHA256)
    message(FATAL_ERROR "Selected PipeLang SDK manifest differs from the supplied identity")
endif()
execute_process(
    COMMAND "${PIPELANG_SDK_PREFIX}/bin/pipelang-sdk-tool${CMAKE_EXECUTABLE_SUFFIX}" verify
        --prefix "${PIPELANG_SDK_PREFIX}" --manifest "${sdk_manifest}" --sha256 "${PIPELANG_SDK_MANIFEST_SHA256}"
    RESULT_VARIABLE sdk_verify_status)
if(NOT sdk_verify_status EQUAL 0)
    message(FATAL_ERROR "Selected installed SDK failed manifest verification")
endif()

find_package(PipeLangModel 0.1.0 EXACT CONFIG REQUIRED PATHS "${PIPELANG_SDK_PREFIX}" NO_DEFAULT_PATH)
if(BUILD_TESTING)
    find_package(PipeServe 0.1.0 EXACT CONFIG REQUIRED PATHS "${PIPESERVE_PREFIX}" NO_DEFAULT_PATH)
endif()
find_package(OpenSSL REQUIRED COMPONENTS Crypto)
set(json_library "${PipeLangModel_SOURCE_LIBRARY_DIRECTORY}/json")
file(SHA256 "${json_library}/library.json" json_library_hash)
string(REPLACE "\\" "\\\\" json_library_path "${json_library}")
string(REPLACE [=["]=] [=[\"]=] json_library_path "${json_library_path}")
set(source_references "${CMAKE_CURRENT_BINARY_DIR}/source-libraries.json")
file(WRITE "${source_references}"
    "{\"protocol\":\"pipelang.source-library-references.v1\",\"libraries\":[{\"root\":\"${json_library_path}\",\"descriptor\":\"library.json\",\"sha256\":\"${json_library_hash}\"}]}")
pipelang_add_model(dockpipe_mcp_routes
    PROJECT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}"
    SOURCE_ROOT src
    ENTRY McpWorkflowCallDecoder.pipe
    NAMESPACE dockpipe_mcp_routes
    SOURCE_LIBRARIES "${source_references}"
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/contracts/core-tools.v1.json")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/contracts/core-tools.v1.json" CORE_TOOL_CONTRACT)
configure_file(contracts/CoreTools.hpp.in CoreTools.hpp @ONLY)
add_library(dockpipe_mcp_pipeserve STATIC
    Application.cpp BearerCredentials.cpp McpDiscovery.cpp McpLifecycle.cpp McpProtocol.cpp McpWorkflowCalls.cpp)
target_include_directories(dockpipe_mcp_pipeserve PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(dockpipe_mcp_pipeserve PUBLIC dockpipe_mcp_routes PRIVATE OpenSSL::Crypto PipeLang::JsonReader)
target_include_directories(dockpipe_mcp_pipeserve PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(dockpipe_mcp_pipeserve PUBLIC cxx_std_20)

if(BUILD_TESTING)
    add_executable(dockpipe_mcp_route_contract RouteContract.cpp)
    target_link_libraries(dockpipe_mcp_route_contract PRIVATE dockpipe_mcp_pipeserve PipeServe::PipeServe)
    add_test(NAME dockpipe_mcp_pipeserve_routes COMMAND dockpipe_mcp_route_contract)
    set_tests_properties(dockpipe_mcp_pipeserve_routes PROPERTIES TIMEOUT 10)
endif()

if(DOCKPIPE_MCP_BUILD_HOST)
    if(NOT IS_ABSOLUTE "${MCP_CURL_ARCHIVE}" OR NOT MCP_CURL_ARCHIVE MATCHES "\\.a$")
        message(FATAL_ERROR "MCP_CURL_ARCHIVE must identify an installed static libcurl archive")
    endif()
    # Only the independently exported REST SDK and its contract test need libcurl.
    file(SHA256 "${MCP_CURL_ARCHIVE}" curl_digest)
    if(NOT curl_digest STREQUAL MCP_CURL_ARCHIVE_SHA256)
        message(FATAL_ERROR "REST SDK libcurl differs from its supplied identity")
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${MCP_CURL_ARCHIVE}")
    get_filename_component(curl_archive_directory "${MCP_CURL_ARCHIVE}" DIRECTORY)
    get_filename_component(curl_prefix "${curl_archive_directory}" DIRECTORY)
    set(CURL_DIR "CURL_DIR-NOTFOUND")
    find_package(CURL 7.84 CONFIG REQUIRED NO_DEFAULT_PATH
        PATHS "${curl_archive_directory}/cmake/CURL" "${curl_archive_directory}" "${curl_prefix}")
    if(TARGET CURL::libcurl_static)
        set(DOCKPIPE_REST_CURL_TARGET CURL::libcurl_static)
    else()
        get_target_property(curl_type CURL::libcurl TYPE)
        if(NOT curl_type STREQUAL "STATIC_LIBRARY")
            message(FATAL_ERROR "The selected libcurl installation must export its static target")
        endif()
        set(DOCKPIPE_REST_CURL_TARGET CURL::libcurl)
    endif()
    get_target_property(curl_archive ${DOCKPIPE_REST_CURL_TARGET} IMPORTED_LOCATION_RELEASE)
    if(NOT curl_archive)
        get_target_property(curl_archive ${DOCKPIPE_REST_CURL_TARGET} IMPORTED_LOCATION)
    endif()
    if(NOT curl_archive STREQUAL MCP_CURL_ARCHIVE)
        message(FATAL_ERROR "REST SDK libcurl target differs from the verified archive")
    endif()

    add_subdirectory(sdk/rest)
    include(cmake/NativeHost.cmake)

    set(core_tools "${CMAKE_CURRENT_SOURCE_DIR}/contracts/core-tools.v1.json")
    configure_file("${core_tools}" "${CMAKE_CURRENT_BINARY_DIR}/native-bin/core-tools.v1.json" COPYONLY)
    install(FILES "${core_tools}" DESTINATION bin)

    target_compile_definitions(dockpipe_mcp_host PRIVATE DOCKPIPE_MCP_VERSION="${PROJECT_VERSION}")
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/dockpipe-mcp-host-$<CONFIG>.path"
        CONTENT "$<TARGET_FILE:dockpipe_mcp_host>\n${native_host}\n${core_tools}\n")

    install(TARGETS dockpipe_mcp_host RUNTIME DESTINATION bin)
    install(FILES LICENSE DESTINATION share/licenses/dockpipe-mcp)
    set(CPACK_PACKAGE_NAME "dockpipe-mcp")
    set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
    set(CPACK_GENERATOR "TGZ")
    set(CPACK_PACKAGE_CHECKSUM "SHA256")
    include(CPack)
endif()

if(BUILD_TESTING AND DOCKPIPE_MCP_BUILD_HOST AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME dockpipe_mcp_listener
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/workflows/test/assets/scripts/listener.py"
            "$<TARGET_FILE:dockpipe_mcp_host>" 1024)
    set_tests_properties(dockpipe_mcp_listener PROPERTIES TIMEOUT 90)
endif()
