# Release check: the list

What must pass before a release goes out (`DECISIONS.md`, D-116). The automated tests make the first line; a
person makes the rest, on the archives of a **release candidate**, a version tag such as `v0.7.0-rc1` that GitHub
shows as a pre-release. `README.md`, under "Making a release", says how to tag one. When every line has passed, the
final tag goes on the same commit as the last candidate.

The checks stand in the order to make them: what is free and quick first, and **nothing that costs money until
line 4 has printed `accepted`**. Copy the table into your own notes for each release, and fill in its last three
columns there: the candidate's version, the date, and the result, `passed` or what went wrong.

| | The check | Its steps | Where | Key | Time | Cost, US dollars | Candidate | Date | Result |
|---|---|---|---|---|---|---|---|---|---|
| 1 | The automated tests pass on Linux and Windows, and both archives are made, proven and published | Line 1, below | GitHub | no | 5 min | none | | | |
| 2 | The archive runs on a machine with no developer tools | Line 2, below | a clean Windows | no | 20 min | none | | | |
| 3 | The relay's page shows what it should, in Edge and one other browser | `RELAY_CHECK.md` | Windows | no | 40 min | none | | | |
| 4 | The key is accepted | `LIVE_CHECK.md`, "Setting up, for every part" | Windows | yes | 5 min | none | | | |
| 5 | The engine and the relay keep to their limits on a small server | `SMALL_SERVER_CHECK.md` | a rented Linux server, and your own machine | no | 45 min | a few cents of rent | | | |
| 6 | Saving, stopping and continuing | `LIVE_CHECK.md`, part 1 | Windows | yes | 20 min | about 0.40 | | | |
| 7 | The cache, the ceiling and the summary | `LIVE_CHECK.md`, part 2 | Windows | yes | 25 min | about 0.70 | | | |
| 8 | The text client | `LIVE_CHECK.md`, part 3 | Windows | yes | 25 min | about 0.40 | | | |
| 9 | Two players at one terminal | `LIVE_CHECK.md`, part 4 | Windows | yes | 20 min | about 0.50 | | | |
| 10 | Two players in two browsers | `LIVE_CHECK.md`, part 5 | Windows | yes | 30 min | about 0.50 | | | |
| 11 | A chronicle carried over, played on for about ten turns on Claude Opus 5.6, and closed | `LIVE_CHECK.md`, part 7 | Windows | yes | 1 h | about 1.50 | | | |
| 12 | A session with Claude Fable 5.2 as the thinker | `LIVE_CHECK.md`, part 6, step 8 | Windows | yes | 25 min | about 1.40 | | | |

In all about five and a half hours, in as many sittings as you like, and about 5.40 dollars of Anthropic credit (at
most about 6.70), besides the server. The costs are estimates, worked out at the end of `LIVE_CHECK.md`. The live
parts are played once, on Windows; the automated tests cover both systems, and line 1 proves the Linux archive on
Ubuntu 22.04, Ubuntu 24.04 and Debian 12.

## Line 1: the automated tests and the archives

On the repository's page on GitHub:

- Under "Actions", the run of the candidate's tag is green: every job, the publishing one included.
- Under "Releases", the candidate is there, marked "Pre-release", with `mythosline-<version>-windows-x86_64.zip`,
  `mythosline-<version>-linux-x86_64.tar.gz` and `SHA256SUMS`.

Download the Windows archive and `SHA256SUMS`, and check the archive's sum as the top-level `README.md` says.

## Line 2: a machine with no developer tools

A Windows 10 or 11 on which no compiler, MSYS2 or Git was ever installed, so that the archive is shown to need
nothing of them. Any of these will do:

- **Windows Sandbox**, a clean Windows in a window, thrown away when you close it. Windows Pro, Enterprise and
  Education have it, and Home does not: turn on "Windows Sandbox" in "Turn Windows features on or off".
  [Microsoft's page](https://learn.microsoft.com/en-us/windows/security/application-security/application-isolation/windows-sandbox/)
  has the details.
- Another computer, such as a family member's, with their leave.

There, follow the top-level `README.md`, "Installing a release", "On Windows", from the download to the scene that
needs no key, and nothing beyond it: **put no key on this machine**. Then, in the same PowerShell window:

```
bin\mythosline --version
bin\mythosline-client --version
bin\mythosline-relay --version
```

It passes if a reader who follows the page word for word gets there; the scene plays to its `State digest:` line;
and the three programs name the candidate's version. Note every warning Windows gave and what you chose, any step
of the page that did not do what it says, and which Windows it was.

## When a check fails

1. Write down what you saw. A finding that does not break what the check is for, such as a clumsy narration, is a
   note, and the line passes.
2. Mend it, by a pull request like any other change, and see that the run on `main` is green.
3. Tag a new candidate, with the next number, such as `v0.7.0-rc2`. A tag that has been published is never moved.
4. Make line 1 again, then the check that failed, then **any other that the mending could have changed**:

   | What was changed | Make these again |
   |---|---|
   | the archives, or the page that says how to install them | 2 |
   | the relay or its page | 3, 5, 10 |
   | the text client | 8, 9, 11 |
   | saving, or `carry` | 6, 11 |
   | what is sent to the model, or how its replies are read | 6 to 12 |
   | an example's files | the lines that play it: 6 to 8 the sample, 3, 5, 9 and 10 the two players', 11 and 12 the starter |
   | these documents alone | none, and no new candidate |

   A line that passed on an earlier candidate and is not named stays passed, with that candidate's version in its
   column.

## When every line has passed

Put the final tag on the same commit as the last candidate, and push it, as `README.md` says under "Making a
release", steps 4 and on. Its run makes the archives again, under the final version, and publishes them. Then take
the key out of every shell you used, `unset ANTHROPIC_API_KEY`, and see that the small server is gone.
