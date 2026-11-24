# Stage-one acceptance (BRIEF-S1-10): the built engine run on the sample experience,
# examples/v5_sample, by one cmake -P script per test. None needs the network or an API key; each
# script removes ANTHROPIC_API_KEY from the engine's environment. The live check with a key is done
# by hand, from LIVE_CHECK.md.
set(acceptance_sample ${PROJECT_SOURCE_DIR}/examples/v5_sample)

# acceptance_test(<name> [-D<variable>=<value>]...): runs <name>.cmake with the engine's path,
# the sample's path and any further definitions.
function(acceptance_test name)
    add_test(NAME ${name}
             COMMAND ${CMAKE_COMMAND} -DENGINE=$<TARGET_FILE:engine> -DSAMPLE=${acceptance_sample} ${ARGN}
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/${name}.cmake
             WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
    set_tests_properties(${name} PROPERTIES LABELS acceptance)
endfunction()

# validate passes on the sample.
acceptance_test(sample_validates)

# validate reports a broken reference in a copy of the sample with the right file, line and column.
acceptance_test(broken_reference_reported -DWORK=${CMAKE_CURRENT_BINARY_DIR}/broken_reference)

# test passes on the sample, and prints exactly expected_test_output.txt, state digests included:
# the same file on Windows and Linux.
acceptance_test(sample_tests_pass -DEXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/expected_test_output.txt)

# test --stats stays within the design's hardware budget (section 3).
acceptance_test(within_budget)
