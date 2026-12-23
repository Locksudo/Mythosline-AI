# Small-server check (by hand)

The design promises that the engine and the relay run on a cheap server: one virtual processor and 512 MB of
memory (`DESIGN.md`, section 3). The automated tests hold them to its limits on ordinary machines. This check does
it once on a real one. It passes if

| | Limit |
|---|---|
| the engine's memory, on a chronicle of over 1,000 entities | under 100 MB |
| the engine's time for a turn, without the model | under 50 ms |
| the relay's memory | under 50 MB |

It needs **no API key**: every reply comes from a test case. Never put a key on the server. It takes about 45
minutes, and a few cents of rent.

## Before you start

- **The server.** Rent the smallest Linux machine that has 1 virtual processor of the ordinary kind (x86-64, also
  called amd64, not ARM) and 512 MB of memory, with Ubuntu 22.04, Ubuntu 24.04 or Debian 12, and give it your
  public SSH key when you make it. Many providers rent one by the hour. For example, on 23 December 2026
  DigitalOcean's smallest cost 0.6 cents an hour, or 4 dollars a month
  ([its prices](https://www.digitalocean.com/pricing/droplets)). A server that is only switched off is usually still
  charged for: step 6 deletes it.
- **Your own machine**, with the repository, a build environment for it as the top-level `README.md` says, and two
  browsers.
- **Where to type.** Each block below says where it goes. On Windows, "your machine, to build" is the "MSYS2
  UCRT64" shell, and "your machine, to connect" is PowerShell, which has Windows' own `ssh` and `scp`. On Linux, any
  shell will do for both.
- `203.0.113.7` stands for the server's address, `root` for its user, and `0.7.0-rc1` for the candidate's version:
  put yours in their place.

## Steps

1. **Write the large chronicle**, on your machine, to build. A program of the automated tests writes it: the
   starter, grown by 1,000 people, places and other entities, with the test cases that play it. In a clone of the
   repository:

   ```
   git checkout v0.7.0-rc1
   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
   cmake --build build --target acceptance_chronicle_scale
   ./build/tests/acceptance/acceptance_chronicle_scale examples/v5_starter build/chronicle
   tar -czf build/chronicle.tar.gz -C build/chronicle experience
   ```

   The fourth line plays the chronicle too, which takes a few seconds, and leaves it in
   `build/chronicle/experience`. The last packs it, since it is over a thousand small files.

2. **Copy it to the server**, from your machine, to connect, in the clone's top directory:

   ```
   scp build/chronicle.tar.gz root@203.0.113.7:
   ```

3. **Look at the server, and install the archive.** Connect, `ssh root@203.0.113.7`, and there:

   ```
   nproc
   free -m
   uname -m
   ```

   They print `1`; a `total` of memory a little under 512; and `x86_64`. Then, with `sudo` before the two `apt`
   commands if you are not `root`:

   ```
   apt update
   apt install -y curl libcurl4 ca-certificates
   VERSION=0.7.0-rc1
   RELEASE=https://github.com/Locksudo/Mythosline-AI/releases/download/v$VERSION
   curl -fLO "$RELEASE/mythosline-$VERSION-linux-x86_64.tar.gz"
   curl -fLO "$RELEASE/SHA256SUMS"
   sha256sum --check --ignore-missing SHA256SUMS
   tar -xzf "mythosline-$VERSION-linux-x86_64.tar.gz"
   tar -xzf chronicle.tar.gz
   BIN=$PWD/mythosline-$VERSION-linux-x86_64/bin
   EXAMPLES=$PWD/mythosline-$VERSION-linux-x86_64/share/mythosline/examples
   "$BIN/mythosline" --version
   ```

   `sha256sum` prints the archive's name and `OK`, and the last line the candidate's version.

4. **The engine**, on the server, on the large chronicle:

   ```
   for i in 1 2 3; do "$BIN/mythosline" test experience --stats | tail -n 3; done
   ```

   Each run prints

   ```
   13 tests: 13 passed, 0 failed
   peak memory: <n> MB
   slowest turn: <n> ms
   ```

   **It passes if every run's memory is under 100 MB, and at least one run's slowest turn is under 50 ms.** The time
   is that of one turn out of several hundred, by the clock, and a cheap server shares its processor and its disk
   with other people's, so a pause can put a run over the limit that has nothing to do with the engine. A turn that
   is slow in itself is slow every time. So if all three runs are over, make the line twice more, and note every
   figure: nine runs over the limit is a failed check. For scale, one processor of a shared cloud machine gave
   39 MB every time, and from 29 to 100 ms, most of them between 30 and 50.

5. **The relay, played from two browsers.** On the server, in the same shell:

   ```
   "$BIN/mythosline-relay" --log relay.log "$BIN/mythosline" "$EXAMPLES/v5_coterie" --scripted "$EXAMPLES/v5_coterie/scenes/tests/coterie.toml"
   ```

   It prints a link for each player, on `http://127.0.0.1:8080`. The relay listens on the server alone, and speaks
   plain HTTP, so don't open its port to the world: an **SSH tunnel** carries it to your machine. In a second
   window of your machine, to connect:

   ```
   ssh -N -L 8080:127.0.0.1:8080 root@203.0.113.7
   ```

   It prints nothing and stays running. Now the links work on your machine as they stand: open Wren's in one
   browser and Ash's in the other. Play the four turns that `RELAY_CHECK.md` lists under "What each page shows",
   each typed on its own player's page: turns 1 and 3 on Wren's, and turns 2 and 4 on Ash's. Both pages must show
   each turn as the list says. (If something on your own machine has port 8080, write `-L 8765:127.0.0.1:8080`, and
   change `8080` to `8765` in the links.)

   With both pages still open, read each program's highest memory so far, in a third window, connected with
   `ssh root@203.0.113.7`:

   ```
   grep VmHWM /proc/$(pidof mythosline)/status
   grep VmHWM /proc/$(pidof mythosline-relay)/status
   ```

   Each prints a line such as `VmHWM:     12336 kB`; 1,024 kB are 1 MB. **It passes if the engine's is under
   100 MB, and the relay's under 50 MB.** Expect about 12 MB and 5 MB.

   Type `/quit` at the relay. Both pages say `[The session is over.]`, and `echo $?` prints `0`. End the tunnel
   with **Ctrl+C**.

6. **Delete the server**, at the provider: delete or destroy it, rather than switch it off, and see that it has
   gone from the provider's list and that nothing more is charged for it, such as a disk or an address. On your
   machine, delete what step 1 wrote: `rm -rf build/chronicle build/chronicle.tar.gz`.

No key was used, so there is none to take out. If you set one in a shell of your own for another check,
`unset ANTHROPIC_API_KEY` there.

## What to report

- The version, the provider and the kind of server, its system, and what `nproc` and `free -m` printed.
- Every line of step 4.
- Whether both pages showed step 5's four turns as the list says, and the two `VmHWM` lines.
- That the server is deleted, and what it cost.

Leave out the server's address and the keys in the links.
