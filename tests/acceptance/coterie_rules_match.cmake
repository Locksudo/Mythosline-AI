# coterie_rules_match: proves no "done when" item; it checks one item of stage four's "What is
# built", the second experience's "copy of the sample's ruleset in its rules/". Every file under
# examples/v5_sample/rules/ outside rules/tests/ must have a byte-for-byte copy at the same path
# under examples/v5_coterie/rules/, and the coterie's rules/ must hold no other file: none under
# rules/tests/, since the sample's rules test cases name its one player character. No program is
# run: the two directories are compared here. A failure names each file missing, extra or
# different.
#   -DENGINE=<path>   the engine executable (not used)
#   -DSAMPLE=<dir>    examples/v5_sample
#   -DCOTERIE=<dir>   examples/v5_coterie
cmake_minimum_required(VERSION 3.20)  # current policies: if() does not dereference quoted text
foreach(required SAMPLE COTERIE)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "${CMAKE_SCRIPT_MODE_FILE} needs -D${required}=...")
    endif()
endforeach()

# Every file under each rules/, as a path relative to it with '/' separators, sorted.
file(GLOB_RECURSE sample_files LIST_DIRECTORIES false RELATIVE "${SAMPLE}/rules" "${SAMPLE}/rules/*")
file(GLOB_RECURSE coterie_files LIST_DIRECTORIES false RELATIVE "${COTERIE}/rules" "${COTERIE}/rules/*")
list(FILTER sample_files EXCLUDE REGEX "^tests/")
list(SORT sample_files)
list(SORT coterie_files)
if(sample_files STREQUAL "")
    message(FATAL_ERROR "${SAMPLE}/rules holds no file outside rules/tests/")
endif()

set(failed "")
set(copies 0)
foreach(path IN LISTS sample_files)
    if(NOT path IN_LIST coterie_files)
        string(APPEND failed "missing: rules/${path} is not in the coterie\n")
        continue()
    endif()
    # Read as hexadecimal, so every byte counts, a carriage return and a final line feed included.
    file(READ "${SAMPLE}/rules/${path}" sample_bytes HEX)
    file(READ "${COTERIE}/rules/${path}" coterie_bytes HEX)
    if(NOT sample_bytes STREQUAL coterie_bytes)
        string(APPEND failed "different: rules/${path} is not a byte-for-byte copy of the sample's\n")
    else()
        math(EXPR copies "${copies} + 1")
    endif()
endforeach()
foreach(path IN LISTS coterie_files)
    if(NOT path IN_LIST sample_files)
        string(APPEND failed "extra: rules/${path} is in the coterie but not among the sample's rules outside rules/tests/\n")
    endif()
endforeach()

if(NOT failed STREQUAL "")
    message("${failed}")  # as it is: FATAL_ERROR would rewrap the lines
    message(FATAL_ERROR "examples/v5_coterie/rules is not a copy of the sample's: see above")
endif()
message("${copies} files under rules/ are copies of the sample's")
