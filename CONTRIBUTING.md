# Contributing

Pull requests are welcome. The port is in two repositories, so first find the one
that holds the code you want to change.

| What you change | Fork this | Open the pull request against |
| --- | --- | --- |
| The Amiga side: screen and window, keyboard and mouse, sound output, files, disk images, network (`sdl-aar/`, `platform/`), and the build, start scripts, tests and documentation | [luvwagn/aar-dosbox-x](https://github.com/luvwagn/aar-dosbox-x) | `main` |
| The emulated PC: processor and recompiler, video and sound cards, disk controllers, DOS (everything in `upstream/dosbox-x`) | [luvwagn/dosbox-x](https://github.com/luvwagn/dosbox-x) | `aar-main-ai` |

A bug that DOSBox-X also has on a PC, without this port, is best reported to
[DOSBox-X](https://github.com/joncampbell123/dosbox-x) itself. For a large change,
open an [issue](https://github.com/luvwagn/aar-dosbox-x/issues) here first.

## Changes to this repository

1. Fork it, and clone your fork with its submodules:

   ```sh
   git clone --recurse-submodules https://github.com/<you>/aar-dosbox-x
   cd aar-dosbox-x
   git switch -c my-change
   ```

2. Build and test as [docs/building.md](docs/building.md) describes. The Linux and
   Windows builds need no Amiga.
3. Open the pull request against `main`. GitHub then builds the Amiga image and
   runs the tests on it. For a first contribution, this may wait for approval.

## Changes to DOSBox-X

The default branch of the DOSBox-X fork is `master`, which does not have this
port. Work from `aar-main-ai`:

1. Fork [luvwagn/dosbox-x](https://github.com/luvwagn/dosbox-x) and untick **Copy
   the `master` branch only**. If you already have a fork of DOSBox-X, use that one.
2. Clone this repository as above, and start a branch in its DOSBox-X submodule:

   ```sh
   cd upstream/dosbox-x
   git fetch origin aar-main-ai
   git switch -c my-change FETCH_HEAD
   git remote add mine https://github.com/<you>/dosbox-x
   ```

3. Build and test from the top of this repository. It uses the DOSBox-X in
   `upstream/dosbox-x`, with your change.
4. Push with `git push mine my-change`. In the pull request, set the base
   repository to `luvwagn/dosbox-x` and the base branch to `aar-main-ai`. GitHub
   may suggest `joncampbell123/dosbox-x` or `master` instead.

The Amiga image is not built for pull requests there, so say what you built and
tested.

If a change needs both repositories, open one pull request in each and link them.
Leave the `upstream/dosbox-x` submodule commit as it is: it is moved here after the
DOSBox-X part is merged.

## What helps a pull request

- One topic, with the reason for the change.
- What you tested: a PC build, the Amiga image under QEMU, or a real Amiga (which
  one, and which ZZ9000 firmware). No Amiga is fine, just say so.
- For a speed change, times from before and after.
- A test in `tests/` where one is possible.
- No games, Windows files, ROMs or disk images that contain them.

## AI-written code

It is accepted in both repositories; please say so in the pull request. DOSBox-X
itself takes AI-written code only on its `main-ai` branch
([its policy](https://github.com/joncampbell123/dosbox-x/blob/master/CODE_OF_CONDUCT.md)).

## Licence

Contributions are under the GNU General Public License, version 2 or later, like
the port ([LICENSE](LICENSE)). Files that say otherwise keep their own licence.
