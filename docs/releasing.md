# Making a release

## Before the first one

- [ ] The binary and the source agree. The GPL asks for the source of exactly the
      image that is given out: every patch it was built with is committed to the
      `aar-main-ai` branch of the fork, both repositories are pushed, and
      `upstream/dosbox-x` here points at that commit.
- [ ] The repository holds no private notes: paths, machine or share names.
- [ ] The release archive was unpacked to a new drawer on the Amiga and started
      by following `docs/getting-started.md` word for word.
- [ ] The licence texts of newlib, the GCC runtime, Opus, Ogg and Speex DSP are in
      the archive's `licences` drawer too. `tools/make_release.py` packs only
      those of libslirp, SDL, AAR and libpng so far.
- [ ] README and this folder name the right firmware version and measurements.

## Each release

1. Build the Amiga image from a clean checkout (`docs/building.md`) and run the
   tests, including the image tests under QEMU.
2. Pack it:

   ```sh
   python3 tools/make_release.py 0.1 build/a32 out
   ```

   The script packs a fixed list of files and writes `SOURCE.txt` with the
   commits. It stops when the tree has changes that are not committed. When the
   image was built with `-DDOSBOX_X_ROOT=<tree>`, add `--dosbox-x <tree>`.
3. Try the archive on the Amiga: DOS prompt, `aarbench`, a game with sound,
   Windows 98 with a DOS window opened and closed.
4. Tag the commit in both repositories and attach the archive to the release.

Never add: Windows files or disk images with Windows, games, ROMs, benchmark
programs by others (CrystalMark), or `DOS4GW.EXE`.
