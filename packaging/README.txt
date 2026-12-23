Mythosline-AI @ENGINE_VERSION@

A small engine for tabletop role-playing games in which an AI runs the game, as its Storyteller, for one
player or a small group. Its home is https://github.com/Locksudo/Mythosline-AI, where the README says how to
play and how to write a game of your own.

This is version 0: anything about it may still change, and nobody promises support.


What is here

  bin/                          the three programs, and on Windows the library files they load
    mythosline                  the engine: play a game at the terminal, check one, and more
    mythosline-client           a text client that shows each reply as it arrives
    mythosline-relay            lets each player play from a web browser
  share/mythosline/examples/    three small games for Vampire: The Masquerade 5th Edition
  share/mythosline/licences/    the licences

Keep the directories together: the relay finds its page in share/mythosline/.


Before you start

On Windows you need Windows 10 version 1903 or later, and nothing else. The programs are not signed, so
Windows may say that it protected your PC when you first run one: choose "More info", then "Run anyway".

On Linux you need version 2.35 or later of the GNU C library (Ubuntu 22.04, Debian 12 or later), and
libcurl. On Debian and Ubuntu:

  sudo apt install libcurl4 ca-certificates


Trying it, with no key and at no cost

In a terminal, in the directory this file is in. On Linux:

  bin/mythosline --version
  bin/mythosline-client bin/mythosline share/mythosline/examples/v5_sample --scripted share/mythosline/examples/v5_sample/scenes/tests/gate_guard.toml

On Windows, in PowerShell:

  bin\mythosline --version
  bin\mythosline-client bin\mythosline share\mythosline\examples\v5_sample --scripted share\mythosline\examples\v5_sample\scenes\tests\gate_guard.toml

The second command plays one turn of a scene whose dice and replies were written in advance. Type anything at
the >, then /quit.


Playing with the AI

This needs your own Anthropic API key, and Anthropic charges you for what you use. The programs read the key
from the environment variable ANTHROPIC_API_KEY. Set it for one terminal, and ask whether it is accepted, which
costs nothing. Don't type the key as part of a command, which the terminal would keep in its history: the first
line below waits for you to paste it and press Enter. Put a directory of your own after --save: the whole story
is kept there.

On Linux:

  read -rs ANTHROPIC_API_KEY && export ANTHROPIC_API_KEY
  bin/mythosline check-key
  bin/mythosline play share/mythosline/examples/v5_starter --save my-chronicle

On Windows, in PowerShell:

  $env:ANTHROPIC_API_KEY = Read-Host "Your key"
  Clear-Host
  bin\mythosline check-key
  bin\mythosline play share\mythosline\examples\v5_starter --save my-chronicle

/quit stops playing, and the same command goes on where it stopped. /close ends a session, and the same command
then opens the next one. The text client plays the same game; on Windows, write bin\ and share\ here and below:

  bin/mythosline-client bin/mythosline share/mythosline/examples/v5_starter --save my-chronicle

For two players, each in a web browser, start the relay, and give each player their own link of the two it
prints. They work on this computer only, unless you use --listen: read about that in the README at the address
above first. /quit stops the relay.

  bin/mythosline-relay bin/mythosline share/mythosline/examples/v5_coterie --save my-coterie

Each program lists all it can do with --help.


Licences

Mythosline-AI is under the MIT licence: share/mythosline/licences/mythosline/LICENSE. The licences of the code
built into the programs (toml++, Lua, nlohmann/json and cpp-httplib) are beside it.

The three examples hold World of Darkness material that belongs to Paradox Interactive AB. It is not official,
and may not be used commercially: see share/mythosline/examples/NOTICE.md.

The library files in the Windows archive's bin/ (libcurl, the libraries it loads, and GCC's run-time libraries)
are MSYS2's, unchanged. share/mythosline/licences/PACKAGES.txt lists each one with its package, version and
licence, and the licence files are in directories named after the packages. Some are under the LGPL: you may
replace those files with your own builds of the same libraries. The source of each is MSYS2's source package of
the same version, whose address PACKAGES.txt gives; https://packages.msys2.org has a page for every package.
