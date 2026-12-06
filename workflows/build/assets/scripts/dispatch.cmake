cmake_minimum_required(VERSION 3.21.1)

if(DOCKPIPE_MCP_OPERATION STREQUAL "check")
    file(READ "dockpipe.config.json" config)
    file(READ "dockpipe.lock.json" lock)
    string(JSON selected_version GET "${config}" dockpipe_version)
    string(JSON locked_version GET "${lock}" dockpipe version)
    if(NOT selected_version STREQUAL locked_version)
        message(FATAL_ERROR "DockPipe configuration differs from the lock")
    endif()
    foreach(input AGENTS.md docs/agents/index.yaml SECURITY.md LICENSE)
        if(NOT EXISTS "${input}")
            message(FATAL_ERROR "Missing repository contract file ${input}")
        endif()
    endforeach()
    return()
endif()

set(build_dir "$ENV{DOCKPIPE_MCP_BUILD_DIR}")
if(NOT IS_ABSOLUTE "${build_dir}")
    message(FATAL_ERROR "Set DOCKPIPE_MCP_BUILD_DIR to an absolute build directory")
endif()
function(run_checked timeout)
    execute_process(COMMAND ${ARGN} TIMEOUT "${timeout}" RESULT_VARIABLE result)
    if(NOT result STREQUAL "0")
        message(FATAL_ERROR "MCP workflow operation ${DOCKPIPE_MCP_OPERATION} failed: ${result}")
    endif()
endfunction()

if(DOCKPIPE_MCP_OPERATION STREQUAL "build")
    set(native_arguments)
    if("$ENV{DOCKPIPE_MCP_BUILD_NATIVE_HOST}" STREQUAL "ON")
        foreach(input PIPESERVE_HOST_SHA256 PIPELANG_LINK_SDK PIPELANG_LINK_SDK_SHA256
                      PIPELANG_LLC PIPELANG_LINKER PIPESERVE_NATIVE_PROVIDER PIPESERVE_NATIVE_PROVIDER_SHA256
                      MCP_CRYPTO_ARCHIVE MCP_CRYPTO_ARCHIVE_SHA256 MCP_CURL_ARCHIVE MCP_CURL_ARCHIVE_SHA256)
            list(APPEND native_arguments "-D${input}=$ENV{${input}}")
        endforeach()
        list(APPEND native_arguments -DDOCKPIPE_MCP_BUILD_NATIVE_HOST=ON)
    else()
        list(APPEND native_arguments -DDOCKPIPE_MCP_BUILD_NATIVE_HOST=OFF)
    endif()
    run_checked(90 "${CMAKE_COMMAND}" -S . -B "${build_dir}" -DCMAKE_BUILD_TYPE=Release
        -DPIPELANG_SDK_PREFIX=$ENV{PIPELANG_SDK_PREFIX}
        -DPIPELANG_SDK_MANIFEST_SHA256=$ENV{PIPELANG_SDK_MANIFEST_SHA256}
        -DPIPESERVE_PREFIX=$ENV{PIPESERVE_PREFIX}
        -DDOCKPIPE_MCP_BUILD_HOST=ON
        ${native_arguments})
    run_checked(600 "${CMAKE_COMMAND}" --build "${build_dir}" --config Release --parallel 2)
elseif(DOCKPIPE_MCP_OPERATION STREQUAL "test")
    run_checked(120 "${CMAKE_CTEST_COMMAND}" --test-dir "${build_dir}" --build-config Release
        --output-on-failure --no-tests=error --timeout 30)
elseif(DOCKPIPE_MCP_OPERATION STREQUAL "package")
    run_checked(90 "${CMAKE_CPACK_COMMAND}" --config "${build_dir}/CPackConfig.cmake" -C Release -B "${build_dir}/package")
    file(STRINGS "${build_dir}/dockpipe-mcp-host-Release.path" host_executables)
    set(workflow_source "${build_dir}/workflow-package/dockpipe-mcp")
    set(workflow_workdir "${build_dir}/workflow-package/project")
    file(MAKE_DIRECTORY "${workflow_source}/assets/tooling/bin" "${workflow_workdir}")
    file(COPY "package/dockpipe-mcp/" "LICENSE" DESTINATION "${workflow_source}")
    file(REMOVE "${workflow_source}/assets/tooling/bin/dockpipe-mcp-native")
    file(COPY ${host_executables} DESTINATION "${workflow_source}/assets/tooling/bin")
    run_checked(60 "$ENV{DOCKPIPE_BIN}" package compile workflow "${workflow_source}"
        --workdir "${workflow_workdir}" --force)
    run_checked(60 "${CMAKE_COMMAND}" -E env --unset=DOCKPIPE_WORKFLOW_DIR
        --unset=DOCKPIPE_WORKFLOW_CONFIG --unset=DOCKPIPE_WORKFLOW_CONFIG_URI
        --unset=DOCKPIPE_ARGS_JSON --unset=DOCKPIPE_REPO_ROOT --unset=DOCKPIPE_SOURCE_ROOT
        --unset=DOCKPIPE_WORKDIR "$ENV{DOCKPIPE_BIN}" --workdir "${workflow_workdir}" --workflow dockpipe-mcp -- --version)
    file(GLOB_RECURSE archives "${workflow_workdir}/bin/*.tar.gz")
    list(LENGTH archives archive_count)
    if(NOT archive_count EQUAL 1)
        message(FATAL_ERROR "Expected one compiled MCP workflow package, found ${archive_count}")
    endif()
    list(GET archives 0 archive)
    get_filename_component(archive_name "${archive}" NAME)
    file(COPY "${archive}" DESTINATION "${build_dir}/package")
    file(SHA256 "${archive}" digest)
    file(WRITE "${build_dir}/package/${archive_name}.sha256" "${digest}  ${archive_name}\n")
else()
    message(FATAL_ERROR "Select check, build, test, or package")
endif()
