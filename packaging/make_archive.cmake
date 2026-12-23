# Makes a release's archive from a build that is ready (BRIEF-S7-16, design section 20), on either platform:
#
#   cmake -DBUILD=<build directory> -DOUT=<directory> -P packaging/make_archive.cmake
#
# writes <OUT>/mythosline-<version>-linux-x86_64.tar.gz, or on Windows, where it runs in the MSYS2 UCRT64
# environment the programs were built in, <OUT>/mythosline-<version>-windows-x86_64.zip. The version is the
# build's ENGINE_VERSION. The archive holds one directory, named as the archive is, with what
# cmake/install.cmake installs, the programs stripped of debugging symbols, and on Windows
#
#   bin/*.dll                                 every library file the programs load that Windows does not
#                                             provide, found by following their imports
#   share/mythosline/licences/<package>/      the licence files of each one's MSYS2 package, or, for a package
#                                             that has none, those in packaging/licences/<package>/
#   share/mythosline/licences/PACKAGES.txt    each library file, its package, the package's version and
#                                             licence, and the package's source
#
# Nothing is downloaded, and nothing in the archive tells of the machine that made it. Work is done in
# <BUILD>/packaging/stage, which is removed at the end. packaging/prove_archive.sh and prove_archive.ps1 prove
# an archive.
cmake_minimum_required(VERSION 3.20)

foreach(required BUILD OUT)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR "usage: cmake -DBUILD=<build directory> -DOUT=<directory> -P packaging/make_archive.cmake")
    endif()
endforeach()
get_filename_component(BUILD "${BUILD}" ABSOLUTE)
get_filename_component(OUT "${OUT}" ABSOLUTE)

# run(<variable> <command>...): runs a command, which must succeed, and sets the variable to what it
# printed, without the last line end. Messages are in English whatever the machine's language.
set(ENV{LC_ALL} C)
function(run variable)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE code OUTPUT_VARIABLE out ERROR_VARIABLE err
                    OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(NOT code STREQUAL "0")
        string(REPLACE ";" " " command "${ARGN}")
        message(FATAL_ERROR "'${command}' failed (${code}):\n${out}\n${err}")
    endif()
    set(${variable} "${out}" PARENT_SCOPE)
endfunction()

# cached(<variable> <name>): the value of an entry of the build's cache.
function(cached variable name)
    file(STRINGS "${BUILD}/CMakeCache.txt" entry REGEX "^${name}:[A-Z]+=")
    string(REGEX REPLACE "^[^=]*=" "" value "${entry}")
    if(value STREQUAL "")
        message(FATAL_ERROR "${BUILD}/CMakeCache.txt has no ${name}: is it a build of Mythosline-AI?")
    endif()
    set(${variable} "${value}" PARENT_SCOPE)
endfunction()

if(NOT EXISTS "${BUILD}/CMakeCache.txt")
    message(FATAL_ERROR "${BUILD} is not a build directory")
endif()
cached(version ENGINE_VERSION)
cmake_host_system_information(RESULT processor QUERY OS_PLATFORM)
if(processor STREQUAL "AMD64")
    set(processor x86_64)  # Windows' name for it
endif()
if(WIN32)
    set(name mythosline-${version}-windows-${processor})
else()
    set(name mythosline-${version}-linux-${processor})
endif()

# 1. The install rules, into an empty directory.
set(stage "${BUILD}/packaging/stage")
set(root "${stage}/${name}")
file(REMOVE_RECURSE "${stage}")
unset(ENV{DESTDIR})
run(ignored "${CMAKE_COMMAND}" --install "${BUILD}" --prefix "${root}" --strip)

# The programs as they were last built, which may not be with the version the cache now holds.
run(says "${root}/bin/mythosline" --version)
string(FIND "${says}" "mythosline ${version} (" at)
if(NOT at EQUAL 0)
    message(FATAL_ERROR "the programs in ${BUILD} are not built as version ${version}, but say '${says}': build again")
endif()

# 2. On Windows, the library files the programs load, and their licences.
if(WIN32)
    cached(compiler CMAKE_CXX_COMPILER)
    cached(objdump CMAKE_OBJDUMP)
    get_filename_component(ucrt64_bin "${compiler}" DIRECTORY)
    get_filename_component(msys2 "${ucrt64_bin}/../.." ABSOLUTE)
    foreach(tool pacman cygpath)
        find_program(${tool} ${tool} HINTS "${msys2}/usr/bin")
        if(NOT ${tool})
            message(FATAL_ERROR "cannot find MSYS2's ${tool}: the Windows archive is made in the MSYS2 UCRT64 environment")
        endif()
    endforeach()

    if(POLICY CMP0207)
        cmake_policy(SET CMP0207 NEW)  # paths with '/' only, which newer versions of CMake ask for
    endif()

    # What Windows provides is left out: its own directory, and the api-ms-* and ext-ms-* names, which have
    # no file of their own. A file that is not found stops the script, as does one found in two places.
    set(CMAKE_GET_RUNTIME_DEPENDENCIES_PLATFORM windows+pe)
    set(CMAKE_GET_RUNTIME_DEPENDENCIES_TOOL objdump)
    set(CMAKE_GET_RUNTIME_DEPENDENCIES_COMMAND "${objdump}")
    file(GLOB programs "${root}/bin/*.exe")
    file(GET_RUNTIME_DEPENDENCIES EXECUTABLES ${programs} RESOLVED_DEPENDENCIES_VAR libraries
         DIRECTORIES "${ucrt64_bin}" PRE_EXCLUDE_REGEXES "^(api|ext)-ms-"
         POST_EXCLUDE_REGEXES "[/\\\\][Ss][Yy][Ss][Tt][Ee][Mm]32[/\\\\]")
    list(SORT libraries)

    set(licences "${root}/share/mythosline/licences")
    set(listing "")
    foreach(library IN LISTS libraries)
        file(COPY "${library}" DESTINATION "${root}/bin")
        run(posix "${cygpath}" -u "${library}")
        run(package "${pacman}" -Qqo "${posix}")
        if(package STREQUAL "mingw-w64-ucrt-x86_64-curl")
            message(FATAL_ERROR "the programs load the libcurl of the package mingw-w64-ucrt-x86_64-curl, which needs a "
                                "file of certificates that the archive does not carry. Run\n"
                                "  pacman -S mingw-w64-ucrt-x86_64-curl-winssl\nand let it replace that package")
        endif()

        # pacman's own record of the package: %NAME% on a line, then its values, a line each.
        run(full "${pacman}" -Q "${package}")
        string(REPLACE " " "-" full "${full}")
        run(record "${cygpath}" -m "/var/lib/pacman/local/${full}/desc")
        file(READ "${record}" record)
        foreach(key VERSION BASE LICENSE)
            if(NOT record MATCHES "%${key}%\n(([^\n]+\n)+)")
                message(FATAL_ERROR "pacman's record of ${package} has no ${key}")
            endif()
            string(STRIP "${CMAKE_MATCH_1}" ${key})
        endforeach()
        string(REPLACE "\n" ", " LICENSE "${LICENSE}")
        get_filename_component(file "${library}" NAME)
        string(APPEND listing "${file}\n  package: ${package}\n  version: ${VERSION}\n  licence: ${LICENSE}\n"
                              "  source:  https://mirror.msys2.org/mingw/sources/${BASE}-${VERSION}.src.tar.zst\n")

        # The package's licence files, once for a package that owns several library files.
        if(EXISTS "${licences}/${package}")
            continue()
        endif()
        run(files "${pacman}" -Qlq "${package}")
        string(REPLACE "\n" ";" files "${files}")
        list(FILTER files INCLUDE REGEX "/share/licenses/.*[^/]$")
        foreach(licence IN LISTS files)
            string(REGEX REPLACE "^.*/share/licenses/[^/]+/" "" within "${licence}")
            get_filename_component(within "${within}" DIRECTORY)
            run(licence "${cygpath}" -m "${licence}")
            file(COPY "${licence}" DESTINATION "${licences}/${package}/${within}")
        endforeach()
        if(files STREQUAL "")
            set(ours "${CMAKE_CURRENT_LIST_DIR}/licences/${package}")
            if(NOT EXISTS "${ours}")
                message(FATAL_ERROR "the package ${package}, which holds ${file}, has no licence file: put those of "
                                    "the library's source in ${ours}")
            endif()
            file(COPY "${ours}" DESTINATION "${licences}")
        endif()
    endforeach()
    file(WRITE "${licences}/PACKAGES.txt"
         "The library files in bin/, and the MSYS2 package each is from (https://packages.msys2.org).\n"
         "Each package's licence files are beside this file, in a directory of the package's name. Where MSYS2's\n"
         "package has none, they are from the source of the library itself.\n\n"
         "${listing}")
endif()

# 3. The archive.
file(MAKE_DIRECTORY "${OUT}")
if(WIN32)
    set(archive "${OUT}/${name}.zip")
    set(pack "${CMAKE_COMMAND}" -E tar cf "${archive}" --format=zip "${name}")
else()
    # Not CMake's own archiver, which writes the name of whoever runs it beside every file.
    set(archive "${OUT}/${name}.tar.gz")
    set(pack tar --owner=0 --group=0 --numeric-owner -czf "${archive}" "${name}")
endif()
file(REMOVE "${archive}")
execute_process(COMMAND ${pack} WORKING_DIRECTORY "${stage}" RESULT_VARIABLE code)
if(NOT code STREQUAL "0")
    message(FATAL_ERROR "cannot write ${archive} (${code})")
endif()
file(REMOVE_RECURSE "${stage}")
file(SIZE "${archive}" size)
message("${archive}: ${size} bytes")
