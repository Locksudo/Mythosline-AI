# Vendored libraries

Every file here is the upstream file, unchanged. Downloaded on 2026-11-23. Each SHA-256 below is
of the file as downloaded.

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
(`os.time`, `os.clock`), `math.random`, and addresses in `tostring` of tables and functions are
left for the sandbox to withhold.
