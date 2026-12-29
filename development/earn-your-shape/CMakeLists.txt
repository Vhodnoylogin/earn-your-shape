set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

option(LP_BUILD_PLUGIN "Build the Windows SKSE plugin" ON)
option(LP_BUILD_WORKBENCH "Build the native JSONL comparison CLI" ON)
option(LP_REPRODUCIBLE_RELEASE "Use stable source names and a reproducible MSVC Release link" OFF)
set(LP_COMMONLIB_DIR "" CACHE PATH "Pinned external CommonLibSSE-NG source tree")
set(LP_COMMONLIB_LIBRARY "" CACHE FILEPATH "Optional pinned Release CommonLibSSE.lib")
set(LP_COMMONLIB_LIBRARY_SHA256 "7c66d088b907afaed5786ac11922dd5d721d452d1a66dac657a7bfa568368d5a" CACHE STRING "Expected SHA256 of the optional precompiled library")
set(LP_SKEE_HEADER "" CACHE FILEPATH "Pinned official RaceMenu IPluginInterface.h")

find_package(nlohmann_json CONFIG REQUIRED)
find_package(Threads REQUIRED)
set(lp_main src/main)
# One portable source list feeds the native library and the Morphbench build.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${lp_main}/model-sources.txt")
file(STRINGS "${lp_main}/model-sources.txt" model_sources)
# Compile the same manifest as the WASM editor, with explicit link boundaries.
# Gameplay modules must not pull in SKSE, JSON or the projection API.
add_library(earn-your-shape-common INTERFACE)
target_include_directories(earn-your-shape-common INTERFACE ${lp_main})
function(eys_model_module name directories)
    set(sources ${model_sources})
    list(FILTER sources INCLUDE REGEX "^(${directories})/")
    list(TRANSFORM sources PREPEND "${lp_main}/")
    add_library(earn-your-shape-${name} STATIC ${sources})
    target_link_libraries(earn-your-shape-${name} PUBLIC earn-your-shape-common ${ARGN})
    if(MSVC)
        target_compile_options(earn-your-shape-${name} PRIVATE /W4 /permissive- /utf-8 /fp:strict)
    else()
        target_compile_options(earn-your-shape-${name} PRIVATE -fno-fast-math -ffp-contract=off)
    endif()
endfunction()
eys_model_module(fitness fitness)
eys_model_module(hunger hunger)
eys_model_module(simulation simulation earn-your-shape-fitness earn-your-shape-hunger)
eys_model_module(morphs morphs earn-your-shape-simulation)
eys_model_module(serialization serialization earn-your-shape-simulation)
eys_model_module(core "actors|config" earn-your-shape-morphs earn-your-shape-serialization)

set(CLAW_COMMON "" CACHE PATH "CLAW development/common part (defaults to the sibling checkout)")
option(LP_DEPENDENCIES_OFFLINE "Forbid fetching build dependencies" OFF)
if(LP_DEPENDENCIES_OFFLINE)
    set(FETCHCONTENT_FULLY_DISCONNECTED ON)
endif()
find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
set(projection_command "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/src/main/python/projection.py"
    --receipt "${PROJECT_BINARY_DIR}/projection-inputs.json")
if(CLAW_COMMON)
    list(APPEND projection_command --source-dir "${CLAW_COMMON}")
elseif(LP_PROJECTION_DIR)
    list(APPEND projection_command --source-dir "${LP_PROJECTION_DIR}")
endif()
if(LP_REPRODUCIBLE_RELEASE)
    list(APPEND projection_command --release)
endif()
execute_process(COMMAND ${projection_command} RESULT_VARIABLE projection_status
    OUTPUT_VARIABLE projection_source OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_VARIABLE projection_error)
if(NOT projection_status EQUAL 0)
    message(FATAL_ERROR "${projection_error}")
endif()
message(STATUS "Using CLAW projection directly from ${projection_source}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${projection_source}/src/Projection.inl"
    "${projection_source}/src/CMakeLists.txt"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/main/python/projection.py"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/main/dependencies/projection-source.json")
file(READ "${PROJECT_BINARY_DIR}/projection-inputs.json" projection_inputs)
string(JSON MORPH_MATRIX_PROJECTION_HEADER_SHA256 GET "${projection_inputs}" files "include/Projection.h")
add_subdirectory("${projection_source}/src" "${CMAKE_CURRENT_BINARY_DIR}/projection")
target_link_libraries(earn-your-shape-morphs PRIVATE morph-matrix-projection)

target_link_libraries(earn-your-shape-core PUBLIC nlohmann_json::nlohmann_json)
add_library(earn-your-shape-deferred STATIC
    ${lp_main}/scheduling/Admission.cpp
    ${lp_main}/scheduling/Checkpoint.cpp
    ${lp_main}/scheduling/Deferred.cpp
    ${lp_main}/scheduling/Observation.cpp
    ${lp_main}/scheduling/Worker.cpp
    ${lp_main}/serialization/DeferredSave.cpp
    ${lp_main}/serialization/Observations.cpp)
target_link_libraries(earn-your-shape-deferred PUBLIC earn-your-shape-core Threads::Threads)
if(MSVC)
    target_compile_options(earn-your-shape-deferred PRIVATE /W4 /permissive- /utf-8)
endif()

if(LP_BUILD_WORKBENCH OR LP_BUILD_TESTS)
    add_library(earn-your-shape-workbench STATIC ${lp_main}/workbench/Workbench.cpp)
    target_link_libraries(earn-your-shape-workbench PUBLIC earn-your-shape-core)
    if(MSVC)
        target_compile_options(earn-your-shape-workbench PRIVATE /W4 /permissive- /utf-8)
    endif()
endif()
if(LP_BUILD_WORKBENCH)
    add_executable(earn-your-shape-workbench-cli ${lp_main}/workbench/WorkbenchCli.cpp)
    target_link_libraries(earn-your-shape-workbench-cli PRIVATE earn-your-shape-workbench)
endif()

if(LP_BUILD_TESTS)
    add_test(NAME earn-your-shape-projection-dependency COMMAND "${Python3_EXECUTABLE}" -I
        -m unittest discover -s "${CMAKE_CURRENT_SOURCE_DIR}/src/test/python"
        -p test_projection_dependency.py -v)
    function(eys_test test module)
        string(TOLOWER "${test}" name)
        add_executable(earn-your-shape-${name}-tests src/test/cpp/${test}Tests.cpp)
        target_link_libraries(earn-your-shape-${name}-tests PRIVATE earn-your-shape-${module})
        if(MSVC)
            target_compile_options(earn-your-shape-${name}-tests PRIVATE /W4 /permissive- /utf-8)
        endif()
        add_test(NAME earn-your-shape-${name} COMMAND earn-your-shape-${name}-tests)
    endfunction()
    eys_test(Fitness fitness)
    eys_test(Hunger hunger)
    eys_test(SurvivalMode hunger)
    foreach(test IN ITEMS Core Config Layers ModeSelection Simulation VRStartup)
        eys_test(${test} core)
    endforeach()
    target_link_libraries(earn-your-shape-layers-tests PRIVATE Threads::Threads)
    add_executable(earn-your-shape-workbench-tests src/test/cpp/WorkbenchTests.cpp)
    target_link_libraries(earn-your-shape-workbench-tests PRIVATE earn-your-shape-workbench)
    add_test(NAME earn-your-shape-workbench COMMAND earn-your-shape-workbench-tests)
    add_executable(earn-your-shape-deferred-tests src/test/cpp/DeferredTests.cpp)
    target_link_libraries(earn-your-shape-deferred-tests PRIVATE earn-your-shape-deferred)
    add_test(NAME earn-your-shape-deferred COMMAND earn-your-shape-deferred-tests)
    add_executable(earn-your-shape-worker-fault-tests src/test/cpp/WorkerFaultTests.cpp)
    target_link_libraries(earn-your-shape-worker-fault-tests PRIVATE earn-your-shape-deferred)
    if(MSVC)
        target_compile_options(earn-your-shape-worker-fault-tests PRIVATE /W4 /permissive- /utf-8)
    endif()
    foreach(fault IN ITEMS sustained parallel cancellation publication take-results application-queue)
        add_test(NAME earn-your-shape-worker-fault-${fault} COMMAND earn-your-shape-worker-fault-tests ${fault})
        set_tests_properties(earn-your-shape-worker-fault-${fault} PROPERTIES TIMEOUT 25)
    endforeach()
    add_executable(earn-your-shape-cosave-inspect src/test/cpp/CosaveInspect.cpp)
    target_link_libraries(earn-your-shape-cosave-inspect PRIVATE earn-your-shape-deferred)
    add_test(NAME earn-your-shape-cosave-envelope COMMAND "${Python3_EXECUTABLE}" -I
        "${CMAKE_CURRENT_SOURCE_DIR}/src/test/python/check_cosave_inspect.py" "$<TARGET_FILE:earn-your-shape-cosave-inspect>")
    add_test(NAME earn-your-shape-live-evidence COMMAND "${Python3_EXECUTABLE}" -I
        -m unittest discover -s "${CMAKE_CURRENT_SOURCE_DIR}/src/test/python" -p "test_compare_*.py" -v)
    foreach(test IN ITEMS Observation Scheduling)
        string(TOLOWER "${test}" name)
        add_executable(earn-your-shape-${name}-tests src/test/cpp/${test}Tests.cpp)
        target_link_libraries(earn-your-shape-${name}-tests PRIVATE earn-your-shape-deferred)
        add_test(NAME earn-your-shape-${name} COMMAND earn-your-shape-${name}-tests)
    endforeach()
endif()

if(LP_BUILD_PLUGIN)
    if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "The SKSE plugin requires a Windows x64 toolchain; LP_BUILD_PLUGIN=OFF builds offline tests")
    endif()
    foreach(file IN ITEMS CMakeLists.txt include/SKSE/Version.h src/RE/T/TypeInfo.cpp extern/openvr/headers/openvr.h extern/openvr/lib/win64/openvr_api.lib)
        if(NOT EXISTS "${LP_COMMONLIB_DIR}/${file}")
            message(FATAL_ERROR "LP_COMMONLIB_DIR must name the populated pinned SDK (missing ${file})")
        endif()
    endforeach()
    file(SHA256 "${LP_COMMONLIB_DIR}/include/SKSE/Version.h" sdk_version_hash)
    file(SHA256 "${LP_COMMONLIB_DIR}/src/RE/T/TypeInfo.cpp" sdk_typeinfo_hash)
    if(NOT sdk_version_hash STREQUAL "e3bc95b877ed9fea8e21561dc86bbdb82871254881a3575e5aec9fb50389271f" OR
       NOT sdk_typeinfo_hash STREQUAL "31b164ac21f2be29a7ed41cc3df763f5a668a7a6dfc228b1bc86c851dc8fe0ce")
        message(FATAL_ERROR "SDK sentinels differ from CommonLibSSE-NG 0c95630c29ff98f64caeea83c29ca373cf93e58b")
    endif()
    if(NOT EXISTS "${LP_SKEE_HEADER}")
        message(FATAL_ERROR "Set LP_SKEE_HEADER to the pinned official IPluginInterface.h")
    endif()
    file(SHA256 "${LP_SKEE_HEADER}" skee_hash)
    if(NOT skee_hash STREQUAL "875410dd22230f76a014a6841004e7d346f5fa1c748cfff695f9f495234da277")
        message(FATAL_ERROR "RaceMenu header differs from official SKSE64Plugins revision 9ebcb733e17be695f994cd2e9cc383043446bc02")
    endif()
    find_package(spdlog CONFIG REQUIRED)
    find_package(directxtk CONFIG REQUIRED)
    find_path(RAPIDCSV_INCLUDE_DIRS rapidcsv.h REQUIRED)

    if(LP_COMMONLIB_LIBRARY)
        if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "MSVC" OR NOT CMAKE_CXX_COMPILER_VERSION MATCHES "^19\\.51\\.")
            message(FATAL_ERROR "The pinned precompiled SDK requires MSVC 19.51; omit LP_COMMONLIB_LIBRARY to build SDK source")
        endif()
        if(NOT EXISTS "${LP_COMMONLIB_LIBRARY}")
            message(FATAL_ERROR "LP_COMMONLIB_LIBRARY does not exist")
        endif()
        file(SHA256 "${LP_COMMONLIB_LIBRARY}" library_hash)
        string(TOLOWER "${LP_COMMONLIB_LIBRARY_SHA256}" expected_library_hash)
        if(NOT library_hash STREQUAL expected_library_hash)
            message(FATAL_ERROR "Precompiled CommonLibSSE.lib SHA256 differs from LP_COMMONLIB_LIBRARY_SHA256")
        endif()
        if(NOT CMAKE_CONFIGURATION_TYPES AND NOT CMAKE_BUILD_TYPE MATCHES "^(Release|RelWithDebInfo|MinSizeRel)$")
            message(FATAL_ERROR "The precompiled SDK supports Release-like configurations only")
        endif()
        add_library(CommonLibSSE STATIC IMPORTED GLOBAL)
        add_library(CommonLibSSE::CommonLibSSE ALIAS CommonLibSSE)
        set_target_properties(CommonLibSSE PROPERTIES
            IMPORTED_CONFIGURATIONS "RELEASE;DEBUG"
            IMPORTED_LOCATION_RELEASE "${LP_COMMONLIB_LIBRARY}"
            IMPORTED_LOCATION_DEBUG "${CMAKE_CURRENT_BINARY_DIR}/Debug/CommonLibSSE-rebuild-SDK-from-source.lib"
            MAP_IMPORTED_CONFIG_RELWITHDEBINFO Release
            MAP_IMPORTED_CONFIG_MINSIZEREL Release)
        target_compile_features(CommonLibSSE INTERFACE cxx_std_23)
        target_include_directories(CommonLibSSE INTERFACE
            "${LP_COMMONLIB_DIR}/include"
            "${LP_COMMONLIB_DIR}/extern/openvr/headers"
            "${RAPIDCSV_INCLUDE_DIRS}")
        target_compile_definitions(CommonLibSSE INTERFACE
            WINVER=0x0601 _WIN32_WINNT=0x0601
            ENABLE_SKYRIM_SE=1 ENABLE_SKYRIM_AE=1 ENABLE_SKYRIM_VR=1
            HAS_SKYRIM_MULTI_TARGETING=1)
        target_compile_options(CommonLibSSE INTERFACE /Zc:preprocessor)
        target_link_libraries(CommonLibSSE INTERFACE
            spdlog::spdlog Microsoft::DirectXTK
            advapi32 bcrypt D3D11 d3dcompiler dbghelp DXGI ole32 version
            "${LP_COMMONLIB_DIR}/extern/openvr/lib/win64/openvr_api.lib")
    else()
        set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
        set(COMMONLIB_PREBUILT OFF CACHE BOOL "" FORCE)
        set(COMMONLIB_PREBUILT_DIR "" CACHE PATH "" FORCE)
        set(SKSE_SUPPORT_PATCH_SAFETY OFF CACHE BOOL "" FORCE)
        set(SKSE_SUPPORT_XBYAK OFF CACHE BOOL "" FORCE)
        set(ENABLE_SKYRIM_SE ON CACHE BOOL "" FORCE)
        set(ENABLE_SKYRIM_AE ON CACHE BOOL "" FORCE)
        set(ENABLE_SKYRIM_VR ON CACHE BOOL "" FORCE)
        set(FETCHCONTENT_FULLY_DISCONNECTED ON CACHE BOOL "" FORCE)
        add_subdirectory("${LP_COMMONLIB_DIR}" commonlib EXCLUDE_FROM_ALL)
    endif()

    get_filename_component(skee_include "${LP_SKEE_HEADER}" DIRECTORY)
    # Keep Plugin.obj first so MSVC links its stable formatter instantiation.
    add_library(LivingPhysique SHARED
        ${lp_main}/adapters/skyrim/Plugin.cpp
        ${lp_main}/adapters/skyrim/Runtime.cpp
        ${lp_main}/adapters/skyrim/Engine.cpp
        ${lp_main}/adapters/skyrim/ActorTracking.cpp
        ${lp_main}/adapters/skyrim/Activity.cpp
        ${lp_main}/adapters/skyrim/Events.cpp
        ${lp_main}/adapters/skyrim/Api.cpp
        ${lp_main}/adapters/skyrim/Morphs.cpp
        ${lp_main}/adapters/skyrim/Session.cpp
        ${lp_main}/adapters/skyrim/VRStartup.cpp
        ${lp_main}/adapters/skyrim/SaveGame.cpp
        ${lp_main}/adapters/racemenu/Skee.cpp
        ${lp_main}/adapters/survival-mode/Skyrim.cpp
        ${lp_main}/papyrus/Bindings.cpp
        ${lp_main}/mcm/Menu.cpp)
    target_include_directories(LivingPhysique PRIVATE "${skee_include}")
    target_link_libraries(LivingPhysique PRIVATE earn-your-shape-deferred CommonLibSSE::CommonLibSSE)
    target_precompile_headers(LivingPhysique PRIVATE <RE/Skyrim.h> <SKSE/SKSE.h>)
    target_compile_definitions(LivingPhysique PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX
        LP_VERSION_MAJOR=${PROJECT_VERSION_MAJOR} LP_VERSION_MINOR=${PROJECT_VERSION_MINOR}
        LP_VERSION_PATCH=${PROJECT_VERSION_PATCH} LP_VERSION_TEXT="${PROJECT_VERSION}")
    if(MSVC)
        target_compile_options(LivingPhysique PRIVATE /W4 /permissive- /utf-8 /bigobj)
    endif()
    set_target_properties(LivingPhysique PROPERTIES PREFIX "" OUTPUT_NAME LivingPhysique)
    if(LP_BUILD_TESTS)
        add_test(NAME earn-your-shape-skse-compatibility
            COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/src/test/python/check_skse_entrypoints.py"
                "$<TARGET_FILE:LivingPhysique>")
        add_test(NAME earn-your-shape-readback-export
            COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/src/test/python/check_readback_export.py"
                "$<TARGET_FILE:LivingPhysique>")
    endif()
endif()

if(LP_REPRODUCIBLE_RELEASE)
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "MSVC" OR CMAKE_CXX_COMPILER_VERSION VERSION_LESS 19.51)
        message(FATAL_ERROR "LP_REPRODUCIBLE_RELEASE requires MSVC 19.51 or later")
    endif()
    set(lp_release_options "$<$<CONFIG:Release>:/experimental:deterministic>" "$<$<CONFIG:Release>:/Brepro>")

    function(lp_map_release_path directory label)
        cmake_path(ABSOLUTE_PATH directory NORMALIZE OUTPUT_VARIABLE forward)
        cmake_path(NATIVE_PATH forward NORMALIZE windows)
        # MSVC receives both slash styles from compilation and SDK includes.
        list(APPEND lp_release_options "$<$<CONFIG:Release>:/pathmap:${forward}=${label}>"
                                       "$<$<CONFIG:Release>:/pathmap:${windows}=${label}>")
        set(lp_release_options "${lp_release_options}" PARENT_SCOPE)
    endfunction()

    # MSVC applies the first matching mapping. The offline kit puts the SDK
    # under target/deps and CLAW under external/, both inside the source tree.
    lp_map_release_path("${projection_source}" "projection")
    if(LP_BUILD_PLUGIN)
        lp_map_release_path("${LP_COMMONLIB_DIR}" "commonlib")
        lp_map_release_path("${skee_include}" "race-menu")
    endif()
    set(prefix_index 0)
    foreach(prefix IN LISTS CMAKE_PREFIX_PATH)
        lp_map_release_path("${prefix}" "dependencies/${prefix_index}")
        math(EXPR prefix_index "${prefix_index} + 1")
    endforeach()
    lp_map_release_path("${PROJECT_BINARY_DIR}" "build")
    lp_map_release_path("${PROJECT_SOURCE_DIR}" "earn-your-shape")

    # The test executables use __FILE__ to locate their source-tree fixtures.
    foreach(target IN ITEMS earn-your-shape-fitness earn-your-shape-hunger earn-your-shape-simulation
            earn-your-shape-morphs earn-your-shape-serialization earn-your-shape-core
            earn-your-shape-deferred earn-your-shape-workbench
                            earn-your-shape-workbench-cli earn-your-shape-cosave-inspect LivingPhysique)
        if(TARGET ${target})
            target_compile_options(${target} PRIVATE ${lp_release_options})
        endif()
    endforeach()
    if(LP_BUILD_PLUGIN AND NOT LP_COMMONLIB_LIBRARY)
        target_compile_options(CommonLibSSE PRIVATE ${lp_release_options})
    endif()
    foreach(target IN ITEMS earn-your-shape-workbench-cli earn-your-shape-cosave-inspect LivingPhysique)
        if(TARGET ${target})
            target_link_options(${target} PRIVATE "$<$<CONFIG:Release>:/Brepro>")
        endif()
    endforeach()
endif()
