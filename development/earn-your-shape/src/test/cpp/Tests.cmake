# Keep test executables in the build root for CLI and Python checks.
function(eys_test_program target library)
    set(files ${ARGN})
    list(TRANSFORM files PREPEND "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/")
    add_executable(${target} ${files})
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    target_link_libraries(${target} PRIVATE ${library})
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
    endif()
endfunction()

function(eys_test_suite name library)
    set(target earn-your-shape-${name}-tests)
    eys_test_program(${target} ${library} ${ARGN})
    add_test(NAME earn-your-shape-${name} COMMAND ${target})
endfunction()

add_test(NAME earn-your-shape-projection-dependency COMMAND "${Python3_EXECUTABLE}" -I
    -m unittest discover -s "${CMAKE_CURRENT_SOURCE_DIR}/src/test/python"
    -p test_projection_dependency.py -v)

eys_test_suite(balance earn-your-shape-deferred BalanceTests.cpp)
eys_test_suite(condition earn-your-shape-core ConditionTests.cpp)
eys_test_suite(fitness earn-your-shape-fitness FitnessTests.cpp)
eys_test_suite(hunger earn-your-shape-hunger HungerTests.cpp)
eys_test_suite(survivalmode earn-your-shape-hunger SurvivalModeTests.cpp)
eys_test_suite(vrstartup earn-your-shape-core VRStartupTests.cpp)

eys_test_suite(core earn-your-shape-core
    model/CoreTests.cpp model/TrainingTests.cpp model/NutritionTests.cpp
    model/ProjectionTests.cpp serialization/StateTests.cpp)
eys_test_suite(config earn-your-shape-core config/ConfigTests.cpp)
eys_test_suite(layers earn-your-shape-core model/LayersTests.cpp)
target_link_libraries(earn-your-shape-layers-tests PRIVATE Threads::Threads)
eys_test_suite(modeselection earn-your-shape-core config/ModeSelectionTests.cpp)
eys_test_suite(simulation earn-your-shape-core model/SimulationTests.cpp)
eys_test_suite(fast-travel earn-your-shape-deferred model/TravelTests.cpp scheduling/JourneyTests.cpp)
eys_test_suite(workbench earn-your-shape-workbench editor/WorkbenchTests.cpp)

eys_test_suite(deferred earn-your-shape-deferred
    scheduling/deferred/DeferredTests.cpp scheduling/deferred/Admission.cpp
    scheduling/deferred/Publication.cpp scheduling/deferred/Benchmark.cpp)
eys_test_program(earn-your-shape-worker-fault-tests earn-your-shape-deferred
    scheduling/faults/WorkerFaultTests.cpp scheduling/faults/Allocations.cpp
    scheduling/faults/Application.cpp scheduling/faults/Publication.cpp)
foreach(fault IN ITEMS sustained parallel cancellation publication take-results application-queue)
    add_test(NAME earn-your-shape-worker-fault-${fault} COMMAND earn-your-shape-worker-fault-tests ${fault})
    set_tests_properties(earn-your-shape-worker-fault-${fault} PROPERTIES TIMEOUT 25)
endforeach()

eys_test_program(earn-your-shape-cosave-inspect earn-your-shape-deferred serialization/CosaveInspect.cpp)
add_test(NAME earn-your-shape-cosave-envelope COMMAND "${Python3_EXECUTABLE}" -I
    "${CMAKE_CURRENT_SOURCE_DIR}/src/test/python/check_cosave_inspect.py" "$<TARGET_FILE:earn-your-shape-cosave-inspect>")
add_test(NAME earn-your-shape-live-evidence COMMAND "${Python3_EXECUTABLE}" -I
    -m unittest discover -s "${CMAKE_CURRENT_SOURCE_DIR}/src/test/python" -p "test_compare_*.py" -v)

eys_test_suite(observation earn-your-shape-deferred
    scheduling/observations/ObservationTests.cpp scheduling/observations/Origins.cpp
    scheduling/observations/FoodSampling.cpp scheduling/observations/FoodRules.cpp)
eys_test_suite(scheduling earn-your-shape-deferred scheduling/SchedulingTests.cpp scheduling/Lifecycle.cpp)
