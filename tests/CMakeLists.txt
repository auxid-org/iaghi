# The tests draw off-screen with a real Vulkan driver (Mesa's lavapipe is enough) and look at the
# pixels. A test also fails if the validation layer has something to say, or if it is not there.
add_executable(iaghi-tests cpp/main.cpp)
target_link_libraries(iaghi-tests PRIVATE IAGHI)
set_target_properties(iaghi-tests PROPERTIES CXX_SCAN_FOR_MODULES ON)

set(IAGHI_TESTS
    formats device two-devices buffers clear triangle indexed instanced indirect
    depth blend texture mip-maps cube-image array-image volume-image
    several-targets render-to-texture frame-bound dynamic-offsets bindless-images
    compute resize errors recording-errors lifetimes utils)

foreach(name IN LISTS IAGHI_TESTS)
    add_test(NAME ${name} COMMAND iaghi-tests ${name})
    set_tests_properties(${name} PROPERTIES
        TIMEOUT 120
        FAIL_REGULAR_EXPRESSION "\\[Validation\\];validation layer .* not found")
endforeach()

# The C API and its wrapper against the shared library. tests/consumer does it with other compilers.
if(TARGET iaghi_shared)
    add_executable(CApi "c/c_api.c")
    set_target_properties(CApi PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
    add_executable(CppWrapper "c/wrapper.cpp")
    foreach(program IN ITEMS CApi CppWrapper)
        target_link_libraries(${program} PRIVATE iaghi_shared)
        target_compile_options(${program} PRIVATE -Wall -Wextra -pedantic -Werror)
        if(WIN32)
            add_custom_command(TARGET ${program} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:${program}> $<TARGET_FILE_DIR:${program}>
                COMMAND_EXPAND_LISTS)
        endif()
        add_test(NAME ${program} COMMAND ${program})
        set_tests_properties(${program} PROPERTIES SKIP_RETURN_CODE 77)
    endforeach()
    if(CMAKE_NM AND NOT WIN32)
        add_test(NAME CApiExports COMMAND ${CMAKE_COMMAND}
            "-DNM=${CMAKE_NM}" "-DLIBRARY=$<TARGET_FILE:iaghi_shared>" "-DDYNAMIC=$<$<PLATFORM_ID:Linux>:-D>"
            "-DHEADER=${CMAKE_CURRENT_LIST_DIR}/../include/iaghi/iaghi.h" -P "${CMAKE_CURRENT_LIST_DIR}/c/exports.cmake")
    endif()
endif()
