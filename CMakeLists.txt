cmake_minimum_required(VERSION 3.28)

project(IAGHI)
enable_testing()

if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    set(IAGHI_IS_TOP_LEVEL ON)
else()
    set(IAGHI_IS_TOP_LEVEL OFF)
endif()

set(IAGHI_ROOT "${CMAKE_CURRENT_LIST_DIR}" CACHE INTERNAL "")

if(TARGET libauxid)
    message(STATUS "IAGHI: Using external LibAuxid provided by parent project")
else()
    message(STATUS "IAGHI: Building standalone, using local LibAuxid submodule")
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/libauxid/CMakeLists.txt")
        message(FATAL_ERROR "LibAuxid submodule missing! Run: git submodule update --init --recursive")
    endif()
    add_subdirectory(libauxid)
endif()

auxid_setup_project()

set(IAGHI_BACKEND "AUTO" CACHE STRING "Graphics backend (AUTO, VULKAN, WEBGPU, WEBGL2)")
set_property(CACHE IAGHI_BACKEND PROPERTY STRINGS AUTO VULKAN WEBGPU WEBGL2)

if(IAGHI_BACKEND STREQUAL "AUTO")
    if(EMSCRIPTEN)
        set(IAGHI_RESOLVED_BACKEND "WEBGPU")
    else()
        set(IAGHI_RESOLVED_BACKEND "VULKAN")
    endif()
else()
    string(TOUPPER "${IAGHI_BACKEND}" IAGHI_RESOLVED_BACKEND)
endif()

set(IAGHI_BACKEND_VULKAN OFF)
set(IAGHI_BACKEND_WEBGPU OFF)
set(IAGHI_BACKEND_WEBGL2 OFF)
if(IAGHI_RESOLVED_BACKEND MATCHES "^(VULKAN|WEBGPU|WEBGL2)$")
    set(IAGHI_BACKEND_${IAGHI_RESOLVED_BACKEND} ON)
else()
    message(FATAL_ERROR "IAGHI: Unsupported IAGHI_BACKEND '${IAGHI_BACKEND}'. Expected AUTO, VULKAN, WEBGPU, or WEBGL2.")
endif()

message(STATUS "IAGHI: Selected graphics backend: ${IAGHI_RESOLVED_BACKEND}")

option(IAGHI_BUILD_UTILS "Build iaghi.utils" ON)
option(IAGHI_BUILD_UTILS_GLSL "Build GLSL-to-SPIR-V compiler in iaghi.utils" ${IAGHI_BACKEND_VULKAN})
option(IAGHI_BUILD_EXAMPLES "Build examples" ${IAGHI_IS_TOP_LEVEL})
option(IAGHI_BUILD_TESTS "Build the tests (Vulkan and WebGL 2)" ${IAGHI_IS_TOP_LEVEL})

include(cmake/find_deps.cmake)

option(IAGHI_BUILD_SHARED_C "Build the C API as a shared library, for programs of any compiler" ${IAGHI_IS_TOP_LEVEL})

add_subdirectory(src)

if(IAGHI_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif ()

if(IAGHI_BUILD_TESTS AND IAGHI_BACKEND_VULKAN AND IAGHI_BUILD_UTILS_GLSL)
    add_subdirectory(tests)
elseif(IAGHI_BUILD_TESTS AND IAGHI_BACKEND_WEBGL2)
    add_subdirectory(tests/webgl2)
endif()

include(cmake/docs.cmake)
