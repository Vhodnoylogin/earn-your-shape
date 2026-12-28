# Included from the product root so scripts can keep locating executables
# directly under the selected build directory.
function(lp_test_program target library)
    set(files ${ARGN})
    list(TRANSFORM files PREPEND "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/")
    add_executable(${target} ${files})
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    target_link_libraries(${target} PRIVATE ${library})
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
    endif()
endfunction()

function(lp_test_suite name library)
    set(target living-physique-${name}-tests)
    lp_test_program(${target} ${library} ${ARGN})
    add_test(NAME living-physique-${name} COMMAND ${target})
endfunction()

add_test(NAME living-physique-projection-dependency COMMAND "${Python3_EXECUTABLE}" -I
    -m unittest discover -s "${CMAKE_CURRENT_SOURCE_DIR}/development/src/test/python"
    -p test_projection_dependency.py -v)

lp_test_suite(core living-physique-core
    model/CoreTests.cpp model/TrainingTests.cpp model/NutritionTests.cpp
    model/ProjectionTests.cpp serialization/StateTests.cpp)
lp_test_suite(config living-physique-core config/ConfigTests.cpp)
lp_test_suite(layers living-physique-core model/LayersTests.cpp)
target_link_libraries(living-physique-layers-tests PRIVATE Threads::Threads)
lp_test_suite(modeselection living-physique-core config/ModeSelectionTests.cpp)
lp_test_suite(simulation living-physique-core model/SimulationTests.cpp)
lp_test_suite(workbench living-physique-workbench editor/WorkbenchTests.cpp)

lp_test_suite(deferred living-physique-deferred
    scheduling/deferred/DeferredTests.cpp scheduling/deferred/Admission.cpp
    scheduling/deferred/Publication.cpp scheduling/deferred/Benchmark.cpp)
lp_test_program(living-physique-worker-fault-tests living-physique-deferred
    scheduling/faults/WorkerFaultTests.cpp scheduling/faults/Allocations.cpp
    scheduling/faults/Application.cpp scheduling/faults/Publication.cpp)
foreach(fault IN ITEMS sustained parallel cancellation publication take-results application-queue)
    add_test(NAME living-physique-worker-fault-${fault} COMMAND living-physique-worker-fault-tests ${fault})
    set_tests_properties(living-physique-worker-fault-${fault} PROPERTIES TIMEOUT 25)
endforeach()

lp_test_program(living-physique-cosave-inspect living-physique-deferred serialization/CosaveInspect.cpp)
add_test(NAME living-physique-cosave-envelope COMMAND "${Python3_EXECUTABLE}" -I
    "${CMAKE_CURRENT_SOURCE_DIR}/development/src/test/python/check_cosave_inspect.py" "$<TARGET_FILE:living-physique-cosave-inspect>")
add_test(NAME living-physique-live-evidence COMMAND "${Python3_EXECUTABLE}" -I
    -m unittest discover -s "${CMAKE_CURRENT_SOURCE_DIR}/development/src/test/python" -p "test_compare_*.py" -v)

lp_test_suite(observation living-physique-deferred
    scheduling/observations/ObservationTests.cpp scheduling/observations/Origins.cpp
    scheduling/observations/FoodSampling.cpp scheduling/observations/FoodRules.cpp)
lp_test_suite(scheduling living-physique-deferred scheduling/SchedulingTests.cpp scheduling/Lifecycle.cpp)
