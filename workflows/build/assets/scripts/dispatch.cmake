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
    run_checked(90 "${CMAKE_COMMAND}" -S . -B "${build_dir}" -DCMAKE_BUILD_TYPE=Release
        -DPIPELANG_SDK_PREFIX=$ENV{PIPELANG_SDK_PREFIX}
        -DPIPELANG_SDK_MANIFEST_SHA256=$ENV{PIPELANG_SDK_MANIFEST_SHA256}
        -DPIPESERVE_PREFIX=$ENV{PIPESERVE_PREFIX}
        -DDOCKPIPE_MCP_BUILD_TRANSITION_HOST=ON)
    run_checked(600 "${CMAKE_COMMAND}" --build "${build_dir}" --config Release --parallel 2)
elseif(DOCKPIPE_MCP_OPERATION STREQUAL "test")
    run_checked(120 "${CMAKE_CTEST_COMMAND}" --test-dir "${build_dir}" --build-config Release
        --output-on-failure --no-tests=error --timeout 30)
elseif(DOCKPIPE_MCP_OPERATION STREQUAL "package")
    run_checked(90 "${CMAKE_CPACK_COMMAND}" --config "${build_dir}/CPackConfig.cmake" -B "${build_dir}/package")
else()
    message(FATAL_ERROR "Select check, build, test, or package")
endif()
