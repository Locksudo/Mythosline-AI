# The relay stands alone (BRIEF-S5-06, test 1), on the model of client/tests/independent.cmake. Run
# with cmake -P, it fails if any file under relay/ has an #include that names an engine header (a
# path naming engine/ or src/) or a path that leaves relay/, or if a CMakeLists.txt under relay/
# names a target whose name starts with the engine's prefix (engine and an underscore), adds an
# include directory outside relay/, or links anything but client_platform, nlohmann_json, httplib,
# Threads::Threads, ws2_32 and bcrypt.
#
#   -DRELAY=<directory>   the relay's directory; without it, the one above this script's
#
# A path leaves relay/ through a parent-directory component (two dots with a separator, a space, a
# quote, a bracket, ';', ':', '<', '=' or the line's start before them, and a separator, a space, a
# quote, a bracket, ';', '>' or the line's end after them), in any line of any file; in an #include,
# also by being absolute; and in a CMakeLists.txt, also through a variable that names the source
# tree's top (CMAKE_SOURCE_DIR, PROJECT_SOURCE_DIR, CMAKE_HOME_DIRECTORY, or any other
# <name>_SOURCE_DIR but CMAKE_CURRENT_SOURCE_DIR) anywhere but in an include directory, where it is
# checked as a path.
#
# The one difference from the client's rules: relay/tests/CMakeLists.txt may name paths in the
# source tree and the built programs in the arguments of add_test(), such as
# ${PROJECT_SOURCE_DIR}/examples/v5_coterie, $<TARGET_FILE:mythosline>,
# $<TARGET_FILE:acceptance_player_lines> and $<TARGET_FILE:client_fake_engine>, since a front-end's
# test runs the real engine, as the acceptance tests do. A test runs those programs as child
# processes; nothing of them is compiled into or linked with the relay or its tests.
#
# Any word in a CMakeLists.txt that starts with the engine's prefix counts as a target's name, in a
# comment or a test's name too, so none may use it. Include directories are checked where they are
# named, in include_directories() and target_include_directories(), with the source directories'
# variables put in; a path holding any other variable or a generator expression cannot be checked
# and fails, as do the INCLUDE_DIRECTORIES properties, -I and the other options that add include
# directories, and any spelling of those commands but lower case. What is linked is checked in
# target_link_libraries(), where only the libraries above and the PRIVATE, PUBLIC and INTERFACE
# keywords may follow the target; link_libraries(), the LINK_LIBRARIES properties and any spelling
# of those commands but lower case fail, as each would let a library bring its own include
# directories. client_platform brings client/ as its include directory, which holds no engine header
# (client_independent checks it); httplib brings third_party/httplib and nlohmann_json
# third_party/nlohmann.
cmake_minimum_required(VERSION 3.20)

if(NOT DEFINED RELAY)
    get_filename_component(RELAY "${CMAKE_CURRENT_LIST_DIR}" DIRECTORY)
endif()
get_filename_component(RELAY "${RELAY}" ABSOLUTE)
get_filename_component(root "${RELAY}" DIRECTORY)
set(allowed "${RELAY}")
set(failed "")

# Fails if `command`, a command's name in lower case, is spelt in `text` in any other case. Its
# property's name in upper case is one such spelling.
function(check_lower_case shown text command)
    string(TOLOWER "${text}" lower)
    string(REGEX MATCHALL "${command}" any_case "${lower}")
    string(REGEX MATCHALL "${command}" lower_case "${text}")
    list(LENGTH any_case any_count)
    list(LENGTH lower_case lower_count)
    if(NOT any_count EQUAL lower_count)
        set(failed "${failed}${shown}: names ${command} other than in lower case\n" PARENT_SCOPE)
    endif()
endfunction()

# Every file: its #include lines of the "..." and <...> forms, and every line for a parent-directory
# component.
file(GLOB_RECURSE files LIST_DIRECTORIES false "${RELAY}/*")
list(SORT files)
list(LENGTH files file_count)
if(file_count EQUAL 0)
    string(APPEND failed "no files under ${RELAY}\n")
endif()
foreach(file IN LISTS files)
    file(RELATIVE_PATH shown "${root}" "${file}")
    file(STRINGS "${file}" lines REGEX "^[ \t]*#[ \t]*include[ \t]*[<\"]")
    foreach(line IN LISTS lines)
        if(line MATCHES "^[ \t]*#[ \t]*include[ \t]*[<\"]([^>\"]*)")
            set(path "${CMAKE_MATCH_1}")
            if(path MATCHES "(^|/)(engine|src)/")
                string(APPEND failed "${shown}: an engine header: ${line}\n")
            elseif(path MATCHES "^([/\\\\]|[A-Za-z]:)")
                string(APPEND failed "${shown}: a path that leaves relay/: ${line}\n")
            endif()
        endif()
    endforeach()
    file(STRINGS "${file}" lines REGEX "[.][.]")
    foreach(line IN LISTS lines)
        if(line MATCHES "(^|[ \t\"'(;:<=/\\\\])[.][.]([ \t\r\"');>/\\\\]|$)")
            string(APPEND failed "${shown}: a path that leaves relay/: ${line}\n")
        endif()
    endforeach()
endforeach()

# Every CMakeLists.txt: the targets it names, the include directories it adds, what it links and
# the paths it takes from the source tree's top.
file(GLOB_RECURSE lists LIST_DIRECTORIES false "${RELAY}/CMakeLists.txt")
list(SORT lists)
foreach(required "${RELAY}/CMakeLists.txt" "${RELAY}/tests/CMakeLists.txt")
    if(NOT required IN_LIST lists)
        string(APPEND failed "${required} is missing\n")
    endif()
endforeach()
foreach(list_file IN LISTS lists)
    file(RELATIVE_PATH shown "${root}" "${list_file}")
    get_filename_component(dir "${list_file}" DIRECTORY)
    file(READ "${list_file}" text)

    # A name starts where the character before it cannot be part of a target's name.
    if(text MATCHES "(^|[^A-Za-z0-9_.+-])(engine_[A-Za-z0-9_.+-]*)")
        string(APPEND failed "${shown}: names ${CMAKE_MATCH_2}\n")
    endif()

    check_lower_case("${shown}" "${text}" "include_directories")
    check_lower_case("${shown}" "${text}" "link_libraries")
    # An option starts after any character that cannot be part of a word, so after ':' and '>' in
    # SHELL: and generator expressions too.
    if(text MATCHES "(^|[^A-Za-z0-9_])-(I|isystem|iquote|idirafter|iwithprefix|-include-directory)")
        string(APPEND failed "${shown}: has an option that adds an include directory: -${CMAKE_MATCH_2}\n")
    endif()

    string(REGEX MATCHALL "(^|[^a-z_])(target_)?include_directories[ \t\r\n]*\\([^)]*\\)" calls "${text}")
    foreach(call IN LISTS calls)
        string(REGEX REPLACE "^[^a-z_]" "" call "${call}")  # the character before the command's name
        string(REGEX REPLACE "^.*include_directories[ \t\r\n]*\\(" "" inner "${call}")
        string(REGEX REPLACE "\\)$" "" inner "${inner}")
        string(REPLACE "\${CMAKE_CURRENT_SOURCE_DIR}" "${dir}" inner "${inner}")
        string(REPLACE "\${CMAKE_CURRENT_LIST_DIR}" "${dir}" inner "${inner}")
        string(REPLACE "\${PROJECT_SOURCE_DIR}" "${root}" inner "${inner}")
        string(REPLACE "\${CMAKE_SOURCE_DIR}" "${root}" inner "${inner}")
        if(inner MATCHES "\\$")
            string(APPEND failed "${shown}: an include directory that cannot be checked: ${call}\n")
            continue()
        endif()
        separate_arguments(items UNIX_COMMAND "${inner}")
        set(skip_target FALSE)
        if(call MATCHES "target_include_directories")
            set(skip_target TRUE)
        endif()
        foreach(item IN LISTS items)
            if(skip_target)
                set(skip_target FALSE)  # the target's name
                continue()
            endif()
            if(item MATCHES "^(SYSTEM|BEFORE|AFTER|PRIVATE|PUBLIC|INTERFACE)$")
                continue()
            endif()
            get_filename_component(path "${item}" ABSOLUTE BASE_DIR "${dir}")
            set(inside FALSE)
            foreach(base IN LISTS allowed)
                string(FIND "${path}/" "${base}/" at)
                if(at EQUAL 0)
                    set(inside TRUE)
                endif()
            endforeach()
            if(NOT inside)
                string(APPEND failed "${shown}: an include directory outside relay/: ${item}\n")
            endif()
        endforeach()
    endforeach()

    # What is linked: the client's own library for starting the engine, the vendored JSON and HTTP
    # libraries, and the system's threads, sockets and random source.
    string(REGEX MATCHALL "(^|[^a-z_])(target_)?link_libraries[ \t\r\n]*\\([^)]*\\)" calls "${text}")
    foreach(call IN LISTS calls)
        string(REGEX REPLACE "^[^a-z_]" "" call "${call}")
        if(NOT call MATCHES "^target_")
            string(APPEND failed "${shown}: links through link_libraries(): ${call}\n")
            continue()
        endif()
        string(REGEX REPLACE "^target_link_libraries[ \t\r\n]*\\(" "" inner "${call}")
        string(REGEX REPLACE "\\)$" "" inner "${inner}")
        separate_arguments(items UNIX_COMMAND "${inner}")
        list(LENGTH items item_count)
        if(item_count GREATER 0)
            list(REMOVE_AT items 0)  # the target's name
        endif()
        foreach(item IN LISTS items)
            if(NOT item MATCHES "^(PRIVATE|PUBLIC|INTERFACE|client_platform|nlohmann_json|httplib|Threads::Threads|ws2_32|bcrypt)$")
                string(APPEND failed "${shown}: links something but client_platform, nlohmann_json, httplib, Threads::Threads, ws2_32 and bcrypt: ${item}\n")
            endif()
        endforeach()
    endforeach()

    # Paths from the source tree's top, outside the include directories checked above, and, in
    # relay/tests/CMakeLists.txt, outside the arguments of add_test().
    string(REGEX REPLACE "(^|[^a-z_])(target_)?include_directories[ \t\r\n]*\\([^)]*\\)" "\\1" outside "${text}")
    if(list_file STREQUAL "${RELAY}/tests/CMakeLists.txt")
        string(REGEX REPLACE "(^|[^a-z_])add_test[ \t\r\n]*\\([^)]*\\)" "\\1" outside "${outside}")
    endif()
    string(REGEX MATCHALL "\\$\\{([A-Za-z0-9_]*SOURCE_DIR|CMAKE_HOME_DIRECTORY)\\}" tops "${outside}")
    list(REMOVE_ITEM tops "\${CMAKE_CURRENT_SOURCE_DIR}")
    list(LENGTH tops top_count)
    if(top_count GREATER 0)
        list(GET tops 0 top)
        string(APPEND failed "${shown}: a path from the source tree's top, which leaves relay/: ${top}\n")
    endif()
endforeach()

if(NOT failed STREQUAL "")
    message("${failed}")
    message(FATAL_ERROR "relay/ does not stand alone: see above")
endif()
list(LENGTH lists list_count)
message("relay/ stands alone: ${file_count} files and ${list_count} CMakeLists.txt checked")
