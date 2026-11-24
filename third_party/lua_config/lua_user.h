/* Included by the vendored lua.h through LUA_USER_H, for the `lua` target only.
** Not part of the Lua release; see third_party/VERSIONS.md. */
#ifndef ENGINE_LUA_USER_H
#define ENGINE_LUA_USER_H

/* Replaces the address-and-time seed in lauxlib.c, so luaL_makeseed() returns 0. */
#define luai_makeseed()	0u

/* Writes a fixed text in place of an address in lua_pushfstring's '%p', so tostring({}) is
** "table: (address withheld)" on every run and platform. Returns the length, as l_sprintf. */
#undef lua_pointer2str
#define lua_pointer2str(buff,sz,p)	((void)(p), l_sprintf(buff,sz,"%s","(address withheld)"))

/* Reads a hexadecimal numeral with strtod, as luaconf.h has it without LUA_USE_C89, so Windows
** reads one as Linux does instead of with lobject.c's own reader. On Windows that strtod is
** mingw-w64's __mingw_strtod, which lprefix.h's _XOPEN_SOURCE selects, not UCRT's, which
** misreads some hexadecimal numerals; see third_party/VERSIONS.md. */
#undef lua_strx2number
#define lua_strx2number(s,p)	lua_str2number(s,p)

#endif
