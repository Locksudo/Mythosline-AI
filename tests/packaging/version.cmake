# Runs one program's --version (BRIEF-S7-16), alone and with something else on the command line.
#   -DPROGRAM=<path>  the program
#   -DNAME=<name>     its name, which begins its usage errors
#   -DLINE=<text>     the one line --version must print
cmake_minimum_required(VERSION 3.20)

execute_process(COMMAND "${PROGRAM}" --version RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT code STREQUAL "0" OR NOT out STREQUAL "${LINE}\n" OR NOT err STREQUAL "")
    message(FATAL_ERROR "--version exited with ${code}, expected 0 and '${LINE}':\n${out}${err}")
endif()

foreach(args "--version;--help" "--help;--version" "--version;examples" "engine;experience;--version")
    execute_process(COMMAND "${PROGRAM}" ${args} RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT code STREQUAL "2" OR NOT out STREQUAL ""
       OR NOT err MATCHES "^${NAME}: '--version' cannot be given with anything else; usage: [^\n]+\n$")
        message(FATAL_ERROR "'${args}' exited with ${code}, expected 2 and one line of usage:\n${out}${err}")
    endif()
endforeach()
