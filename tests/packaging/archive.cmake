# packaging_archive (BRIEF-S7-16): makes an archive of the build under test and proves it.
#   -DBUILD=<dir>      the build directory
#   -DPACKAGING=<dir>  packaging/
#   -DWORK=<dir>       a scratch directory in the build directory; the archive, and all that the proof
#                      unpacks and writes, goes there
cmake_minimum_required(VERSION 3.20)

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/tmp")

execute_process(COMMAND "${CMAKE_COMMAND}" -DBUILD=${BUILD} -DOUT=${WORK} -P "${PACKAGING}/make_archive.cmake"
                RESULT_VARIABLE code)
if(NOT code STREQUAL "0")
    message(FATAL_ERROR "make_archive.cmake failed (${code})")
endif()
file(GLOB archive "${WORK}/mythosline-*")
list(LENGTH archive count)
if(NOT count EQUAL 1)
    message(FATAL_ERROR "make_archive.cmake made ${count} archives, expected 1: ${archive}")
endif()

if(WIN32)
    # The PowerShell that Windows carries, which runs no script file unless it is told to.
    set(ENV{TMP} "${WORK}/tmp")
    set(ENV{TEMP} "${WORK}/tmp")
    set(prove "$ENV{SystemRoot}/System32/WindowsPowerShell/v1.0/powershell.exe" -NoProfile -ExecutionPolicy Bypass
              -File "${PACKAGING}/prove_archive.ps1" -Archive "${archive}" -Offline)
else()
    set(ENV{TMPDIR} "${WORK}/tmp")
    set(prove sh "${PACKAGING}/prove_archive.sh" "${archive}" --offline)
endif()
execute_process(COMMAND ${prove} RESULT_VARIABLE code)
if(NOT code STREQUAL "0")
    message(FATAL_ERROR "the proof failed (${code})")
endif()

file(GLOB left "${WORK}/tmp/*")
if(NOT left STREQUAL "")
    message(FATAL_ERROR "the proof left behind: ${left}")
endif()
file(REMOVE_RECURSE "${WORK}")
