# Making a release

## Before the first one

- [ ] The binary and the source agree. The GPL asks for the source of exactly the
      image that is given out: every patch it was built with is committed to the
      `aar-main-ai` branch of the fork, both repositories are pushed, and
      `upstream/dosbox-x` here points at that commit.
- [ ] The repository holds no private notes: paths, machine or share names.
- [ ] The release archive was unpacked to a new drawer on the Amiga and started
      by following `docs/getting-started.md` word for word.
- [ ] README and this folder name the right firmware version and measurements.

## Each release

GitHub builds the archive. Two workflows do it, both started by hand under
Actions, Run workflow:

- **Build** (`.github/workflows/build.yml`) builds the Amiga image from a clean
  checkout with AAR's own SDK image, runs the image tests under QEMU, and packs
  the LHA. The archive and the `.elf` with symbols are under Artifacts on the
  run's page. It also runs on pull requests. A run takes about 8 minutes, or
  half an hour when it has to build the toolchain first: after a change of the AAR
  commit, or when GitHub has dropped its copy after a week without runs.
- **Draft release** (`.github/workflows/release.yml`) does the same and puts the
  archive into a draft release.

The steps:

1. Write `docs/release-notes/<version>.md`, for example `0.2.md`, without a title
   line. The release gets the title "DOSBox-X <version> for AAR".
2. Run **Build**, download its archive and try it on the Amiga: both icons, DOS
   prompt, `aarbench`, a game with sound, Windows 98 with a DOS window opened and
   closed.
3. Run **Draft release** on the same commit, with the tag, for example `v0.2`. Leave
   the pre-release box empty: GitHub shows only full releases on the front page.
4. Look at the draft under Releases and press **Publish release**. That makes the
   tag. Tag the same version in the DOSBox-X fork.

To pack by hand, build the image (`docs/building.md`) and run

```sh
python3 tools/make_release.py 0.2 build/a32 out
```

No packer has to be installed. The script packs a fixed list of files and writes
`SOURCE.txt` with the commits. It stops when the tree has changes that are not
committed. When the image was built with `-DDOSBOX_X_ROOT=<tree>`, add
`--dosbox-x <tree>`.

Never add: Windows files or disk images with Windows, games, ROMs, benchmark
programs by others (CrystalMark), or the built-in DOS programs in `LEFT_OUT` in
`tools/make_release.py` (see [third-party.md](third-party.md)).
