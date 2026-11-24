/* Included by the vendored lua.h through LUA_USER_H, for the `lua` target only.
** Not part of the Lua release; see third_party/VERSIONS.md. */
#ifndef ENGINE_LUA_USER_H
#define ENGINE_LUA_USER_H

/* Replaces the address-and-time seed in lauxlib.c, so luaL_makeseed() returns 0. */
#define luai_makeseed()	0u

#endif
