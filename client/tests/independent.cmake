# The client stands alone (BRIEF-S3-02, test 16). Run with cmake -P, it fails if any file under
# client/ has an #include that names engine/ or a path that leaves client/, or if a CMakeLists.txt
# under client/ names a target whose name starts with the engine's prefix (engine and an
# underscore), adds an include directory outside client/ and third_party/nlohmann, or links
# anything but nlohmann_json and client_platform, the client's own library defined under client/
# (BRIEF-S5-06).
#
#   -DCLIENT=<directory>   the client's directory; without it, the one above this script's
#
# A path leaves client/ through a parent-directory component (two dots with a separator, a space,
# a quote, a bracket, ';', ':', '<', '=' or the line's start before them, and a separator, a space,
# a quote, a bracket, ';', '>' or the line's end after them), in any line of any file; in an
# #include, also by being absolute; and in a CMakeLists.txt, also through a variable that names the
# source tree's top (CMAKE_SOURCE_DIR, PROJECT_SOURCE_DIR, CMAKE_HOME_DIRECTORY, or any other
# <name>_SOURCE_DIR but CMAKE_CURRENT_SOURCE_DIR) anywhere but in an include directory.
#
# Any word in a CMakeLists.txt that starts with the engine's prefix counts as a target's name, in a
# comment or a test's name too, so none may use it. Include directories are checked where they are
# named, in include_directories() and target_include_directories(), with the source directories'
# variables put in; a path holding any other variable or a generator expression cannot be checked
# and fails, as do the INCLUDE_DIRECTORIES properties, -I and the other options that add include
# directories, and any spelling of those commands but lower case. What is linked is checked in
# target_link_libraries(), where only nlohmann_json, client_platform and the PRIVATE, PUBLIC and
# INTERFACE keywords may follow the target; link_libraries(), the LINK_LIBRARIES properties and any
# spelling of those commands but lower case fail, as each would let a library bring its own include
# directories.
cmake_minimum_required(VERSION 3.20)

if(NOT DEFINED CLIENT)
    get_filename_component(CLIENT "${CMAKE_CURRENT_LIST_DIR}" DIRECTORY)
endif()
get_filename_component(CLIENT "${CLIENT}" ABSOLUTE)
get_filename_component(root "${CLIENT}" DIRECTORY)
set(allowed "${CLIENT}" "${root}/third_party/nlohmann")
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
file(GLOB_RECURSE files LIST_DIRECTORIES false "${CLIENT}/*")
list(SORT files)
list(LENGTH files file_count)
if(file_count EQUAL 0)
    string(APPEND failed "no files under ${CLIENT}\n")
endif()
foreach(file IN LISTS files)
    file(RELATIVE_PATH shown "${root}" "${file}")
    file(STRINGS "${file}" lines REGEX "^[ \t]*#[ \t]*include[ \t]*[<\"]")
    foreach(line IN LISTS lines)
        if(line MATCHES "^[ \t]*#[ \t]*include[ \t]*[<\"]([^>\"]*)")
            set(path "${CMAKE_MATCH_1}")
            if(path MATCHES "engine/")
                string(APPEND failed "${shown}: an engine header: ${line}\n")
            elseif(path MATCHES "^([/\\\\]|[A-Za-z]:)")
                string(APPEND failed "${shown}: a path that leaves client/: ${line}\n")
            endif()
        endif()
    endforeach()
    file(STRINGS "${file}" lines REGEX "[.][.]")
    foreach(line IN LISTS lines)
        if(line MATCHES "(^|[ \t\"'(;:<=/\\\\])[.][.]([ \t\r\"');>/\\\\]|$)")
            string(APPEND failed "${shown}: a path that leaves client/: ${line}\n")
        endif()
    endforeach()
endforeach()

# Every CMakeLists.txt: the targets it names, the include directories it adds, what it links and
# the paths it takes from the source tree's top.
file(GLOB_RECURSE lists LIST_DIRECTORIES false "${CLIENT}/CMakeLists.txt")
list(SORT lists)
foreach(required "${CLIENT}/CMakeLists.txt" "${CLIENT}/tests/CMakeLists.txt")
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
                string(APPEND failed "${shown}: an include directory outside client/ and third_party/nlohmann: ${item}\n")
            endif()
        endforeach()
    endforeach()

    # What is linked: nlohmann_json, and client_platform, which is defined here under client/ and
    # brings only client/ as its include directory; anything else may bring include directories
    # with it.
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
            if(NOT item MATCHES "^(PRIVATE|PUBLIC|INTERFACE|nlohmann_json|client_platform)$")
                string(APPEND failed "${shown}: links something but nlohmann_json and client_platform: ${item}\n")
            endif()
        endforeach()
    endforeach()

    # Paths from the source tree's top, outside the include directories checked above.
    string(REGEX REPLACE "(^|[^a-z_])(target_)?include_directories[ \t\r\n]*\\([^)]*\\)" "\\1" outside "${text}")
    string(REGEX MATCHALL "\\$\\{([A-Za-z0-9_]*SOURCE_DIR|CMAKE_HOME_DIRECTORY)\\}" tops "${outside}")
    list(REMOVE_ITEM tops "\${CMAKE_CURRENT_SOURCE_DIR}")
    list(LENGTH tops top_count)
    if(top_count GREATER 0)
        list(GET tops 0 top)
        string(APPEND failed "${shown}: a path from the source tree's top, which leaves client/: ${top}\n")
    endif()
endforeach()

if(NOT failed STREQUAL "")
    message("${failed}")
    message(FATAL_ERROR "client/ does not stand alone: see above")
endif()
list(LENGTH lists list_count)
message("client/ stands alone: ${file_count} files and ${list_count} CMakeLists.txt checked")
