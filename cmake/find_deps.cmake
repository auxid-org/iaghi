include(FetchContent)

if(IAGHI_BACKEND_VULKAN)
    # Only the headers, because volk loads the driver at run time. Nothing has to be installed for a build.
    FetchContent_Declare(
            vulkan-headers
            GIT_REPOSITORY https://github.com/KhronosGroup/Vulkan-Headers.git
            GIT_TAG        6802bb4733b63ed5efd3adb308a6c885ef180ea1 # vulkan-sdk-1.4.363.0
            SYSTEM
            EXCLUDE_FROM_ALL
    )
    FetchContent_MakeAvailable(vulkan-headers)
    set(VULKAN_HEADERS_INSTALL_DIR "${vulkan-headers_SOURCE_DIR}" CACHE PATH "The Vulkan headers for volk" FORCE)

    FetchContent_Declare(
            volk
            GIT_REPOSITORY https://github.com/zeux/volk.git
            GIT_TAG        54fc0d7a72887cbfc5b030d26897b2b40ac53fb8 # vulkan-sdk-1.4.363.0
            SYSTEM
            EXCLUDE_FROM_ALL
    )

    FetchContent_Declare(
            VulkanMemoryAllocator
            GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git
            GIT_TAG        0f1a757da579831283413295cc7f3b47eb521c77 # v3.5.0
            SYSTEM
            EXCLUDE_FROM_ALL
    )

    FetchContent_MakeAvailable(volk VulkanMemoryAllocator)
endif()

if(IAGHI_BUILD_UTILS)
    FetchContent_Declare(
            STB_CMake
            GIT_REPOSITORY https://github.com/I-A-S/stb-cmake
            GIT_TAG        52c3ff4d11294d8ca944474c9381f7af972a8c03
            OVERRIDE_FIND_PACKAGE
    )

    if(IAGHI_BUILD_UTILS_GLSL)
        FetchContent_Declare(
                spirv-headers
                GIT_REPOSITORY https://github.com/KhronosGroup/SPIRV-Headers.git
                GIT_TAG        04f10f650d514df88b76d25e83db360142c7b174 # vulkan-sdk-1.4.341.0
                SYSTEM
                EXCLUDE_FROM_ALL
        )

        FetchContent_MakeAvailable(STB_CMake spirv-headers)

        FetchContent_Declare(
                spirv-tools
                GIT_REPOSITORY https://github.com/KhronosGroup/SPIRV-Tools.git
                GIT_TAG        fbe4f3ad913c44fe8700545f8ffe35d1382b7093 # v2026.1
                SYSTEM
                EXCLUDE_FROM_ALL
        )
        set(SPIRV_SKIP_TESTS ON CACHE BOOL "" FORCE)
        set(SPIRV_SKIP_EXECUTABLES ON CACHE BOOL "" FORCE)

        FetchContent_MakeAvailable(spirv-tools)

        FetchContent_Declare(
                glslang
                GIT_REPOSITORY https://github.com/KhronosGroup/glslang.git
                GIT_TAG        f0bd0257c308b9a26562c1a30c4748a0219cc951 # vulkan-sdk-1.4.341.0
                SYSTEM
                EXCLUDE_FROM_ALL
        )
        set(GLSLANG_TESTS OFF CACHE BOOL "" FORCE)
        set(ENABLE_CTEST OFF CACHE BOOL "" FORCE)

        FetchContent_MakeAvailable(glslang)
    else()
        FetchContent_MakeAvailable(STB_CMake)
    endif()
endif()

if(IAGHI_BUILD_SANDBOX OR IAGHI_BUILD_EXAMPLES)
    if(NOT TARGET iamath)
        FetchContent_Declare(
                iamath
                GIT_REPOSITORY https://github.com/auxid-org/iamath.git
                GIT_TAG        a53ae578d6d9b08eb16f677418b46bfaae607509
        )
        FetchContent_MakeAvailable(iamath)
    endif()

    if(IAGHI_BACKEND_VULKAN)
        FetchContent_Declare(
                DearImGui_CMake
                GIT_REPOSITORY https://github.com/I-A-S/imgui-cmake
                GIT_TAG        6cc029fb9a0d89424759fe60b680413b1f35bcd4
                OVERRIDE_FIND_PACKAGE
        )

        FetchContent_Declare(
                SDL
                GIT_REPOSITORY https://github.com/libsdl-org/SDL
                GIT_TAG        f00dc919ca35b9756316e86c4777392de442f9b2 # release-3.4.20
                OVERRIDE_FIND_PACKAGE
        )

        FetchContent_MakeAvailable(SDL DearImGui_CMake)
    endif()
endif()
