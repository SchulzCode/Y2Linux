# Building Y2Linux from source

This builds the kernel, the Buildroot root filesystem with the Y2Reborn player,
and a **first-install package** that you flash with SP Flash Tool
([INSTALL.md](INSTALL.md)). These are the same commands that produced
1.0 Beta 7.10 (Baseline 73) on the maintainer's machine (an Arch-based Linux, x86_64). They have
not yet been run on a second machine. If a step fails, please open an issue with
the log.

## 1. Host requirements

- Linux x86_64 with about **15 GB free disk** (download cache about 4 GB, build about 7 GB,
  compiler cache up to 5 GB).
- **Python 3.12 or newer**.
- **bubblewrap** (`bwrap`) and unprivileged user namespaces. The kernel build runs in a
  locked, network-isolated Alpine userspace that the tools download and hash-check.
  You don't need Docker.
- The standard **Buildroot host packages**: `gcc`, `g++`, `make`, `binutils`, `patch`,
  `perl`, `rsync`, `cpio`, `unzip`, `bzip2`, `gzip`, `tar`, `file`, `bc`, `wget`,
  `which`, `diffutils`, `findutils`, `gawk`, `git`. The root filesystem is built on the
  host (not inside bubblewrap), so these must be installed.
- **Rust via rustup**, with toolchain **1.99.0** and the ARM target. The Buildroot recipe
  calls `~/.cargo/bin/cargo`. Override that with `REBORN_CARGO=/path/to/cargo` if needed.

  ```sh
  rustup toolchain install 1.99.0 --profile minimal \
      --target armv7-unknown-linux-gnueabihf -c rustfmt -c clippy
  ```

- `e2fsprogs` (`debugfs`, `e2fsck`), `util-linux` (`blkid`) and `simg2img`
  (Arch: `android-tools`; Debian/Ubuntu: `android-sdk-libsparse-utils`) for the
  firmware and packaging steps.
- An **ed25519 SSH key** for root access over USB. The packaging step writes its
  public half into the data partition.

  ```sh
  ssh-keygen -t ed25519 -f ~/.ssh/y2linux_ed25519
  ```

## 2. Get the sources

Y2Linux and Y2Reborn must sit **next to each other** in the same parent folder.
Buildroot builds Reborn from `../Y2Reborn`. (The platform also builds alone:
[an image without Reborn](developer/PROGRAMS.md#an-image-without-reborn).)

```sh
mkdir y2 && cd y2
git clone https://github.com/SchulzCode/Y2Linux.git
git clone https://github.com/SchulzCode/Y2Reborn.git
git -C Y2Linux checkout baseline-75
git -C Y2Reborn checkout baseline-75
cd Y2Linux
```

Use the tag of the release you want to rebuild (the newest is in the readme's table and on the
[releases page](https://github.com/SchulzCode/Y2Linux/releases)); both repositories carry the same tag.

Keep both trees clean (no uncommitted changes). The build and packaging tools
refuse dirty trees and record both commit IDs in the image. If you change
anything, commit it first.

## 3. The stock Innioasis firmware folder

Keep the Innioasis firmware package for the Y2, **v3.2.0 FM (2026-08-13)**, unpacked: the
folder you would load into SP Flash Tool to reflash stock. Packaging (step 6) checks it by
SHA-256 and takes the partition layout from its scatter file. It is also your only way back to
stock.

| File in the stock folder | SHA-256 |
| --- | --- |
| `boot.img` | `5ef1bdf28481ee0bf5f3528c1ddd91cf3f4d2d5f39e4d0ea049a8137a30f6af6` |
| `system.img` | `5a7a92f3a95374f31abe8b3ddbd68c5c2ce5677547db3d1cbc21653d24c76989` |
| `userdata.img` | `552e325ecf2faffeb9351022147bbfda3b7cebe25df491b2d732e85c5c68f27c` |
| `MT6582_Android_scatter.txt` | `e5fe03e9f3219cc9b5ead27892f2ddb722acc16adce3306d27feb87893cd977e` |

**Radio firmware (since Baseline 49).** The Wi-Fi/Bluetooth chip needs proprietary MediaTek
firmware that may not be redistributed. It is not in this repository, the build never downloads
it, and **no image contains it**. Each player gets it once from its owner's `system.img`
(the *Firmware* drive, or `y2-platform firmware install /path/to/system.img`), checked file by
file against the reviewed SHA-256 values
([inventory](knowledge/evidence/m5-firmware-inventory.json)); a player that ran an older image
keeps its copy across the update. See [INSTALL](INSTALL.md#why-the-innioasis-package).
`--owner-firmware` and `tools/connectivity/provision.py` are no longer needed for a build.

## 4. Build

```sh
python3 tools/production/build.py --output out/y2-build            # your own image (all codecs)
python3 tools/production/build.py --output out/y2-build --public   # as the public releases
```

`--public` leaves out the codecs the public images may not carry (aptX/aptX HD); SBC, AAC
(fdk-aac-free) and LDAC stay. Every build installs into an empty target directory.

On a fresh checkout, prepare the locked build environment first (once; again after a lock file changes):

```sh
python3 tools/build/prepare.py
```

It downloads the Linux source and the Alpine build tools into `.cache/`. Alpine's server keeps only the
newest build of each package, so every release since Beta 9.3.73 also carries the locked ones
(`Y2Linux-build-packages-….tar`); `prepare.py` takes the missing ones from there by itself.

On the first run the build then:

1. Downloads and hash-checks the locked inputs (`tools/build/inputs.lock.json`:
   Linux 6.18.71 and the Alpine 3.24 build userspace with LLVM 22; `buildroot/inputs.lock.json`:
   Buildroot 2026.08.3) into `.cache/`. Buildroot uses the Bootlin GCC 15.3 cross toolchain.
2. Builds the kernel inside bubblewrap with the overlays in `kernel/patches/`.
3. Builds the Buildroot toolchain and root filesystem on the host, including FFmpeg
   9.0.3 and Y2Reborn (offline, from its vendored crates).
4. Builds the initramfs and device tree, and validates the artifacts.

A first build takes about 8–10 minutes on a 16-thread machine (kernel ≈2 min, Buildroot ≈6 min
with the Bootlin cross toolchain). Buildroot builds packages in parallel (per-package
directories) and keeps compiler output in `.cache/ccache`, so a later clean build is faster.
Resume a stage of an existing build with `--resume kernel|buildroot|artifacts`: about 1 minute,
because only packages whose inputs changed are rebuilt (Reborn, fdk-aac, bluez-alsa, BlueZ and
FFmpeg are tracked by their inputs; this project's small helpers always rebuild). Logs for each stage are in
`out/y2-build/*.log`. Don't copy or move a build folder: it contains absolute paths, symlinks and
library search paths of its own location; resume it in place or build afresh.
The result is `out/y2-build/BOOTIMG.img` (kernel and rescue initramfs) and
`out/y2-build/buildroot/images/` (root filesystem).

### Last.fm app key (optional)

Last.fm needs an API account (last.fm/api/account/create). Put its key and shared secret, never in the source, into
`~/.local/share/y2linux/lastfm-api.json` as `{"api_key": "…", "shared_secret": "…"}` with `chmod 600`. The build copies it
into the image as `/usr/share/reborn/lastfm-api.json` (mode 0600); without it Settings → Last.fm says the build has no key
and only the `.scrobbler.log` file works.

## 5. Test (optional, recommended)

```sh
python3 tools/build/run.py --output out/y2-build -- sh /project/tools/production/tests.sh
```

This runs the platform test suite inside the locked environment (1.0 Beta 7.10: 766
cases, about 30 s). For a quick check while working, run the same test modules on the host in
about 45 s (needs `clang`, `pyelftools` and `qemu-arm`; Arch: `python-pyelftools qemu-user`):

```sh
tools/development/host-tests.sh
```

`python3 -m unittest discover` also collects retained historical tests that are not part of the
release gate ([tests/README](../tests/README.md)).

Y2Reborn's own tests run on the host (see the Y2Reborn README):

```sh
cd ../Y2Reborn && cargo test --workspace --locked --offline
```

## 6. Make the first-install package

```sh
STOCK=/path/to/y2_v3.2.0_FM-20260813
python3 tools/production/package.py \
    --build out/y2-build \
    --output out/y2-first-install \
    --stock "$STOCK" \
    --public-key ~/.ssh/y2linux_ed25519.pub

python3 tools/production/validate.py out/y2-first-install --build out/y2-build
```

`validate.py` should end with `PASS offline Production Storage v1`. `$STOCK` is the folder from
step 3. A **public** package for a release (as on the GitHub releases page) uses `--public`
instead of `--public-key`: its data image has no SSH key, its manifest no local paths, and its
`MT6582_Android_scatter.txt` also writes the Y2 recovery image (`RECOVERY.img`), so one SP Flash
Tool pass sets up everything ([why](RECOVERY-AND-UPDATES.md)). The package contains:

| File | Purpose |
| --- | --- |
| `BOOTIMG.img` | Kernel and rescue initramfs (BOOTIMG partition) |
| `Y2ROOT.img` | Root filesystem (stock ANDROID partition) |
| `Y2DATA.img` | Empty data partition with your SSH public key (stock USRDATA partition) |
| `MT6582_Android_scatter.txt` | First install: BOOTIMG + ANDROID + USRDATA |
| `MT6582_preserve_data_scatter.txt` | Later updates: BOOTIMG + ANDROID only, keeps your data |
| `manifest.json`, `SHA256SUMS`, `metadata/` | Hashes, partition plan, licences and build inputs |
| `install.md`, `recovery.md` | The detailed flashing and recovery runbooks |

The package must be created in `out/` from the exact commit you built, with a
clean tree. `Y2DATA.img` carries your SSH public key, so it is personal: don't share it.

Continue with [INSTALL.md](INSTALL.md).

## 7. Releases (maintainer)

`tools/production/release.py` does a release in three commands. Nothing reaches GitHub or a
player before `publish`.

```sh
python3 tools/production/release.py bump --version 1.0.0-beta.7.10 --sequence 6300  # identity in both repositories
# review, run the checks, commit Y2Linux and Y2Reborn
python3 tools/production/release.py sync-contract                  # only after platform/crates/y2p-contract changed; commit Y2Reborn
python3 tools/production/release.py build --label 73               # ≈2 min
# write the report and docs, commit them (only docs/ and readme.md may change after the build)
python3 tools/production/release.py publish --label 73 --title "Y2Linux 1.0 Beta 7.10" \
    --notes notes.md --yes
python3 tools/production/release-replies.py draft docs/validation/Y2-LINUX-1.0-BETA-7.10.md   # replies to the reporters
```

Before `publish`, run [the standard test on a player](../tests/README.md) and put its table into the report. The replies
come from the report's "In short" table. Read and change them, then `release-replies.py post … --yes` posts them; it closes nothing.

The release text follows [the release notes format](RELEASE-NOTES-TEMPLATE.md): written for listeners,
with everything but the changes and known issues between `<!-- github-only -->` markers that
updaters such as the Innioasis Updater leave out. `publish` refuses notes without them.

`build` resumes the one build workspace `out/build` (`--clean` rebuilds it from scratch), runs
the container suite, the update package with its validation and privacy check, the ELF and
installed-ARM checks, the release inventory, the first-install package and legal-info in parallel
(≈30 s instead of ≈80 s one after another), signs the update with the release key, checks that no
image contains MediaTek firmware and puts everything under `out/release-<label>/` (`summary.json`
lists hashes, test count and the time of every step). The third-party package sources go into a
reproducible archive named after its hash; `publish` uploads it, the toolchain and the Linux source
archive with every release, so each release carries all of its sources. The base for
the next update package is always the newest **published** release. `build` refuses to start
while Y2Reborn's `crates/y2p-contract` (the record types the platform and Reborn share) is not the
same files as Y2Linux's `platform/crates/y2p-contract`; change the crate in Y2Linux only and copy it
with `sync-contract`.

After every successful `build` and `publish`, `out/` keeps only the workspace, the two newest release outputs
(always including the newest published one) and the archives (`deep-sleep-final`, `rea`,
`screenshots`); unused locked build environments in `.cache` go too. A build folder that the
workspace still uses is never deleted. Preview with `release.py prune --dry-run`.

After `publish`, GitHub keeps only the 10 newest releases (`release.py github-prune`; preview with
`--dry-run`, run alone with `--yes`). Their git tags stay. A kept release from before 9.3.43 that still
links a source archive of an older release gets that archive copied onto it, and its text pointed there,
before the older release is deleted.

Host builds stay small: the dev profile keeps only line tables (no debug info for dependencies), `bump`
empties Y2Reborn's `target/debug` (a new version renames every crate's build output), and the gate empties
a `target/debug` that has grown past `Y2_TARGET_LIMIT_GB` (default 20).

## Reference

- [Locked build environment](build/environment.md) (what `tools/build/prepare.py` pins and isolates)
- [Kernel patches](../kernel/patches/manifest.json) and [configuration](../kernel/config/production.config)
- Byte-identical rebuilds are **not** claimed: host tools, paths and timestamps can change
  bytes in the Buildroot part. Each package records the exact inputs it used.
