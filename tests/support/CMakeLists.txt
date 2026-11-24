add_library(engine_test_support INTERFACE)
target_include_directories(engine_test_support INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})

# engine_add_test(<name> <label> <sources>... [LIBS <libraries>...])
# Builds one test executable, runs it from the calling directory's source directory,
# and registers it with CTest under <label>.
function(engine_add_test name label)
    cmake_parse_arguments(PARSE_ARGV 2 arg "" "" "LIBS")
    add_executable(${name} ${arg_UNPARSED_ARGUMENTS})
    target_link_libraries(${name} PRIVATE engine_test_support engine_warnings ${arg_LIBS})
    add_test(NAME ${name} COMMAND ${name} WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    set_tests_properties(${name} PROPERTIES LABELS ${label})
endfunction()
