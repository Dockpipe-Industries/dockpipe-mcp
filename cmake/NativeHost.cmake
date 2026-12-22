# Copyright DockPipe contributors. SPDX-License-Identifier: Apache-2.0

foreach(input PIPELANG_LINK_SDK PIPELANG_LINK_SDK_SHA256 PIPELANG_LLC PIPELANG_LINKER)
    if("${${input}}" STREQUAL "")
        message(FATAL_ERROR "${input} is required for the installed native host")
    endif()
endforeach()

if(CMAKE_CROSSCOMPILING OR NOT CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "The MCP application requires native Linux x64 or ARM64")
endif()

set(target_map "${CMAKE_CURRENT_SOURCE_DIR}/workflows/build/managed/targets.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${target_map}")
file(READ "${target_map}" targets)
string(JSON application_target ERROR_VARIABLE target_error GET "${targets}" "${CMAKE_HOST_SYSTEM_PROCESSOR}")
if(target_error)
    message(FATAL_ERROR "Unsupported native MCP architecture: ${CMAKE_HOST_SYSTEM_PROCESSOR}")
endif()

add_executable(dockpipe_mcp_host native/HostLauncher.cpp)
target_include_directories(dockpipe_mcp_host PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(dockpipe_mcp_host PRIVATE dockpipe_mcp_routes PipeLang::JsonReader)
target_compile_features(dockpipe_mcp_host PRIVATE cxx_std_20)
set_target_properties(dockpipe_mcp_host PROPERTIES
    OUTPUT_NAME dockpipe-mcp
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/native-bin")

foreach(input DOCKPIPE_MCP_APPLICATION_REFERENCES DOCKPIPE_MCP_APPLICATION_DEPENDENCIES)
    if(NOT IS_ABSOLUTE "${${input}}")
        message(FATAL_ERROR "${input} must name an absolute installed manifest")
    endif()
    file(SHA256 "${${input}}" actual_digest)
    if(NOT actual_digest STREQUAL "${${input}_SHA256}")
        message(FATAL_ERROR "${input} differs from its supplied identity")
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${${input}}")
endforeach()

set(application_sources
    src/McpArgumentSlice.pipe
    src/McpWorkflowCall.pipe
    src/McpWorkflowCallDecoder.pipe
    src/Operation.pipe
    src/WorkflowMutation.pipe)
foreach(component application authentication discovery/paging protocol protocol/named)
    file(GLOB component_sources CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/${component}/src/*.pipe")
    list(APPEND application_sources ${component_sources})
endforeach()
string(SHA256 source_set "${application_sources}")
set(application_root "${CMAKE_CURRENT_BINARY_DIR}/application/${source_set}")
foreach(source IN LISTS application_sources)
    get_filename_component(filename "${source}" NAME)
    if(DEFINED staged_${filename})
        message(FATAL_ERROR "Duplicate application source ${filename}")
    endif()
    set(staged_${filename} TRUE)
    configure_file("${source}" "${application_root}/src/${filename}" COPYONLY)
endforeach()

set(native_host "${CMAKE_CURRENT_BINARY_DIR}/native-bin/dockpipe-mcp-native")
add_custom_target(dockpipe_mcp_native_host
    COMMAND "${PIPELANG_SDK_PREFIX}/bin/pipelang" build
        --project-root "${application_root}"
        --project-entry McpHost.pipe
        --resource-budget "${CMAKE_CURRENT_SOURCE_DIR}/native-host/compiler-budget.json"
        --source-libraries "${DOCKPIPE_MCP_APPLICATION_REFERENCES}"
        --sdk-prefix "${PIPELANG_SDK_PREFIX}"
        --sdk-manifest "${sdk_manifest}" --sdk-manifest-sha256 "${PIPELANG_SDK_MANIFEST_SHA256}"
        --link-sdk "${PIPELANG_LINK_SDK}" --link-sdk-sha256 "${PIPELANG_LINK_SDK_SHA256}"
        --llc "${PIPELANG_LLC}" --linker "${PIPELANG_LINKER}"
        --native-dependencies "${DOCKPIPE_MCP_APPLICATION_DEPENDENCIES}"
        --native-dependencies-sha256 "${DOCKPIPE_MCP_APPLICATION_DEPENDENCIES_SHA256}"
        --entry Dockpipe.Mcp.Host.McpHost.Run --target "${application_target}" --profile release
        --output "${native_host}"
    BYPRODUCTS "${native_host}"
    VERBATIM)
add_dependencies(dockpipe_mcp_host dockpipe_mcp_native_host)
install(PROGRAMS "${native_host}" DESTINATION bin)
