# Licence files that an MSYS2 package lacks

`packaging/make_archive.cmake` puts the licence files of every MSYS2 package whose library files the Windows archive
carries into the archive. Most packages hold their own. For one that holds none, the script takes the directory here
that has the package's name, and it stops if there is none.

| Directory | Where the files are from, unchanged |
|---|---|
| `mingw-w64-ucrt-x86_64-libidn2` | the source of libidn2 2.3.8, https://gitlab.com/libidn/libidn2/-/tree/v2.3.8 |

Each new version of such a library may change its licence: compare the files when the package's version, which
`PACKAGES.txt` in the archive names, is no longer the one above.
