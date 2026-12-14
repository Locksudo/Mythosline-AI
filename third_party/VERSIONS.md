# Vendored libraries

Every file here is the upstream file, unchanged. Downloaded on 2026-11-23, except cpp-httplib
(2026-12-14). Each SHA-256 below is of the file as downloaded.

## toml++ 3.5.1

- Source: <https://github.com/marzer/tomlplusplus/releases/tag/v3.5.1> (released 2026-11-22)
- `tomlplusplus/toml.hpp` from <https://github.com/marzer/tomlplusplus/releases/download/v3.5.1/toml.hpp>
  - SHA-256 `5825db469880415c1698c6f4fa3197b68cd0d14aafcc73abc3703fb5dfe7091a`
  - The project publishes no checksum; this file is byte-identical to `toml.hpp` at tag `v3.5.1`.
- `tomlplusplus/LICENSE` from <https://raw.githubusercontent.com/marzer/tomlplusplus/v3.5.1/LICENSE> (MIT)
  - SHA-256 `529bc3900a9571e49db285b0df432397e70b881cc3bf48de6667ae74ff4b06d8`

## nlohmann/json 3.12.0

- Source: <https://github.com/nlohmann/json/releases/tag/v3.12.0> (released 2025-04-11)
- `nlohmann/json.hpp` from <https://github.com/nlohmann/json/releases/download/v3.12.0/json.hpp>
  - SHA-256 `aaf127c04cb31c406e5b04a63f1ae89369fccde6d8fa7cdda1ed4f32dfc5de63`
  - Matches the SHA-256 published in the release notes.
- `nlohmann/LICENSE.MIT` from <https://raw.githubusercontent.com/nlohmann/json/v3.12.0/LICENSE.MIT> (MIT)
  - SHA-256 `46a65cffd1ea955132d95a8dd921640714a8d6b537d2e4e482d31145ae95b603`

## Lua 5.5.1

- Source: <https://www.lua.org/ftp/lua-5.5.1.tar.gz> (archive dated 2026-07-24)
  - SHA-256 `1c4b4068d67061f2a2231ad2b5422e77acea1487ea9890f6320af614f4373dce`
  - Matches the SHA-256 published on <https://www.lua.org/ftp/>.
- `lua/src/` is the archive's `src/` directory, complete. The `lua` target compiles every `.c`
  file in it except `lua.c` and `luac.c` (the release has no `onelua.c`).
- `lua/LICENSE` is the copyright notice from the end of `lua/src/lua.h` (MIT).

### Build configuration

- Compiled as C99 with GNU extensions (`-std=gnu99`, as Lua's own Makefile), warnings off.
- Lua's generic configuration: neither `LUA_USE_LINUX` nor `LUA_USE_POSIX` is defined, so there
  is no `dlopen` and no POSIX call on Linux. On Windows, `luaconf.h` turns on `LUA_USE_WINDOWS`
  by itself. Links `libm` on Linux.

### Fixed hash seed of 0

Lua mixes a seed into every string hash, and the seed decides the order in which `pairs` visits a
table. In 5.5.1 the seed reaches the state like this:

- `lua_newstate(f, ud, seed)` (`lstate.c`) stores the `seed` argument it is given.
- `luaL_newstate()` (`lauxlib.c`) passes `luaL_makeseed(NULL)`, which returns `luai_makeseed()`.
  Unless `luai_makeseed` is already defined as a macro, `lauxlib.c` defines it as a function that
  mixes a stack address and `time(NULL)`.

What the build does: the `lua` target is compiled with `LUA_USER_H="lua_user.h"` and with
`lua_config/` on its private include path. `lua.h` includes `LUA_USER_H` when it is defined
(its "generic extra include file" hook), and `lua_config/lua_user.h` defines
`luai_makeseed()` as `0u`. So `luaL_makeseed` returns 0 and `luaL_newstate()` creates every state
with seed 0. The `vendored_libraries` test checks that `luaL_makeseed(nullptr)` is 0.

The same macro also fixes the two other places 5.5.1 calls `luaL_makeseed`: the initial seed of
`math.random` (`lmathlib.c`), and the pivot that `table.sort` randomises on large unbalanced
arrays (`ltablib.c`), which would otherwise change the order of equal elements between runs.

For BRIEF-S1-06: a state made with `luaL_newstate()` already has seed 0. A state made with
`lua_newstate` directly must pass 0 as its third argument. This covers hashing only; the clock
(`os.time`, `os.clock`) and `math.random` are left for the sandbox to withhold, and addresses
are covered below.

### No addresses in printed text

Replays must be exact, and an address changes from run to run. Lua prints a table, function,
userdata or thread that has no `__tostring` as its type and its address (`tostring`, and
`string.format`'s `%s`): `luaL_tolstring` (`lauxlib.c`) uses `lua_pushfstring`'s `%p`, which
`lobject.c` writes with the macro `lua_pointer2str`. `luaconf.h` defines that macro
unconditionally, and that is its only use; nothing in Lua relies on the text being distinct for
distinct objects.

What the build does: `lua_config/lua_user.h` `#undef`s `lua_pointer2str` and redefines it to
write `(address withheld)` in place of the address, so `tostring({})` is
`table: (address withheld)` on every run and platform.

`string.format`'s own `%p` (`lstrlib.c`) calls `l_sprintf` directly and is not reached by the
macro; the script host (BRIEF-S1-06) refuses it instead.

Not fixed by the build: once a table holds a key that is a table, function or userdata (such as
`engine`), the place of every key in it, strings and integers included, can depend on that key's
address, even after the key is removed and the table resized. So `pairs` and `next` can visit
all the keys of such a table in an order that changes from run to run. Lua also names a function
in some error messages by walking the library tables with `next`, so where a function has two
names, a table, function or userdata key stored in a shared library table can change which name
the message gives. Not depending on that order is a rule for script authors, not something the
build fixes.

### No hexadecimal floats in printed text

`string.format`'s `%a` and `%A` write a float in hexadecimal. On Windows `luaconf.h` turns on
`LUA_USE_C89`, so `lstrlib.c` writes them with Lua's own `lua_number2strx`; on Linux `luaconf.h`
defines `lua_number2strx` as `l_sprintf`, which is the C library's `snprintf`. The two are
different code, so the script host (BRIEF-S1-06) refuses both conversions, as it refuses `%p`.

### Hexadecimal numerals and `math.log` the same on both platforms

`LUA_USE_C89` also leaves `lua_strx2number` undefined, so on Windows `lobject.c` reads a
hexadecimal float numeral, one with a `.` or a `p` (in source, in `tonumber`, in string
arithmetic, and wherever a library function or `engine.roll` takes a string for a number), with
its own code, which rounds at every digit, while on Linux `luaconf.h` defines it as
`lua_str2number`, the C library's `strtod`, which rounds once; `lua_config/lua_user.h` `#undef`s
`lua_strx2number` and defines it as `lua_str2number(s,p)`, so both platforms read hexadecimal
float numerals with `strtod`. Hexadecimal integers such as `0xFF` are read by `l_str2int` on both
platforms and were never affected.

On Windows that `strtod` is mingw-w64's own (`__mingw_strtod`), not UCRT's, as Lua's `sprintf`
is `__mingw_sprintf`: `lprefix.h` defines `_XOPEN_SOURCE` in every Lua source before `luaconf.h`
turns on `LUA_USE_C89`, and mingw-w64's `_mingw.h` then turns on `__USE_MINGW_ANSI_STDIO`. This
matters: UCRT's `strtod` misreads some hexadecimal numerals (`0x1.fffffffffffff8p-1023` as
1.7800590868057611e-307, where it is 2^-1022), so the script tests check that numeral, and a
build that fell back to UCRT's `strtod` would fail them. `__mingw_sprintf` differs from glibc in
one case a script can reach: with the `#` flag and an empty or zero precision (`%#.0o`), it
prints 0 in octal as nothing, where glibc prints `0` as C99 says, so the script host refuses an
`o` conversion written that way.

`LUA_USE_C89` also switches off the base-2 branch of `math.log` (`lmathlib.c`), so on Windows
`math.log(x, 2)` is `log(x)/log(2)`; the script host (BRIEF-S1-06) replaces `math.log` with its
own function, which does what `lmathlib.c` does without `LUA_USE_C89`, so both platforms use
`log2`.

## cpp-httplib 0.70.0

Added by BRIEF-S5-02 for the relay (design section 19, D-061). Downloaded on 2026-12-14.

- Source: <https://github.com/yhirose/cpp-httplib/tree/v0.70.0> (the tag `v0.70.0`, which points at
  commit `1f59c57662156cc07bd7638b68534d90b430dff1`). The file on `master` carries the same
  version number but is newer; this is the file at the tag.
- `httplib/httplib.h` from <https://raw.githubusercontent.com/yhirose/cpp-httplib/v0.70.0/httplib.h>
  - SHA-256 `afeedaf2711c84793bfd09c9a20abf1b67747163f9b0be72f860e93de8ddba55`
  - The project publishes no checksum; this matches the SHA-256 the design pass recorded on
    2026-12-14. The header defines `CPPHTTPLIB_VERSION` as `"0.70.0"`.
- `httplib/LICENSE` from <https://raw.githubusercontent.com/yhirose/cpp-httplib/v0.70.0/LICENSE> (MIT)
  - SHA-256 `4b45cbe16d7b71b89ae6127e26e0d90a029198ca5e958ad8e3d0b8bbed364d8b`

### Build configuration

- The `httplib` target is an interface library: the header is compiled into each program that
  includes it. Only the relay and its tests under `relay/` link it; no engine code includes it.
- No TLS and no compression: none of `CPPHTTPLIB_OPENSSL_SUPPORT`, `CPPHTTPLIB_ZLIB_SUPPORT`,
  `CPPHTTPLIB_BROTLI_SUPPORT` or `CPPHTTPLIB_ZSTD_SUPPORT` is defined, so it brings in no further
  library.
- Links the platform's threads (`Threads::Threads`): the server answers each connection on a
  thread from a pool.
- On Windows, also links Winsock (`ws2_32`) and defines `_WIN32_WINNT=0x0A00` (Windows 10). The
  header refuses to build for an earlier Windows, and its own `#pragma comment(lib, "ws2_32.lib")`
  works only with Microsoft's compiler, so MinGW needs the library named.
- Upstream's README says that "Cygwin and MSYS2 including MinGW are neither supported nor tested".
  The test `relay_stream_proof` (BRIEF-S5-02) proves the parts the relay uses on both platforms,
  in the continuous-integration workflow, before the relay is built on it (D-070).
