# This file is part of the NiAS project (https://github.com/nias-project).
# Copyright NiAS developers and contributors. All rights reserved.
# License: BSD 2-Clause License (https://opensource.org/licenses/BSD-2-Clause)

# Require CMake 3.20+ (needed for C++23 and cmake_path). Use new versions of all
# policies up to CMake 3.31
cmake_minimum_required(VERSION 3.20...3.31)
if(SKBUILD)
    project(
        ${SKBUILD_PROJECT_NAME}
        VERSION ${SKBUILD_PROJECT_VERSION}
        LANGUAGES CXX)
else()
    project(
        nias_cpp
        VERSION 0.1.7
        LANGUAGES CXX)
endif()
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_POSITION_INDEPENDENT_CODE TRUE)

# We use nanobind's approach to Python handling:
# We move all Python-dependent code to the nias_cpp-config.cmake file in order
# to move Python detection to the find_package(nias_cpp) call in dependent projects.
# This way, we can be sure that we use the same Python as the downstream project.
# Even when nias-cpp is the main project, we can completely skip Python detection
# as long as the tests are disabled (for example in our nias_cpp vcpkg port).
if(CMAKE_PROJECT_NAME STREQUAL PROJECT_NAME)
    set(NIAS_CPP_MASTER_PROJECT ON)
else()
    set(NIAS_CPP_MASTER_PROJECT OFF)
endif()
option(NIAS_CPP_ENABLE_TESTS "Enable building tests." ${NIAS_CPP_MASTER_PROJECT})
option(NIAS_CPP_INSTALL "Generate install rules for nias_cpp." ${NIAS_CPP_MASTER_PROJECT})

# set build type to Release if not specified (only if we are the main project)
if(NIAS_CPP_MASTER_PROJECT
   AND NOT CMAKE_BUILD_TYPE
   AND NOT CMAKE_CONFIGURATION_TYPES)
    message(STATUS "nias_cpp: setting build type to 'Release' as none was specified.")
    set(CMAKE_BUILD_TYPE
        Release
        CACHE STRING "Choose the type of build." FORCE)
endif()

# enable warnings for gcc and clang
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU" OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -Wall -Wextra -Wpedantic")
endif()

# Use lld linker for MinGW on Windows.
# With the standard linker, GCC fails with lots of undefined references,
# and Clang fails with relocation errors.
if(MINGW)
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -fuse-ld=lld")
endif()

include(GNUInstallDirs)
if(NOT DEFINED NIAS_CPP_INSTALL_DATADIR)
    set(NIAS_CPP_INSTALL_DATADIR "nias_cpp")
endif()
set(NIAS_CPP_INSTALL_SRC_DIR "${NIAS_CPP_INSTALL_DATADIR}/src")
set(NIAS_CPP_INSTALL_CMAKE_DIR "${NIAS_CPP_INSTALL_DATADIR}/cmake")

set(_nias_cpp_dir "${CMAKE_CURRENT_SOURCE_DIR}")

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(NiasCppManageDependencies)
nias_cpp_read_versions_from_pyproject_toml("${_nias_cpp_dir}/pyproject.toml")

# package configuration files
# The config file in the build tree uses the sources in the source directory, the installed config
# file uses the sources installed next to it.
include(CMakePackageConfigHelpers)
write_basic_package_version_file(
    "${PROJECT_BINARY_DIR}/nias_cpp-config-version.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMinorVersion ARCH_INDEPENDENT)
set(NIAS_CPP_CONFIG_SOURCE_DIR "${_nias_cpp_dir}")
configure_file("${_nias_cpp_dir}/cmake/nias_cpp-config.cmake.in"
               "${PROJECT_BINARY_DIR}/nias_cpp-config.cmake" @ONLY)
set(NIAS_CPP_CONFIG_SOURCE_DIR "")
configure_file("${_nias_cpp_dir}/cmake/nias_cpp-config.cmake.in"
               "${PROJECT_BINARY_DIR}${CMAKE_FILES_DIRECTORY}/install/nias_cpp-config.cmake" @ONLY)

# installation rules
if(NIAS_CPP_INSTALL)
    install(
        DIRECTORY src/
        DESTINATION "${NIAS_CPP_INSTALL_SRC_DIR}"
        PATTERN "*.py" EXCLUDE)

    # the headers are also available in ${NIAS_CPP_INSTALL_SRC_DIR}, only install them to the
    # include directory if we are not building a Python wheel (where include/ would end up in site-packages)
    if(NOT SKBUILD)
        install(
            DIRECTORY src/
            DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
            FILES_MATCHING
            PATTERN "*.h")
    endif()

    install(DIRECTORY cmake/ DESTINATION "${NIAS_CPP_INSTALL_CMAKE_DIR}")

    install(
        FILES "${_nias_cpp_dir}/pyproject.toml"
              "${PROJECT_BINARY_DIR}${CMAKE_FILES_DIRECTORY}/install/nias_cpp-config.cmake"
              "${PROJECT_BINARY_DIR}/nias_cpp-config-version.cmake" DESTINATION "${NIAS_CPP_INSTALL_DATADIR}")
endif()

# return early if the user only wants to install nias-cpp
if(NIAS_CPP_MASTER_PROJECT AND NOT NIAS_CPP_ENABLE_TESTS)
    return()
endif()

# ensure that Python and pybind11 are available
nias_cpp_ensure_python_is_available()
nias_cpp_ensure_pybind11_is_available()

include("${PROJECT_BINARY_DIR}/nias_cpp-config.cmake")

# install the Python bindings module into the Python package (used when building the Python wheel)
if(NIAS_CPP_INSTALL)
    install(TARGETS nias_cpp_bindings LIBRARY DESTINATION "${NIAS_CPP_INSTALL_DATADIR}")
endif()

# everything below is only needed for the tests
if(NOT NIAS_CPP_ENABLE_TESTS)
    return()
endif()

# enable warnings in debug mode
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU" OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -Wall -Wextra -Wpedantic -Werror -Wsign-conversion")
elseif(CMAKE_CXX_COMPILER_ID MATCHES "MSVC")
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} /W4 /WX /bigobj")
endif()
set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -DDEBUG")

# add boost-ext/ut testing framework
include(FetchContent)
set(BOOST_UT_DISABLE_MODULE ON)
FetchContent_Declare(
    ut
    GIT_REPOSITORY https://github.com/boost-ext/ut
    # Includes the non-module header and avoids retaining duplicate output for nested tests.
    GIT_TAG f09da3cf91f8ee3012d094443c8987004dc327b1
    OVERRIDE_FIND_PACKAGE)
FetchContent_MakeAvailable(ut)
# Boost.UT is a test dependency; its headers and CMake package must not be installed with NiAS.
set_property(DIRECTORY "${ut_SOURCE_DIR}" PROPERTY EXCLUDE_FROM_ALL ON)
find_package(ut REQUIRED)

# add tests
include(CTest)
add_subdirectory(tests)

# add header checks
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(Headercheck)
nias_cpp_add_headercheck()
