# Windows names (BRIEF-S5-04, design section 3, D-027): every Windows program, the engine, the client
# and the relay, carries the application manifest cmake/utf8.manifest, which declares UTF-8 as its
# active code page. Then the narrow command line the C runtime hands main(), and the narrow paths a
# program hands Windows, are UTF-8, so a path in any script can be named on the command line. On
# Windows 10 before version 1903 the declaration is ignored.
#
# Included once by the top-level CMakeLists.txt, after it has enabled the RC language on Windows.
#
#   engine_utf8_manifest(<target>)
#
# On Windows, builds the manifest into the program <target> as its resource RT_MANIFEST (type 24)
# with ID 1. Elsewhere it does nothing.
#
# The manifest, cmake/utf8.manifest, holds the declaration and, since it replaces MSYS2's default
# manifest, that one's entries: requestedExecutionLevel asInvoker and every supportedOS. Nothing
# else: longPathAware, a DPI setting or a dependency on the common-controls library would each
# change how the programs behave in a way no decision covers. activeCodePage belongs to the
# namespace http://schemas.microsoft.com/SMI/2019/WindowsSettings and windowsSettings to
# urn:schemas-microsoft-com:asm.v3; the prefix asmv3 lets the first be the default namespace inside
# windowsSettings, so the element is written <activeCodePage>, as the test windows_manifest looks
# for it.
#
# The resource is compiled once, by CMake's own support for .rc sources (windres under MinGW), into
# the object library utf8_manifest, whose object file each program then links. It is not added to
# each program as a source of its own, because a program's compile options apply to its .rc sources
# too, and windres refuses the warning options (-Wall, -Wextra) the programs compile with.
#
# One manifest per program: MSYS2's GCC also links its own default manifest, default-manifest.o
# from the package mingw-w64-ucrt-x86_64-windows-default-manifest, into every program, after the
# program's own objects. Both are RT_MANIFEST with ID 1; the default one is in language 0
# (neutral), this one in English (United States) (see utf8.rc). The GNU linker, merging the two,
# keeps this one and drops the default one, which comes after it, so each program ends up with this
# manifest alone and nothing needs to keep GCC from linking default-manifest.o. Seen on 2026-12-14
# with the toolchain the workflow installs (MSYS2 UCRT64: binutils 2.47-5, GCC 16.2.0-7,
# windows-default-manifest 20260815-1), where the link kept this manifest alone with it in language
# 0 as well; and with binutils 2.41 cross-compiling from Linux. The test windows_manifest
# (tests/windows/) checks it on every build: it fails if a program has no manifest, more than one,
# or one that does not declare UTF-8.

if(WIN32)
    set(UTF8_MANIFEST_FILE "${CMAKE_CURRENT_LIST_DIR}/utf8.manifest")
    set(utf8_manifest_rc "${CMAKE_BINARY_DIR}/utf8_manifest/utf8.rc")
    configure_file("${CMAKE_CURRENT_LIST_DIR}/utf8.rc" "${utf8_manifest_rc}" @ONLY)
    add_library(utf8_manifest OBJECT "${utf8_manifest_rc}")
    # windres reads the manifest itself, which CMake's scan of the script's #include lines does not
    # see: so the resource is built again whenever the manifest changes.
    set_source_files_properties("${utf8_manifest_rc}" PROPERTIES OBJECT_DEPENDS "${UTF8_MANIFEST_FILE}")
endif()

function(engine_utf8_manifest target)
    if(WIN32)
        target_sources(${target} PRIVATE $<TARGET_OBJECTS:utf8_manifest>)
    endif()
endfunction()
