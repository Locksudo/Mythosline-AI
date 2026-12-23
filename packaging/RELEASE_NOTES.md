Mythosline-AI is a small engine for tabletop role-playing games in which an AI runs the game, as its
*Storyteller*, for one player or a small group. You play at a terminal or in a web browser. The three examples
are for Vampire: The Masquerade 5th Edition, and you can write games of your own.

## How to start

1. Download the archive for your system, and unpack it. It needs no installing.
   - **Windows** 10 (version 1903) or later: the `.zip`, which holds everything it needs.
   - **Linux** (Ubuntu 22.04, Debian 12, or later): the `.tar.gz`. It also needs libcurl:
     `sudo apt install libcurl4 ca-certificates`.
2. Follow the `README.txt` in it. The first commands play a scripted scene, with no key and at no cost.

`SHA256SUMS` holds the SHA-256 sum of each archive, to check a download against.

## What it costs

The engine is free. Playing with the AI needs **your own Anthropic API key**, and Anthropic charges you for what
you use. As a guide and not a promise: in a test in December 2026 a turn cost about 8 US cents on Claude Opus 5.5,
so a night of thirty turns would come to about $2.40. The default model is now Claude Opus 5.6, and the price depends
on the model, the game and how much you write.

## What to know first

- **This is version 0.** Each version can carry over the saves of the version before it, with
  `mythosline carry`. Nothing else about the formats is promised yet.
- **The programs are not signed,** so Windows may warn you before it runs one: choose "More info", then "Run
  anyway".
- One person runs the project, and promises no support.
- The engine is under the MIT licence. The three examples hold World of Darkness material, used under Paradox
  Interactive's Dark Pack agreement: it is not official, and may not be used commercially.
