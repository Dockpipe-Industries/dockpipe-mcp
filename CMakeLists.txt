cmake_minimum_required(VERSION 3.21.1)
project(DockpipeMcpPipeServe VERSION 0.1.0 LANGUAGES CXX)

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
find_package(PipeServe 0.1.0 EXACT CONFIG REQUIRED PATHS "${PIPESERVE_PREFIX}" NO_DEFAULT_PATH)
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
target_link_libraries(dockpipe_mcp_pipeserve PUBLIC dockpipe_mcp_routes PipeServe::PipeServe PRIVATE OpenSSL::Crypto PipeLang::JsonReader)
target_include_directories(dockpipe_mcp_pipeserve PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(dockpipe_mcp_pipeserve PUBLIC cxx_std_20)

include(CTest)
if(BUILD_TESTING)
    pipelang_add_model(dockpipe_mcp_acceptance
        PROJECT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}"
        SOURCE_ROOT workflows/acceptance/src
        ENTRY DescriptorContract.pipe
        NAMESPACE dockpipe_mcp_acceptance
        SOURCE_LIBRARIES "${source_references}"
        OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/acceptance-generated")
    add_executable(dockpipe_mcp_descriptor_contract workflows/acceptance/DescriptorContract.cpp)
    target_link_libraries(dockpipe_mcp_descriptor_contract PRIVATE dockpipe_mcp_acceptance PipeLang::JsonReader)
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/dockpipe-mcp-descriptor-contract-$<CONFIG>.path"
        CONTENT "$<TARGET_FILE:dockpipe_mcp_descriptor_contract>\n")

    add_executable(dockpipe_mcp_route_contract RouteContract.cpp)
    target_link_libraries(dockpipe_mcp_route_contract PRIVATE dockpipe_mcp_pipeserve)
    add_test(NAME dockpipe_mcp_pipeserve_routes COMMAND dockpipe_mcp_route_contract)
    set_tests_properties(dockpipe_mcp_pipeserve_routes PROPERTIES TIMEOUT 10)
endif()

option(DOCKPIPE_MCP_BUILD_HOST "Build the standalone DockPipe MCP host" ON)
if(DOCKPIPE_MCP_BUILD_HOST)
    add_subdirectory(sdk/rest)
    add_executable(dockpipe_mcp_host TransitionHost.cpp LoopbackDispatch.cpp)
    target_compile_definitions(dockpipe_mcp_host PRIVATE DOCKPIPE_MCP_VERSION="${PROJECT_VERSION}")
    set_target_properties(dockpipe_mcp_host PROPERTIES OUTPUT_NAME dockpipe-mcp)
    target_link_libraries(dockpipe_mcp_host PRIVATE dockpipe_mcp_pipeserve Dockpipe::RestV1 PipeLang::JsonReader)
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/dockpipe-mcp-host-$<CONFIG>.path"
        CONTENT "$<TARGET_FILE:dockpipe_mcp_host>\n")
endif()

if(DOCKPIPE_MCP_BUILD_HOST)
    install(TARGETS dockpipe_mcp_host RUNTIME DESTINATION bin)
    install(FILES LICENSE DESTINATION share/licenses/dockpipe-mcp)
    set(CPACK_PACKAGE_NAME "dockpipe-mcp")
    set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
    set(CPACK_GENERATOR "TGZ")
    set(CPACK_PACKAGE_CHECKSUM "SHA256")
    include(CPack)
endif()
