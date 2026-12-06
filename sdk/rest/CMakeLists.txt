cmake_minimum_required(VERSION 3.21.1)
project(DockpipeRest VERSION 1.0.0 LANGUAGES CXX)

include(CMakePackageConfigHelpers)
include(CTest)
include(GNUInstallDirs)
if(NOT DOCKPIPE_REST_CURL_TARGET)
    find_package(CURL 7.84 REQUIRED)
    set(DOCKPIPE_REST_CURL_TARGET CURL::libcurl)
endif()

add_library(dockpipe_rest_v1 STATIC Client.cpp)
add_library(Dockpipe::RestV1 ALIAS dockpipe_rest_v1)
set_target_properties(dockpipe_rest_v1 PROPERTIES EXPORT_NAME RestV1)
target_include_directories(dockpipe_rest_v1 PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>")
target_compile_features(dockpipe_rest_v1 PUBLIC cxx_std_20)
target_link_libraries(dockpipe_rest_v1 PUBLIC ${DOCKPIPE_REST_CURL_TARGET})

if(BUILD_TESTING)
    add_executable(dockpipe_rest_v1_contract tests/ClientContract.cpp)
    target_link_libraries(dockpipe_rest_v1_contract PRIVATE Dockpipe::RestV1)
    add_test(NAME dockpipe_rest_v1_contract COMMAND dockpipe_rest_v1_contract)
    set_tests_properties(dockpipe_rest_v1_contract PROPERTIES TIMEOUT 10)
endif()

set(package_dir "${CMAKE_INSTALL_LIBDIR}/cmake/DockpipeRest")
configure_package_config_file(cmake/DockpipeRestConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/DockpipeRestConfig.cmake" INSTALL_DESTINATION "${package_dir}")
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/DockpipeRestConfigVersion.cmake"
    VERSION "${PROJECT_VERSION}" COMPATIBILITY SameMajorVersion)
install(TARGETS dockpipe_rest_v1 EXPORT DockpipeRestTargets ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
install(DIRECTORY include/ DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
install(EXPORT DockpipeRestTargets NAMESPACE Dockpipe:: DESTINATION "${package_dir}")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/DockpipeRestConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/DockpipeRestConfigVersion.cmake" DESTINATION "${package_dir}")
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/../../LICENSE"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/dockpipe-rest")
