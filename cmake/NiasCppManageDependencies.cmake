# Locate uv, downloading a pinned release if it is not available in the environment.
# Sets UV_EXECUTABLE.
macro(NIAS_CPP_ENSURE_UV_IS_AVAILABLE)
    if(NOT UV_EXECUTABLE)
        set(NIAS_CPP_UV_DEFAULT_VERSION "0.13.10")

        # first try to find uv in the environment
        find_program(UV_EXECUTABLE NAMES uv uv.exe)

        # if we could not find uv, download it
        if(NOT UV_EXECUTABLE)
            set(_message "Could not find uv executable.")
            set(_message "${_message} Downloading and installing uv ${NIAS_CPP_UV_DEFAULT_VERSION}.")
            message(STATUS "nias-cpp: ${_message}")
            # uv runs on the build host, so select the archive based on the host system
            string(TOLOWER "${CMAKE_HOST_SYSTEM_PROCESSOR}" _uv_host_processor)
            if(_uv_host_processor MATCHES "^(x86_64|amd64|x64)$")
                set(_uv_arch "x86_64")
            elseif(_uv_host_processor MATCHES "^(aarch64|arm64)$")
                set(_uv_arch "aarch64")
            endif()
            if(_uv_arch AND CMAKE_HOST_WIN32)
                set(_uv_archive_name "uv-${_uv_arch}-pc-windows-msvc.zip")
            elseif(_uv_arch AND CMAKE_HOST_APPLE)
                set(_uv_archive_name "uv-${_uv_arch}-apple-darwin.tar.gz")
            elseif(_uv_arch AND CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
                set(_uv_archive_name "uv-${_uv_arch}-unknown-linux-gnu.tar.gz")
            else()
                set(_message "Could not download uv, unsupported host system")
                set(_message "${_message} ${CMAKE_HOST_SYSTEM_NAME} (${CMAKE_HOST_SYSTEM_PROCESSOR}).")
                set(_message "${_message} Please install uv (https://docs.astral.sh/uv/) and make sure")
                set(_message "${_message} it can be found, e.g., by setting UV_EXECUTABLE.")
                message(FATAL_ERROR "nias-cpp: ${_message}")
            endif()
            include(FetchContent)
            set(UV_DOWNLOAD_URL_BASE "https://github.com/astral-sh/uv/releases/download")
            FetchContent_Declare(
                uv URL "${UV_DOWNLOAD_URL_BASE}/${NIAS_CPP_UV_DEFAULT_VERSION}/${_uv_archive_name}")
            FetchContent_MakeAvailable(uv)
            # the archive's top-level directory is stripped, so the executable is in uv_SOURCE_DIR
            find_program(
                UV_EXECUTABLE
                NAMES uv uv.exe
                HINTS "${uv_SOURCE_DIR}" REQUIRED
                NO_DEFAULT_PATH)
        endif()
        message(STATUS "nias-cpp: Using uv executable at ${UV_EXECUTABLE}")
    endif()
endmacro()

# Read the minimum Python version and the supported pybind11 versions from pyproject.toml.
# Sets NIAS_CPP_MIN_PYTHON_VERSION, NIAS_CPP_MIN_PYBIND11_VERSION, NIAS_CPP_MAX_PYBIND11_VERSION (exclusive)
# and NIAS_CPP_PYBIND11_VERSION_RANGE (in CMake's version range format, e.g., 3.1.0...<3.2) in the calling
# scope.
function(nias_cpp_read_versions_from_pyproject_toml pyproject_file)
    file(READ "${pyproject_file}" pyproject_content)

    set(version_regex "[0-9]+(\\.[0-9]+)*")
    if(NOT pyproject_content MATCHES "requires-python *= *\" *>= *(${version_regex}) *\"")
        message(FATAL_ERROR "nias-cpp: Could not parse requires-python from ${pyproject_file}.")
    endif()
    set(NIAS_CPP_MIN_PYTHON_VERSION
        "${CMAKE_MATCH_1}"
        PARENT_SCOPE)

    if(NOT pyproject_content MATCHES "\"pybind11 *>= *(${version_regex}) *, *< *(${version_regex}) *\"")
        set(error_message "Could not parse the pybind11 dependency from ${pyproject_file}.")
        set(error_message "${error_message} Expected a requirement of the form \"pybind11>=X.Y.Z,<X.Y+1\".")
        message(FATAL_ERROR "nias-cpp: ${error_message}")
    endif()
    set(NIAS_CPP_MIN_PYBIND11_VERSION
        "${CMAKE_MATCH_1}"
        PARENT_SCOPE)
    set(NIAS_CPP_MAX_PYBIND11_VERSION
        "${CMAKE_MATCH_3}"
        PARENT_SCOPE)
    set(NIAS_CPP_PYBIND11_VERSION_RANGE
        "${CMAKE_MATCH_1}...<${CMAKE_MATCH_3}"
        PARENT_SCOPE)
endfunction()

macro(NIAS_CPP_ENSURE_PYTHON_IS_AVAILABLE)
    set(NIAS_CPP_PYTHON_DEFAULT_VERSION "3.13")
    find_package(Python ${NIAS_CPP_MIN_PYTHON_VERSION} COMPONENTS Interpreter Development)
    if(NOT Python_FOUND)
        set(_python_version ${NIAS_CPP_PYTHON_DEFAULT_VERSION})
        set(_message "Could not find Python >=${NIAS_CPP_MIN_PYTHON_VERSION}")
        set(_message "${_message} with components Interpreter Development.")
        message(STATUS "nias-cpp: ${_message}")
        message(STATUS "nias-cpp: Installing default Python version ${_python_version} using uv")
        nias_cpp_ensure_uv_is_available()
        # install Python using uv
        execute_process(
            COMMAND ${UV_EXECUTABLE} python install ${_python_version}
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
            OUTPUT_VARIABLE _python_install_output
            ERROR_VARIABLE _python_install_output
            RESULT_VARIABLE _python_install_result)
        if(_python_install_result)
            set(_message "Installing Python ${_python_version} using uv failed")
            set(_message "${_message} with output ${_python_install_output}.")
            message(FATAL_ERROR ${_message})
        endif()
        # find the just installed Python executable
        execute_process(
            COMMAND ${UV_EXECUTABLE} python list --only-installed --python-preference=only-managed
                    --output-format=json
            WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
            OUTPUT_VARIABLE _installed_pythons_json
            ERROR_VARIABLE _installed_pythons_json)
        set(_python_executable_path "")
        string(JSON _num_json_entries ERROR_VARIABLE _json_error LENGTH "${_installed_pythons_json}")
        # cmake-lint: disable=E1120
        if(NOT _json_error AND _num_json_entries GREATER 0)
            math(EXPR _last_json_index "${_num_json_entries} - 1")
            foreach(idx RANGE ${_last_json_index})
                string(JSON _current_key GET "${_installed_pythons_json}" ${idx} key)
                if(_current_key MATCHES ".*cpython-${_python_version}.*")
                    string(JSON _python_executable_path GET "${_installed_pythons_json}" ${idx} path)
                    break()
                endif()
            endforeach()
        endif()
        if(NOT _python_executable_path)
            set(_message "Finding the just installed Python ${_python_version} failed!\n")
            set(_message "${_message}Could not find cpython-${_python_version} ")
            set(_message "${_message}in uv python list output ${_installed_pythons_json}")
            message(FATAL_ERROR ${_message})
        endif()
        # cmake-lint: disable=C0103
        set(Python_EXECUTABLE "${_python_executable_path}")
        message(WARNING "nias-cpp: Using Python executable at ${Python_EXECUTABLE}")
        find_package(
            Python ${_python_version} EXACT
            COMPONENTS Interpreter Development
            REQUIRED)
    endif()
    message(STATUS "nias-cpp: Using Python version ${Python_VERSION}")
endmacro()

macro(NIAS_CPP_ENSURE_PYBIND11_IS_AVAILABLE)
    if(NOT DEFINED PYBIND11_FINDPYTHON)
        set(PYBIND11_FINDPYTHON ON)
    endif()
    if(TARGET pybind11::pybind11
       AND COMMAND pybind11_add_module
       AND NOT pybind11_DIR)
        # pybind11 has already been added by the parent project via add_subdirectory() or FetchContent,
        # its version is checked in nias_cpp-config.cmake
        message(STATUS "nias-cpp: Using pybind11 provided by the parent project")
    else()
        find_package(pybind11 ${NIAS_CPP_PYBIND11_VERSION_RANGE} CONFIG)
    endif()
    if(NOT pybind11_FOUND)
        set(_pybind11_version ${NIAS_CPP_MIN_PYBIND11_VERSION})
        set(_message "Could not find pybind11 ${NIAS_CPP_PYBIND11_VERSION_RANGE}.")
        message(STATUS "nias-cpp: ${_message}")
        message(STATUS "nias-cpp: Installing pybind11 version ${_pybind11_version} from github")
        # add pybind11
        include(FetchContent)
        FetchContent_Declare(
            pybind11
            GIT_REPOSITORY https://github.com/pybind/pybind11
            GIT_TAG "v${_pybind11_version}"
            OVERRIDE_FIND_PACKAGE)
        FetchContent_MakeAvailable(pybind11)
    endif()
endmacro()
