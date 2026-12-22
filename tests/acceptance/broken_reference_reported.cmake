# broken_reference_reported: in a copy of the sample, the scene's reference to character.marcus
# becomes character.marcuss; `mythosline validate` on the copy must print exactly
#
#   scenes/elysium_gate.toml:<line>:<column>: unknown reference 'character.marcuss'
#   1 problem
#
# and exit 1, where <line> and <column> are where the reference sits in the file. They are worked
# out here from the file's bytes, by the loader's rule (lines and columns count from 1, columns
# count Unicode code points, and a string's position is its opening quote), so the scene file is
# free to change. The sample itself is never touched.
#   -DENGINE=<path>  the engine executable
#   -DSAMPLE=<dir>   examples/v5_sample
#   -DWORK=<dir>     where the copy is made, in the build tree; replaced on every run
include(${CMAKE_CURRENT_LIST_DIR}/run_engine.cmake)
if(NOT DEFINED WORK)
    message(FATAL_ERROR "broken_reference_reported.cmake needs -DWORK=...")
endif()

set(scene_path scenes/elysium_gate.toml)
set(reference "\"character.marcus\"")
set(broken "\"character.marcuss\"")

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")
file(COPY "${SAMPLE}/" DESTINATION "${WORK}")
set(scene "${WORK}/${scene_path}")
file(READ "${scene}" text)

# The reference must be there exactly once, or the test would not say what it claims.
string(REPLACE "${reference}" "" without "${text}")
string(LENGTH "${text}" text_length)
string(LENGTH "${without}" without_length)
string(LENGTH "${reference}" reference_length)
math(EXPR occurrences "(${text_length} - ${without_length}) / ${reference_length}")
if(NOT occurrences EQUAL 1)
    message(FATAL_ERROR "${scene_path} holds ${reference} ${occurrences} times, not once")
endif()

# Line: the newlines before the reference, plus one. Column: the code points between the last of
# those newlines and the reference's opening quote, plus one. A code point is a byte that is not a
# UTF-8 continuation byte (10xxxxxx, hex 80 to bf).
string(FIND "${text}" "${reference}" offset)
string(SUBSTRING "${text}" 0 ${offset} before)
string(REGEX MATCHALL "\n" newlines "${before}")
list(LENGTH newlines line)
math(EXPR line "${line} + 1")
string(FIND "${before}" "\n" last_newline REVERSE)
math(EXPR line_start "${last_newline} + 1")
string(SUBSTRING "${before}" ${line_start} -1 line_prefix)
string(HEX "${line_prefix}" prefix_hex)
string(REGEX REPLACE "(..)" "\\1;" prefix_bytes "${prefix_hex}")  # one list element per byte
list(FILTER prefix_bytes INCLUDE REGEX "^[0-7c-f].$")  # string(HEX) writes lower case
list(LENGTH prefix_bytes code_points)
math(EXPR column "${code_points} + 1")

string(REPLACE "${reference}" "${broken}" text "${text}")
file(WRITE "${scene}" "${text}")

engine_run(out code validate "${WORK}")
engine_expect("the output of validate on the broken copy"
              "${scene_path}:${line}:${column}: unknown reference 'character.marcuss'\n1 problem\n" "${out}")
if(NOT code STREQUAL "1")
    message(FATAL_ERROR "validate exited with ${code}, expected 1")
endif()

file(REMOVE_RECURSE "${WORK}")
