# Copyright mzoesch. All rights reserved.

include_guard(_guard)
if(_guard)
    jafg_add_module(JAFG_MODULE_TYPE_SHARED)

    ###############################################################################
    # Hot math that is always optimized. Unoptimized it is too slow even for debugging (e.g., skinning ten thousand
    # vertices took over 20 ms at -O0, sampling and resolving a pose about 1 ms per character). Debug symbols are kept
    # if requested.
    if(JAFG_TARGET_CONFIG STREQUAL JAFG_CONFIG_DEBUG)
        #
        # By default Development already uses -O2, therefore we have to only override this in Debug builds.
        #
        if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
            set_source_files_properties(
                "${CMAKE_CURRENT_SOURCE_DIR}/src/Rhi/Skinning.cpp"
                "${CMAKE_CURRENT_SOURCE_DIR}/src/Rhi/Animation.cpp"
                "${CMAKE_CURRENT_SOURCE_DIR}/src/Rhi/Skeleton.cpp"
                "${CMAKE_CURRENT_SOURCE_DIR}/src/Rhi/UniquePositions.cpp"
                "${CMAKE_CURRENT_SOURCE_DIR}/src/Rhi/MeshCurvature.cpp"
                "${CMAKE_CURRENT_SOURCE_DIR}/src/Rhi/MipMaps.cpp"
                PROPERTIES
                    COMPILE_OPTIONS "-O2" # 03 hinders readability and its performance is comparable to -O2.
                    SKIP_PRECOMPILE_HEADERS ON
                )
        endif()
    endif()

    ###############################################################################
    # Engine only compile time definitions
    if(NOT DEFINED _detail_jafg_version)
        message(FATAL_ERROR "_detail_jafg_version is not defined.")
    endif()

    execute_process(
        COMMAND             git rev-parse --abbrev-ref HEAD
        WORKING_DIRECTORY   ${JAFG_ENGINE_ROOT}
        OUTPUT_VARIABLE     VCS_BRANCH
        OUTPUT_STRIP_TRAILING_WHITESPACE
        )
    if(NOT VCS_BRANCH)
        set(VCS_BRANCH "UnknownVcsBranch")
        set(VCS_REMOTE "UnknownVcsRemote")
        set(VCS_URL "UnknownVcsUrl")
    else()
        execute_process(
            COMMAND             git config --get branch.${VCS_BRANCH}.remote
            WORKING_DIRECTORY   ${JAFG_ENGINE_ROOT}
            OUTPUT_VARIABLE     VCS_REMOTE
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET
            )
        if(NOT VCS_REMOTE)
            set(VCS_REMOTE "UnknownVcsRemote")
            set(VCS_URL "UnknownVcsUrl")
        else()
            execute_process(
                COMMAND             git remote get-url ${VCS_REMOTE}
                WORKING_DIRECTORY   ${JAFG_ENGINE_ROOT}
                OUTPUT_VARIABLE     VCS_URL
                OUTPUT_STRIP_TRAILING_WHITESPACE
                ERROR_QUIET
                )
            if(NOT VCS_URL)
                set(VCS_URL "UnknownVcsUrl")
            endif()
        endif()
    endif()

    execute_process(
        COMMAND             git rev-parse --short HEAD
        WORKING_DIRECTORY   ${JAFG_ENGINE_ROOT}
        OUTPUT_VARIABLE     VCS_REVISION
        OUTPUT_STRIP_TRAILING_WHITESPACE
        )
    if(NOT VCS_REVISION)
        set(VCS_REVISION "UnknownVcsRevision")
    endif()

    execute_process(
        COMMAND             git log -1 --format=%H -- ${JAFG_ENGINE_ROOT}/Config/.ver
        WORKING_DIRECTORY   ${JAFG_ENGINE_ROOT}
        OUTPUT_VARIABLE     PROJECT_VERSION_HASH
        OUTPUT_STRIP_TRAILING_WHITESPACE
        )
    if(PROJECT_VERSION_HASH)
        execute_process(
            COMMAND             git rev-list HEAD --count ${PROJECT_VERSION_HASH}..HEAD
            WORKING_DIRECTORY   ${JAFG_ENGINE_ROOT}
            OUTPUT_VARIABLE     PROJECT_VERSION_REVISION
            OUTPUT_STRIP_TRAILING_WHITESPACE
            )
    else()
        set(PROJECT_VERSION_HASH "0")
    endif()
    if(NOT PROJECT_VERSION_REVISION)
        set(PROJECT_VERSION_REVISION "0")
    endif()

    file(RELATIVE_PATH DETAIL_ENGINE_ROOT_BINARY_PATH "${JAFG_ENGINE_ROOT}" "${CMAKE_BINARY_DIR}")
    if(DETAIL_ENGINE_ROOT_BINARY_PATH MATCHES "(^|[\\/])\.\.([\\/]|$)")
        message(FATAL_ERROR "[${DETAIL_ENGINE_ROOT_BINARY_PATH}]: DETAIL_ENGINE_ROOT_BINARY_PATH is not a valid relative path.")
    endif()

    message(STATUS "DETAIL_ENGINE_VERSION: ${_detail_jafg_version}")
    message(STATUS "DETAIL_ENGINE_VERSION_MAJOR: ${PROJECT_VERSION_MAJOR}")
    message(STATUS "DETAIL_ENGINE_VERSION_MINOR: ${PROJECT_VERSION_MINOR}")
    message(STATUS "DETAIL_ENGINE_VERSION_PATCH: ${PROJECT_VERSION_PATCH}")
    message(STATUS "DETAIL_ENGINE_VERSION_REVISION: ${PROJECT_VERSION_REVISION}")
    message(STATUS "DETAIL_ENGINE_VERSION_HASH: ${PROJECT_VERSION_HASH}")
    message(STATUS "DETAIL_ENGINE_VCS_BRANCH: ${VCS_BRANCH}")
    message(STATUS "DETAIL_ENGINE_VCS_REVISION: ${VCS_REVISION}")

    message(STATUS "DETAIL_ENGINE_VCS_REMOTE: ${VCS_REMOTE}")
    message(STATUS "DETAIL_ENGINE_VCS_UPSTREAM: ${VCS_URL}")
    message(STATUS "DETAIL_ENGINE_HOMEPAGE_URL: ${PROJECT_HOMEPAGE_URL}")

    message(STATUS "DETAIL_ENGINE_ROOT_BINARY_PATH: ${DETAIL_ENGINE_ROOT_BINARY_PATH}")
    message(STATUS "DETAIL_ENGINE_TARGET_PLATFORM: ${JAFG_TARGET_PLATFORM}")
    message(STATUS "DETAIL_ENGINE_TARGET_ARCHITECTURE: ${JAFG_TARGET_ARCHITECTURE}")
    message(STATUS "DETAIL_ENGINE_TARGET_TYPE: ${JAFG_TARGET_TYPE}")
    message(STATUS "DETAIL_ENGINE_TARGET_CONFIGURATION: ${JAFG_TARGET_CONFIG}")

    target_compile_definitions(${_scoped_module_name} PRIVATE
        DETAIL_ENGINE_VERSION="${_detail_jafg_version}"
        DETAIL_ENGINE_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
        DETAIL_ENGINE_VERSION_MINOR=${PROJECT_VERSION_MINOR}
        DETAIL_ENGINE_VERSION_PATCH=${PROJECT_VERSION_PATCH}
        DETAIL_ENGINE_VERSION_REVISION=${PROJECT_VERSION_REVISION}
        DETAIL_ENGINE_VERSION_HASH="${PROJECT_VERSION_HASH}"
        DETAIL_ENGINE_VCS_BRANCH="${VCS_BRANCH}"
        DETAIL_ENGINE_VCS_REVISION="${VCS_REVISION}"

        DETAIL_ENGINE_VCS_REMOTE="${VCS_REMOTE}"
        DETAIL_ENGINE_VCS_UPSTREAM="${VCS_URL}"
        DETAIL_ENGINE_HOMEPAGE_URL="${PROJECT_HOMEPAGE_URL}"

        DETAIL_ENGINE_ROOT_BINARY_PATH="${DETAIL_ENGINE_ROOT_BINARY_PATH}"
        DETAIL_ENGINE_TARGET_PLATFORM="${JAFG_TARGET_PLATFORM}"
        DETAIL_ENGINE_TARGET_ARCHITECTURE="${JAFG_TARGET_ARCHITECTURE}"
        DETAIL_ENGINE_TARGET_TYPE="${JAFG_TARGET_TYPE}"
        DETAIL_ENGINE_TARGET_CONFIGURATION="${JAFG_TARGET_CONFIG}"
        )

    ###############################################################################
    # FastNoise2
    message(STATUS "Fetching FastNoise2...")
    FetchContent_Declare(
        FetchContent_FastNoise2
        GIT_REPOSITORY      https://github.com/Auburn/FastNoise2.git
        GIT_TAG             903c1f2d2f9d53ddce94cd223f32727d9ab3aeaa # v1.1.1
        GIT_PROGRESS        TRUE
        SOURCE_DIR          "${JAFG_ENGINE_ROOT}/Vendor/fastnoise2"
        )
    FetchContent_MakeAvailable(FetchContent_FastNoise2)
    DisableAllWarningsForTarget(FastNoise) # FastNoise2 is an alias of FastNoise
    # SmartNode.cpp uses std::malloc / std::free without including <cstdlib>. libstdc++ pulls it in
    # transitively, libc++ (llvm-mingw) does not.
    if(NOT MSVC)
        target_compile_options(FastNoise PRIVATE "SHELL:-include cstdlib")
    endif()
    # FastSIMD passes a GNU assembler only flag for every MinGW build. It works around GCC not
    # realigning the stack for AVX on Windows; clang neither understands the flag nor needs it.
    if(MINGW AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        get_target_property(_fastsimd_options FastSIMD_FastNoise COMPILE_OPTIONS)
        list(REMOVE_ITEM _fastsimd_options "-Wa,-muse-unaligned-vector-move")
        set_target_properties(FastSIMD_FastNoise PROPERTIES COMPILE_OPTIONS "${_fastsimd_options}")
        unset(_fastsimd_options)
    endif()
    target_link_libraries(${_scoped_module_name} PRIVATE FastNoise2)

    ###############################################################################
    # Freetype
    message(STATUS "Fetching Freetype...")
    FetchContent_Declare(
        FetchContent_Freetype
        GIT_REPOSITORY      https://gitlab.freedesktop.org/freetype/freetype.git
        GIT_TAG             0a0221a1347e2f1e07c395263540026e9a0aa7c7 # VER-2-14-3
        GIT_PROGRESS        TRUE
        SOURCE_DIR          "${JAFG_ENGINE_ROOT}/Vendor/freetype"
        )
    FetchContent_MakeAvailable(FetchContent_Freetype)
    target_link_libraries(${_scoped_module_name} PRIVATE freetype-interface)
    if(NOT TARGET Freetype::Freetype)
        add_library(Freetype::Freetype ALIAS freetype-interface)
    endif()

    ###############################################################################
    # harfbuzz
    message(STATUS "Fetching harfbuzz...")
    FetchContent_Declare(
        FetchContent_Harfbuzz
        GIT_REPOSITORY      https://github.com/harfbuzz/harfbuzz.git
        GIT_TAG             4c2aa804671d7276e8a0eb95da07202ead05c843 # 14.3.0
        GIT_PROGRESS        TRUE
        SOURCE_DIR          "${JAFG_ENGINE_ROOT}/Vendor/harfbuzz"
        )
    FetchContent_MakeAvailable(FetchContent_Harfbuzz)
    target_link_libraries(${_scoped_module_name} PRIVATE harfbuzz)

    ###############################################################################
    # msdfgen
    set(MSDFGEN_CORE_ONLY OFF)
    set(MSDFGEN_BUILD_STANDALONE OFF)
    set(MSDFGEN_USE_VCPKG OFF)
    set(MSDFGEN_USE_SKIA OFF)
    set(MSDFGEN_DISABLE_SVG ON)
    set(MSDFGEN_DISABLE_PNG ON)
    message(STATUS "Fetching msdfgen...")
    FetchContent_Declare(
        FetchContent_MsdfGen
        GIT_REPOSITORY      https://github.com/Chlumsky/msdfgen.git
        GIT_TAG             1874bcf7d9624ccc85b4bc9a85d78116f690f35b # v1.13
        GIT_PROGRESS        TRUE
        SOURCE_DIR          "${JAFG_ENGINE_ROOT}/Vendor/msdfgen"
        )
    FetchContent_MakeAvailable(FetchContent_MsdfGen)
    target_link_libraries(${_scoped_module_name} PRIVATE msdfgen-core)
    target_link_libraries(${_scoped_module_name} PRIVATE msdfgen-ext)

    ###############################################################################
    # msdf-adtlas-gen
    set(MSDF_ATLAS_BUILD_STANDALONE OFF)
    set(MSDF_ATLAS_USE_VCPKG OFF)
    set(MSDF_ATLAS_USE_SKIA OFF)
    set(MSDF_ATLAS_MSDFGEN_EXTERNAL ON)
    message(STATUS "Fetching msdf-adtlas-gen...")
    FetchContent_Declare(
        FetchContent_MsdfAtlasGen
        GIT_REPOSITORY      https://github.com/Chlumsky/msdf-atlas-gen.git
        GIT_TAG             2ede254314a2512252a225fa6c975948d6af559a # v1.4
        GIT_PROGRESS        TRUE
        SOURCE_DIR          "${JAFG_ENGINE_ROOT}/Vendor/msdf-atlas-gen"
        )
    FetchContent_MakeAvailable(FetchContent_MsdfAtlasGen)
    target_link_libraries(${_scoped_module_name} PRIVATE msdf-atlas-gen)

    ###############################################################################
    # Glfw3
    message(STATUS "Fetching Glfw3...")
    FetchContent_Declare(
        FetchContent_Glfw3
        GIT_REPOSITORY      https://github.com/glfw/glfw.git
        GIT_TAG             d9d6f0f1f967807ffade6598ea9a631ebaf37a56 # 3.5.1
        GIT_PROGRESS        TRUE
        SOURCE_DIR          "${JAFG_ENGINE_ROOT}/Vendor/glfw3"
        )
    FetchContent_MakeAvailable(FetchContent_Glfw3)
    target_link_libraries(${_scoped_module_name} PUBLIC glfw ${GLFW_LIBRARIES})

    ###############################################################################
    # Vulkan
    find_package(Vulkan REQUIRED)
    target_link_libraries(${_scoped_module_name} PUBLIC Vulkan::Vulkan)

    ###############################################################################
    # Sqlite3
    message(STATUS "Fetching Sqlite3...")
    FetchContent_Declare(
        FetchContent_Sqlite3
        GIT_REPOSITORY      https://github.com/mzoesch/S-Jafg-Sqlite3-Amalgamation
        GIT_TAG             0a254b4a7324babba447618edb67b10e6fd2be4f # Latest as of 2026-08-07
        GIT_PROGRESS        TRUE
        SOURCE_DIR          "${JAFG_ENGINE_ROOT}/Vendor/sqlite3"
        )
    FetchContent_MakeAvailable(FetchContent_Sqlite3)
    target_link_libraries(${_scoped_module_name} PUBLIC jafg_sqlite3_amalgamation)

    ###############################################################################
    # Vma
    message(STATUS "Fetching Vma...")
    FetchContent_Declare(
        FetchContent_Vma
        GIT_REPOSITORY      https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git
        GIT_TAG             3aa921224c154a0d2c43912bc88e1c42ce1f7607 # v3.4.0
        GIT_PROGRESS        TRUE
        SOURCE_DIR          "${JAFG_ENGINE_ROOT}/Vendor/vma"
        )
    FetchContent_MakeAvailable(FetchContent_Vma)
    target_link_libraries(${_scoped_module_name} PUBLIC GPUOpen::VulkanMemoryAllocator)

    ###############################################################################
    # Glm
    message(STATUS "Fetching GLM...")
    FetchContent_Declare(
        FetchContent_Glm
        GIT_REPOSITORY      https://github.com/g-truc/glm
        GIT_TAG             8d1fd52e5ab5590e2c81768ace50c72bae28f2ed # 1.0.3
        GIT_PROGRESS        TRUE
        SOURCE_DIR          "${JAFG_ENGINE_ROOT}/Vendor/glm"
        )
    FetchContent_MakeAvailable(FetchContent_Glm)
    target_include_directories(${_scoped_module_name} PUBLIC ${fetchcontent_glm_SOURCE_DIR})

    ###############################################################################
    # Nlohmann JSON
    message(STATUS "Fetching Nlohmann JSON...")
    FetchContent_Declare(
        FetchContent_NlohmannJson
        GIT_REPOSITORY      https://github.com/nlohmann/json
        GIT_TAG             55f93686c01528224f448c19128836e7df245f72 # v3.12.0
        GIT_PROGRESS        TRUE
        SOURCE_DIR          "${JAFG_ENGINE_ROOT}/Vendor/nlohmannjson"
        )
    FetchContent_MakeAvailable(FetchContent_NlohmannJson)
    target_include_directories(${_scoped_module_name} PUBLIC ${fetchcontent_nlohmannjson_SOURCE_DIR}/include)

    ###############################################################################
    # Stb
    message(STATUS "Fetching Stb...")
    FetchContent_Declare(
        FetchContent_Stb
        GIT_REPOSITORY      https://github.com/nothings/stb
        GIT_TAG             2c980bb59875b0d32144a71867fbdebb2f77cd20 # Latest as of 2026-08-07
        GIT_PROGRESS        TRUE
        SOURCE_DIR          "${JAFG_ENGINE_ROOT}/Vendor/stb"
        )
    FetchContent_MakeAvailable(FetchContent_Stb)
    target_include_directories(${_scoped_module_name} PUBLIC ${fetchcontent_stb_SOURCE_DIR})

    ###############################################################################
    # http
    message(STATUS "Fetching cpp-httplib...")
    FetchContent_Declare(
        FetchContent_httplib
        GIT_REPOSITORY      https://github.com/yhirose/cpp-httplib
        GIT_TAG             095a5c1caf9e467ff840ee2ffd19be1a7852203b # v0.52.0
        GIT_PROGRESS        TRUE
        SOURCE_DIR          "${JAFG_ENGINE_ROOT}/Vendor/httplib"
        )
    FetchContent_MakeAvailable(FetchContent_httplib)
    target_include_directories(${_scoped_module_name} PRIVATE ${fetchcontent_httplib_SOURCE_DIR})

    ###############################################################################
    # nativefiledialog-extended
    message(STATUS "Fetching nativefiledialog-extended...")
    FetchContent_Declare(
        FetchContent_nativefiledialog_extended
        GIT_REPOSITORY      https://github.com/btzy/nativefiledialog-extended.git
        GIT_TAG             fc168e8605bfa51aaec22ab0c4e46b9de665a437 # v1.3.0
        GIT_PROGRESS        TRUE
        SOURCE_DIR          "${JAFG_ENGINE_ROOT}/Vendor/nativefiledialog-extended"
        )
    FetchContent_MakeAvailable(FetchContent_nativefiledialog_extended)
    target_link_libraries(${_scoped_module_name} PRIVATE nfd)

    ###############################################################################
    # tinyobjloader
    message(STATUS "Fetching tinyobjloader...")
    FetchContent_Declare(
        FetchContent_tinyobjloader
        GIT_REPOSITORY      https://github.com/tinyobjloader/tinyobjloader
        GIT_TAG             2945a967c5303b2c8c14174117c45f3302591150 # v2.0.0rc13
        GIT_PROGRESS        TRUE
        SOURCE_DIR          "${JAFG_ENGINE_ROOT}/Vendor/tinyobjloader"
        )
    FetchContent_MakeAvailable(FetchContent_tinyobjloader)
    target_include_directories(${_scoped_module_name} PRIVATE ${fetchcontent_tinyobjloader_SOURCE_DIR})

    ###############################################################################
    # tinygltf
    message(STATUS "Fetching tinygltf...")
    set(TINYGLTF3_BUILD_TESTS OFF)
    set(TINYGLTF3_INSTALL OFF)
    message(STATUS "TINYGLTF3_BUILD_TESTS: ${TINYGLTF3_BUILD_TESTS}")
    message(STATUS "TINYGLTF3_INSTALL: ${TINYGLTF3_INSTALL}")
    FetchContent_Declare(
        FetchContent_tinygltf
        GIT_REPOSITORY      https://github.com/syoyo/tinygltf.git
        GIT_TAG             0d9ce1a9561688c6c6e7471430d15a50a0b15f1a # v3.0.1
        GIT_PROGRESS        TRUE
        SOURCE_DIR          "${JAFG_ENGINE_ROOT}/Vendor/tinygltf"
        )
    FetchContent_MakeAvailable(FetchContent_tinygltf)
    target_include_directories(${_scoped_module_name} PRIVATE ${fetchcontent_tinygltf_SOURCE_DIR})

    ###############################################################################
    # jolt
    message(STATUS "Fetching jolt...")
    jafg_hint_debug_symbols(JoltPhysics_GENERATE_DEBUG_SYMBOLS)
    message(STATUS "JoltPhysics_GENERATE_DEBUG_SYMBOLS: ${JoltPhysics_GENERATE_DEBUG_SYMBOLS}")
    option(JoltPhysics_USE_ASSERTIONS_IN_DISTRIBUTION "Enable assertions in distribution builds for the physics engine." OFF)
    message(STATUS "JoltPhysics_USE_ASSERTIONS_IN_DISTRIBUTION: ${JoltPhysics_USE_ASSERTIONS_IN_DISTRIBUTION}")
    if(JAFG_TARGET_CONFIG STREQUAL JAFG_CONFIG_SHIPPING)
        if(JoltPhysics_USE_ASSERTIONS_IN_DISTRIBUTION)
            set(JoltPhysics_USE_ASSERTS ON)
        else()
            set(JoltPhysics_USE_ASSERTS OFF)
        endif()
    else()
        set(JoltPhysics_USE_ASSERTS ON)
    endif()
    message(STATUS "JoltPhysics_USE_ASSERTS: ${JoltPhysics_USE_ASSERTS}")
    option(JoltPhysics_DOUBLE_PRECISION "Enable double precision for the physics engine." OFF)
    message(STATUS "JoltPhysics_DOUBLE_PRECISION: ${JoltPhysics_DOUBLE_PRECISION}")
    option(JoltPhysics_CROSS_PLATFORM_DETERMINISTIC "Enable cross-platform deterministic mode for the physics engine." OFF)
    message(STATUS "JoltPhysics_CROSS_PLATFORM_DETERMINISTIC: ${JoltPhysics_CROSS_PLATFORM_DETERMINISTIC}")
    if((JAFG_TARGET_CONFIG STREQUAL JAFG_CONFIG_DEBUG) OR (JAFG_TARGET_CONFIG STREQUAL JAFG_CONFIG_DEVELOPMENT))
        if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
            # When turning this on, in Debug and Release mode, the library will emit extra code to ensure that the 4th component of a 3-vector is kept the same as the 3rd component
            # and will enable floating point exceptions during simulation to detect divisions by zero.
            # Note that this currently only works using MSVC. Clang turns Float2 into a SIMD vector sometimes causing floating point exceptions (the option is ignored).
            set(JoltPhysics_FLOATING_POINT_EXCEPTIONS_ENABLED ON)
        else()
            set(JoltPhysics_FLOATING_POINT_EXCEPTIONS_ENABLED OFF)
        endif()
    else()
        set(JoltPhysics_FLOATING_POINT_EXCEPTIONS_ENABLED OFF)
    endif()
    message(STATUS "JoltPhysics_FLOATING_POINT_EXCEPTIONS_ENABLED: ${JoltPhysics_FLOATING_POINT_EXCEPTIONS_ENABLED}")
    option(JoltPhysics_USE_32_OBJECT_LAYER_BITS "Use 32 object layer bits instead of 16 for the physics engine." OFF)
    message(STATUS "JoltPhysics_USE_32_OBJECT_LAYER_BITS: ${JoltPhysics_USE_32_OBJECT_LAYER_BITS}")
    if(JoltPhysics_USE_32_OBJECT_LAYER_BITS)
        set(JoltPhysics_OBJECT_LAYER_BITS 32)
    else()
        set(JoltPhysics_OBJECT_LAYER_BITS 16)
    endif()
    message(STATUS "JoltPhysics_OBJECT_LAYER_BITS: ${JoltPhysics_OBJECT_LAYER_BITS}")

    option(JoltPhysics_TRACK_BROADPHASE_STATS "Enable tracking of broadphase statistics for the physics engine." OFF)
    message(STATUS "JoltPhysics_TRACK_BROADPHASE_STATS: ${JoltPhysics_TRACK_BROADPHASE_STATS}")
    option(JoltPhysics_TRACK_NARROWPHASE_STATS "Enable tracking of narrowphase statistics for the physics engine." OFF)
    message(STATUS "JoltPhysics_TRACK_NARROWPHASE_STATS: ${JoltPhysics_TRACK_NARROWPHASE_STATS}")
    option(JoltPhysics_TRACK_SIMULATION_STATS "Enable tracking of simulation statistics for the physics engine." OFF)
    message(STATUS "JoltPhysics_TRACK_SIMULATION_STATS: ${JoltPhysics_TRACK_SIMULATION_STATS}")

    option(JoltPhysics_DEBUG_RENDERER_IN_DISTRIBUTION "Enable debug renderer in distribution builds for the physics engine." OFF)
    message(STATUS "JoltPhysics_DEBUG_RENDERER_IN_DISTRIBUTION: ${JoltPhysics_DEBUG_RENDERER_IN_DISTRIBUTION}")
    option(JoltPhysics_PROFILER_IN_DISTRIBUTION "Enable profiler in distribution builds for the physics engine." OFF)
    message(STATUS "JoltPhysics_PROFILER_IN_DISTRIBUTION: ${JoltPhysics_PROFILER_IN_DISTRIBUTION}")

    if(JoltPhysics_USE_ASSERTS)
        set(JoltPhysics_USE_ASSERTS_v 1)
    else()
        set(JoltPhysics_USE_ASSERTS_v 0)
    endif()
    if(JoltPhysics_DOUBLE_PRECISION)
        set(JoltPhysics_DOUBLE_PRECISION_v 1)
    else()
        set(JoltPhysics_DOUBLE_PRECISION_v 0)
    endif()
    if(JoltPhysics_CROSS_PLATFORM_DETERMINISTIC)
        set(JoltPhysics_CROSS_PLATFORM_DETERMINISTIC_v 1)
    else()
        set(JoltPhysics_CROSS_PLATFORM_DETERMINISTIC_v 0)
    endif()
    if(JoltPhysics_FLOATING_POINT_EXCEPTIONS_ENABLED)
        set(JoltPhysics_FLOATING_POINT_EXCEPTIONS_ENABLED_v 1)
    else()
        set(JoltPhysics_FLOATING_POINT_EXCEPTIONS_ENABLED_v 0)
    endif()
    if(JoltPhysics_TRACK_BROADPHASE_STATS)
        set(JoltPhysics_TRACK_BROADPHASE_STATS_v 1)
    else()
        set(JoltPhysics_TRACK_BROADPHASE_STATS_v 0)
    endif()
    if(JoltPhysics_TRACK_NARROWPHASE_STATS)
        set(JoltPhysics_TRACK_NARROWPHASE_STATS_v 1)
    else()
        set(JoltPhysics_TRACK_NARROWPHASE_STATS_v 0)
    endif()
    if(JoltPhysics_TRACK_SIMULATION_STATS)
        set(JoltPhysics_TRACK_SIMULATION_STATS_v 1)
    else()
        set(JoltPhysics_TRACK_SIMULATION_STATS_v 0)
    endif()
    if(JoltPhysics_DEBUG_RENDERER_IN_DISTRIBUTION)
        set(JoltPhysics_DEBUG_RENDERER_IN_DISTRIBUTION_v 1)
    else()
        set(JoltPhysics_DEBUG_RENDERER_IN_DISTRIBUTION_v 0)
    endif()
    if(JoltPhysics_PROFILER_IN_DISTRIBUTION)
        set(JoltPhysics_PROFILER_IN_DISTRIBUTION_v 1)
    else()
        set(JoltPhysics_PROFILER_IN_DISTRIBUTION_v 0)
    endif()
    target_compile_definitions(${_scoped_module_name} PRIVATE
        JoltPhysics_USE_ASSERTS=${JoltPhysics_USE_ASSERTS_v}
        JoltPhysics_DOUBLE_PRECISION=${JoltPhysics_DOUBLE_PRECISION_v}
        JoltPhysics_CROSS_PLATFORM_DETERMINISTIC=${JoltPhysics_CROSS_PLATFORM_DETERMINISTIC_v}
        JoltPhysics_FLOATING_POINT_EXCEPTIONS_ENABLED=${JoltPhysics_FLOATING_POINT_EXCEPTIONS_ENABLED_v}
        JoltPhysics_OBJECT_LAYER_BITS=${JoltPhysics_OBJECT_LAYER_BITS}
        JoltPhysics_TRACK_BROADPHASE_STATS=${JoltPhysics_TRACK_BROADPHASE_STATS_v}
        JoltPhysics_TRACK_NARROWPHASE_STATS=${JoltPhysics_TRACK_NARROWPHASE_STATS_v}
        JoltPhysics_TRACK_SIMULATION_STATS=${JoltPhysics_TRACK_SIMULATION_STATS_v}
        JoltPhysics_DEBUG_RENDERER_IN_DISTRIBUTION=${JoltPhysics_DEBUG_RENDERER_IN_DISTRIBUTION_v}
        JoltPhysics_PROFILER_IN_DISTRIBUTION=${JoltPhysics_PROFILER_IN_DISTRIBUTION_v}
        )
    target_compile_definitions(${_scoped_module_name} PUBLIC
        JAFG_PHYSICS_LAYER_BITS=${JoltPhysics_OBJECT_LAYER_BITS}
        )

    if(JAFG_TARGET_PLATFORM STREQUAL JAFG_PLATFORM_LINUX)
        set(JoltPhysics_LIB "${CMAKE_CURRENT_BINARY_DIR}/joltPhysics/src/joltPhysics-build/libJolt.a")
    elseif(JAFG_TARGET_PLATFORM STREQUAL JAFG_PLATFORM_WINDOWS)
        if(MSVC)
            set(JoltPhysics_LIB "${CMAKE_CURRENT_BINARY_DIR}/joltPhysics/src/joltPhysics-build/Debug/Jolt.lib")
        else()
            set(JoltPhysics_LIB "${CMAKE_CURRENT_BINARY_DIR}/joltPhysics/src/joltPhysics-build/libJolt.a")
        endif()
    else()
        message(FATAL_ERROR "Missing implementation for platform [${JAFG_TARGET_PLATFORM}].")
    endif()
    message(STATUS "JoltPhysics_LIB: ${JoltPhysics_LIB}")

    # An external project configures on its own and would otherwise build for the host when cross compiling.
    #
    # Like the hot math above, Jolt is too slow unoptimized even for debugging (e.g., the convex hull of a mesh with
    # 2.5 million vertices took 4.3 s at -O0 and 0.17 s at -O2). Jolt stays in its Debug configuration, so that its
    # defines (no NDEBUG, therefore JPH_DEBUG) still match what the engine sees in the Jolt headers. Only the
    # optimization level changes. Assertions and debug symbols are kept.
    #
    option(JoltPhysics_OPTIMIZE_IN_DEBUG "Compile the physics engine with -O2 in debug builds." ON)
    message(STATUS "JoltPhysics_OPTIMIZE_IN_DEBUG: ${JoltPhysics_OPTIMIZE_IN_DEBUG}")
    set(JoltPhysics_CXX_FLAGS_ARGS "-DOVERRIDE_CXX_FLAGS=ON")
    if(JoltPhysics_OPTIMIZE_IN_DEBUG AND (JAFG_TARGET_CONFIG STREQUAL JAFG_CONFIG_DEBUG) AND (NOT MSVC))
        #
        # Overriding would reset CMAKE_CXX_FLAGS_DEBUG to nothing (-O0). Debug symbols are added by Jolt itself
        # (GENERATE_DEBUG_SYMBOLS). At -O2, GCC reports a false positive -Warray-bounds in Jolt/Math/Vector.h (from
        # MassProperties.cpp), and Jolt compiles with -Werror.
        #
        # Jolt compiles with -ffp-contract=fast. Optimized, the compiler then fuses multiplications and additions into
        # FMAs differently wherever an inline function is inlined. But with JPH_DEBUG, Jolt asserts that bounds
        # computed in different places are bitwise equal (Body::ValidateCachedBounds), and that fails after a few
        # simulation steps. Without contraction every operation is rounded on its own and the results are the same
        # everywhere. Jolt's explicit FMA intrinsics are kept (like Jolt does itself for deterministic builds).
        #
        set(JoltPhysics_CXX_FLAGS_ARGS
            "-DOVERRIDE_CXX_FLAGS=OFF"
            "-DCMAKE_CXX_FLAGS_DEBUG=-O2 -ffp-contract=off -Wno-array-bounds"
            )
    endif()
    message(STATUS "JoltPhysics_CXX_FLAGS_ARGS: ${JoltPhysics_CXX_FLAGS_ARGS}")

    #
    # The instruction sets Jolt is compiled with. Jolt's inline functions (e.g., its vector math) differ by them, so the
    # engine has to compile the Jolt headers with the same ones (see the imported Jolt target below). Otherwise every
    # such inline function has two different definitions (an ODR violation), and which one runs depends on what the
    # compiler inlined and which copy the linker kept.
    #
    set(JoltPhysics_INSTRUCTION_SETS SSE4_1 SSE4_2 AVX AVX2 LZCNT TZCNT F16C FMADD)
    message(STATUS "JoltPhysics_INSTRUCTION_SETS: ${JoltPhysics_INSTRUCTION_SETS}")
    set(JoltPhysics_INSTRUCTION_SET_ARGS "")
    foreach(_set IN ITEMS SSE4_1 SSE4_2 AVX AVX2 AVX512 LZCNT TZCNT F16C FMADD)
        if(_set IN_LIST JoltPhysics_INSTRUCTION_SETS)
            list(APPEND JoltPhysics_INSTRUCTION_SET_ARGS "-DUSE_${_set}=ON")
        else()
            list(APPEND JoltPhysics_INSTRUCTION_SET_ARGS "-DUSE_${_set}=OFF")
        endif()
    endforeach()

    set(JoltPhysics_TOOLCHAIN_ARGS "")
    if(CMAKE_CROSSCOMPILING AND (JAFG_TARGET_PLATFORM STREQUAL JAFG_PLATFORM_WINDOWS))
        list(APPEND JoltPhysics_TOOLCHAIN_ARGS "-DCMAKE_TOOLCHAIN_FILE=${JAFG_ENGINE_ROOT}/CMake/mingw-ucrt.toolchain.cmake")
    endif()

    ExternalProject_Add(
        joltPhysics
        GIT_REPOSITORY      https://github.com/jrouwe/JoltPhysics
        GIT_TAG             e77f175595e64cb44218cc9d9d56fc365ad0e36a # v5.6.0
        GIT_PROGRESS        TRUE
        SOURCE_DIR          "${JAFG_ENGINE_ROOT}/Vendor/joltPhysics"
        SOURCE_SUBDIR       "Build"

        PREFIX              "${CMAKE_CURRENT_BINARY_DIR}/joltPhysics"

        CMAKE_ARGS
            ${JoltPhysics_TOOLCHAIN_ARGS}
            -DCMAKE_POSITION_INDEPENDENT_CODE=ON

            -DCMAKE_CXX_STANDARD=17
            -DCMAKE_CXX_STANDARD_REQUIRED=ON
            -DCMAKE_CXX_EXTENSIONS=OFF
            -DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}
            -DUSE_ASSERTS=${JoltPhysics_USE_ASSERTS}
            -DDOUBLE_PRECISION=${JoltPhysics_DOUBLE_PRECISION}
            -DGENERATE_DEBUG_SYMBOLS=${JoltPhysics_GENERATE_DEBUG_SYMBOLS}
            ${JoltPhysics_CXX_FLAGS_ARGS}
            -DCROSS_PLATFORM_DETERMINISTIC=${JoltPhysics_CROSS_PLATFORM_DETERMINISTIC}
            -DINTERPROCEDURAL_OPTIMIZATION=ON
            -DFLOATING_POINT_EXCEPTIONS_ENABLED=${JoltPhysics_FLOATING_POINT_EXCEPTIONS_ENABLED}
            -DCPP_EXCEPTIONS_ENABLED=OFF
            -DCPP_RTTI_ENABLED=OFF
            -DOBJECT_LAYER_BITS=${JoltPhysics_OBJECT_LAYER_BITS}

            ${JoltPhysics_INSTRUCTION_SET_ARGS}

            -DUSE_WASM_SIMD=OFF
            -DJPH_USE_WASM64=OFF

            -DENABLE_ALL_WARNINGS=ON

            -DTRACK_BROADPHASE_STATS=${JoltPhysics_TRACK_BROADPHASE_STATS}
            -DTRACK_NARROWPHASE_STATS=${JoltPhysics_TRACK_NARROWPHASE_STATS}
            -DJPH_TRACK_SIMULATION_STATS=${JoltPhysics_TRACK_SIMULATION_STATS}

            -DDEBUG_RENDERER_IN_DEBUG_AND_RELEASE=ON
            -DDEBUG_RENDERER_IN_DISTRIBUTION=${JoltPhysics_DEBUG_RENDERER_IN_DISTRIBUTION}
            -DPROFILER_IN_DEBUG_AND_RELEASE=ON
            -DPROFILER_IN_DISTRIBUTION=${JoltPhysics_PROFILER_IN_DISTRIBUTION}

            -DJPH_USE_EXTERNAL_PROFILE=OFF
            -DDISABLE_CUSTOM_ALLOCATOR=OFF
            -DUSE_STD_VECTOR=OFF

            -DENABLE_OBJECT_STREAM=OFF
            -DENABLE_INSTALL=OFF

            -DJPH_USE_DX12=OFF
            -DJPH_USE_VK=OFF
            -DJPH_USE_MTL=OFF
            -DJPH_USE_CPU_COMPUTE=OFF
            -DJPH_SHADER_DEBUG_SYMBOLS=OFF
            -DJPH_SHADER_OPTIMIZATION=ON

        BUILD_BYPRODUCTS
            "${JoltPhysics_LIB}"

        INSTALL_COMMAND ""
        )
    add_library(Jolt STATIC IMPORTED GLOBAL)
    set_target_properties(Jolt PROPERTIES
        IMPORTED_LOCATION "${JoltPhysics_LIB}"
        INTERFACE_INCLUDE_DIRECTORIES "${JAFG_ENGINE_ROOT}/Vendor/joltPhysics"
        )
    #
    # Jolt's own CMake target would carry the instruction set defines and compiler flags to its users (see
    # EMIT_X86_INSTRUCTION_SET_DEFINITIONS and the flags after it in Vendor/joltPhysics/Jolt/Jolt.cmake). This imported
    # target mirrors them. They apply to the whole engine, because the precompiled header has to match every translation
    # unit, and Jolt already requires these instruction sets at runtime anyway. Under Emscripten Jolt uses none.
    #
    if(NOT (JAFG_TARGET_PLATFORM STREQUAL JAFG_PLATFORM_WASM))
        set(_jolt_sets ${JoltPhysics_INSTRUCTION_SETS})
        if(JoltPhysics_CROSS_PLATFORM_DETERMINISTIC)
            list(REMOVE_ITEM _jolt_sets FMADD)
        endif()

        set(_jolt_definitions "")
        foreach(_set IN LISTS _jolt_sets)
            list(APPEND _jolt_definitions "JPH_USE_${_set}")
        endforeach()

        set(_jolt_options "")
        if(MSVC)
            if("AVX512" IN_LIST _jolt_sets)
                list(APPEND _jolt_options "/arch:AVX512")
            elseif("AVX2" IN_LIST _jolt_sets)
                list(APPEND _jolt_options "/arch:AVX2")
            elseif("AVX" IN_LIST _jolt_sets)
                list(APPEND _jolt_options "/arch:AVX")
            endif()
        else()
            if("AVX512" IN_LIST _jolt_sets)
                list(APPEND _jolt_options -mavx512f -mavx512vl -mavx512dq -mavx2 -mbmi -mpopcnt -mlzcnt -mf16c)
            elseif("AVX2" IN_LIST _jolt_sets)
                list(APPEND _jolt_options -mavx2 -mbmi -mpopcnt -mlzcnt -mf16c)
            elseif("AVX" IN_LIST _jolt_sets)
                list(APPEND _jolt_options -mavx -mpopcnt)
            elseif("SSE4_2" IN_LIST _jolt_sets)
                list(APPEND _jolt_options -msse4.2 -mpopcnt)
            elseif("SSE4_1" IN_LIST _jolt_sets)
                list(APPEND _jolt_options -msse4.1)
            else()
                list(APPEND _jolt_options -msse2)
            endif()
            if("LZCNT" IN_LIST _jolt_sets)
                list(APPEND _jolt_options -mlzcnt)
            endif()
            if("TZCNT" IN_LIST _jolt_sets)
                list(APPEND _jolt_options -mbmi)
            endif()
            if("F16C" IN_LIST _jolt_sets)
                list(APPEND _jolt_options -mf16c)
            endif()
            if("FMADD" IN_LIST _jolt_sets)
                list(APPEND _jolt_options -mfma)
            endif()
            list(APPEND _jolt_options -mfpmath=sse)
        endif()
        list(REMOVE_DUPLICATES _jolt_options)

        message(STATUS "Jolt interface definitions: ${_jolt_definitions}")
        message(STATUS "Jolt interface options: ${_jolt_options}")
        set_property(TARGET Jolt APPEND PROPERTY INTERFACE_COMPILE_DEFINITIONS ${_jolt_definitions})
        set_property(TARGET Jolt APPEND PROPERTY INTERFACE_COMPILE_OPTIONS ${_jolt_options})
    endif()
    add_dependencies(Jolt joltPhysics)
    target_link_libraries(${_scoped_module_name} PRIVATE Jolt)

    ###############################################################################
    # slang
    message(STATUS "Fetching slang...")
    set(SLANG_VERSION "2026.11")
    function(_DownalodSlang _fldr _archive _url)
        if(NOT EXISTS "${_archive}")
            message(STATUS "Downloading Slang from [${_url}] to [${_archive}]...")
            file(DOWNLOAD
                "${_url}"
                "${_archive}"
                SHOW_PROGRESS
                STATUS DOWNLOAD_STATUS
                )
            list(GET DOWNLOAD_STATUS 0 DOWNLOAD_RESULT)
            if(NOT DOWNLOAD_RESULT EQUAL 0)
                message(FATAL_ERROR "Failed to download slang from [${_url}].")
            endif()
        else()
            message(STATUS "Slang archive already exists at [${_archive}].")
        endif()
        set(_dst_slang_extraction_dir "${JAFG_ENGINE_ROOT}/Vendor/${_fldr}")
        if(NOT EXISTS "${_dst_slang_extraction_dir}/LICENSE")
            file(MAKE_DIRECTORY "${_dst_slang_extraction_dir}")
            execute_process(
                COMMAND ${CMAKE_COMMAND} -E tar xzf "${_archive}"
                WORKING_DIRECTORY "${_dst_slang_extraction_dir}"
                )
        else()
            message(STATUS "Slang already extracted for OS [${_fldr}] at [${_dst_slang_extraction_dir}].")
        endif()
    endfunction()
    _DownalodSlang(
        "slang-${SLANG_VERSION}-win-x86_64"
        "${JAFG_ENGINE_ROOT}/Vendor/slang-${SLANG_VERSION}-win-x86_64.zip"
        "https://github.com/shader-slang/slang/releases/download/v${SLANG_VERSION}/slang-${SLANG_VERSION}-windows-x86_64.zip"
        )
    _DownalodSlang(
        "slang-${SLANG_VERSION}-lnx-x86_64"
        "${JAFG_ENGINE_ROOT}/Vendor/slang-${SLANG_VERSION}-lnx-x86_64.zip"
        "https://github.com/shader-slang/slang/releases/download/v${SLANG_VERSION}/slang-${SLANG_VERSION}-linux-x86_64.zip"
        )

    ###############################################################################
    # tracy
    message(STATUS "Fetching tracy...")
    FetchContent_Declare(
        FetchContent_Tracy
        GIT_REPOSITORY          https://github.com/wolfpld/tracy.git
        GIT_TAG                 30997d5ca6bb632cc10807a1da8a6d3de0aeeb3c # v0.14.1
        GIT_PROGRESS            TRUE
        SOURCE_DIR              "${JAFG_ENGINE_ROOT}/Vendor/tracy"
        )
    FetchContent_MakeAvailable(FetchContent_Tracy)
    target_include_directories(${_scoped_module_name} PUBLIC "${fetchcontent_tracy_SOURCE_DIR}/public")
    if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
        set(tracy_compiled_profiler "${JAFG_ENGINE_ROOT}/Temp/tracy/tracy-profiler")
    else()
        message(FATAL_ERROR "Missing implementation for platform [${CMAKE_HOST_SYSTEM_NAME}].")
    endif()
    if(NOT EXISTS "${tracy_compiled_profiler}")
        message(STATUS "Compiling tracy profiler...")
        execute_process(
            COMMAND             ${CMAKE_COMMAND} -B Temp/tracy -S Vendor/tracy/profiler --preset release
            WORKING_DIRECTORY   "${JAFG_ENGINE_ROOT}"
            RESULT_VARIABLE     error_code
            OUTPUT_VARIABLE     output
            OUTPUT_STRIP_TRAILING_WHITESPACE
            )
        if(output)
            message(STATUS "Tracy:\n${output}")
        endif()
        if(error_code)
            message(FATAL_ERROR "Failed to configure tracy profiler.")
        endif()
        set(output "")
        execute_process(
            COMMAND             "${CMAKE_COMMAND}" --build Temp/tracy
            WORKING_DIRECTORY   "${JAFG_ENGINE_ROOT}"
            RESULT_VARIABLE     error_code
            OUTPUT_VARIABLE     output
            OUTPUT_STRIP_TRAILING_WHITESPACE
            )
        if(output)
            message(STATUS "Tracy:\n${output}")
        endif()
        if(error_code)
            message(FATAL_ERROR "Failed to build tracy profiler.")
        endif()
        if(NOT EXISTS "${tracy_compiled_profiler}")
            message(FATAL_ERROR "Failed to compile tracy profiler.")
        endif()
    else()
        message(STATUS "[${tracy_compiled_profiler}]: Nothing to do.")
    endif()
    unspecified_preference(DETAIL_JAFG_STATS_PROFILER "The profiler for jafg. Default is [Temp/tracy/tracy-profiler].")
    add_preference_if_specified_or(DETAIL_JAFG_STATS_PROFILER "Temp/tracy/tracy-profiler")

    ###############################################################################
    # Content
    message(STATUS "Including jafg content...")
    option(JAFG_SKIP_CONTENT_INITIALIZATION "Whether to not check for content lfs integrity and download content. Default [Off]." OFF)
    message(STATUS "JAFG_SKIP_CONTENT_INITIALIZATION: ${JAFG_SKIP_CONTENT_INITIALIZATION}")
    if(JAFG_SKIP_CONTENT_INITIALIZATION)
        if(NOT DEFINED JAFG_CONTENT_VERSION)
            set(JAFG_CONTENT_VERSION "v${_detail_jafg_version}")
        endif()
        set(JAFG_ENGINE_CONTENT_DIR "${JAFG_ENGINE_ROOT}/Content" CACHE STRING "Local content directory for Jafg content files (Engine only).")
        set(JAFG_REMOTE_CONTENT_SERVER "https://api.zoeschinger.com/get-jafg-content/${JAFG_CONTENT_VERSION}" CACHE STRING "Remote content server URL for Jafg content files.")
        message(STATUS "JAFG_CONTENT_VERSION: ${JAFG_CONTENT_VERSION}")
        message(STATUS "JAFG_ENGINE_CONTENT_DIR: ${JAFG_ENGINE_CONTENT_DIR}")
        message(STATUS "JAFG_REMOTE_CONTENT_SERVER: ${JAFG_REMOTE_CONTENT_SERVER}")
        HandleContentDependencies(
            "${JAFG_ENGINE_CONTENT_DIR}"
            "${JAFG_REMOTE_CONTENT_SERVER}"
            )
    endif()

    ###############################################################################
    # Libs
    if(JAFG_TARGET_PLATFORM STREQUAL JAFG_PLATFORM_WINDOWS)
        message(STATUS "Including Windows libs...")
        target_link_libraries(${_scoped_module_name} PRIVATE
            ws2_32
            setupapi
            dbghelp
            secur32
            )
        # Tracy lives inside the engine library. Without these its symbols are not exported from the dll.
        target_compile_definitions(${_scoped_module_name}
            PRIVATE     TRACY_EXPORTS
            INTERFACE   TRACY_IMPORTS
            )
    endif()
endif()
