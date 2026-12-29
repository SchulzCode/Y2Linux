#!/usr/bin/env python3
"""Pin the Buildroot FFmpeg package to the reviewed FFmpeg 9 source."""
import hashlib
import os
import re
from pathlib import Path
from urllib.request import urlopen

PROJECT = Path(__file__).resolve().parents[2]
def reborn_source() -> Path:
    return Path(os.environ.get("Y2_REBORN_SOURCE", PROJECT.parent / "Y2Reborn"))


REBORN = reborn_source()
# FFmpeg is the platform's, for every program; Reborn's bindings name the version they were made for.
VERSION = "9.0.3"
if (REBORN / "FFMPEG_VERSION").is_file() and (REBORN / "FFMPEG_VERSION").read_text().strip() != VERSION:
    raise SystemExit(f"Y2Reborn's FFMPEG_VERSION is not the platform's FFmpeg {VERSION}")
ARCHIVE = f"ffmpeg-{VERSION}.tar.xz"
ARCHIVE_URL = f"https://ffmpeg.org/releases/{ARCHIVE}"
ARCHIVE_SHA256 = "ca9648b3add91f598ae8fecdddc18d8e58adc210efff22fd14a3ed39664aa7da"
# LICENSE.md from that same hash-verified archive, not the old 6.1 text.
LICENSE_SHA256 = "2e1d16c72fd74e12063776371da757322f8b77589386532f4fd8634bde7de1af"


def ensure_archive(download_dir: Path) -> Path:
    """Acquire the one pinned upstream archive and atomically retain its hash."""
    archive = download_dir / "ffmpeg" / ARCHIVE
    if archive.is_file():
        actual = hashlib.sha256(archive.read_bytes()).hexdigest()
        if actual != ARCHIVE_SHA256:
            raise ValueError(f"FFmpeg {VERSION} archive hash mismatch: {archive}")
        return archive

    archive.parent.mkdir(parents=True, exist_ok=True)
    temporary = archive.with_name(archive.name + f".part-{os.getpid()}")
    digest = hashlib.sha256()
    try:
        with urlopen(ARCHIVE_URL, timeout=120) as response, temporary.open("wb") as output:
            while chunk := response.read(1024 * 1024):
                digest.update(chunk)
                output.write(chunk)
            output.flush()
            os.fsync(output.fileno())
        if digest.hexdigest() != ARCHIVE_SHA256:
            raise ValueError(f"downloaded FFmpeg {VERSION} archive hash mismatch")
        os.replace(temporary, archive)
    finally:
        temporary.unlink(missing_ok=True)
    return archive


def apply(buildroot_source: Path, download_dir: Path) -> None:
    package = buildroot_source / "package/ffmpeg"
    mk = package / "ffmpeg.mk"
    hashes = package / "ffmpeg.hash"
    ensure_archive(download_dir)
    mk_text = mk.read_text()
    mk_text = re.sub(r"FFMPEG_VERSION = [0-9.]+", f"FFMPEG_VERSION = {VERSION}", mk_text, count=1)
    mk_text = re.sub(r"\n\t(?:--disable-crystalhd|--disable-dxva2|--enable-runtime-cpudetect|--disable-hardcoded-tables|--disable-mipsdspr2|--disable-mipsdsp|--disable-msa|--disable-postproc) \\\n", "\n", mk_text)
    mk_text = re.sub(r"\t--disable-small.*?\n\t--enable-hwaccels", "\t--disable-small \\\n\t--enable-hwaccels", mk_text, flags=re.S)
    mk_text = mk_text.replace("FFMPEG_CONF_OPTS += --disable-postproc\n", "")
    for line in ("FFMPEG_CONF_OPTS += --disable-omx\n", "FFMPEG_CONF_OPTS += --disable-omx-rpi\n"):
        mk_text = mk_text.replace(line, "")
    mk_text = mk_text.replace("FFMPEG_CONF_OPTS += --disable-mmal --disable-omx --disable-omx-rpi\n", "FFMPEG_CONF_OPTS += --disable-mmal\n")
    # Buildroot 2026.08 lists the same options in the main block, and an empty
    # postproc else-branch. FFmpeg 9 no longer has OMX or libpostproc.
    mk_text = mk_text.replace("\t--disable-mmal \\\n\t--disable-omx \\\n\t--disable-omx-rpi\n", "\t--disable-mmal\n")
    mk_text = mk_text.replace("ifeq ($(BR2_PACKAGE_FFMPEG_POSTPROC),y)\nFFMPEG_CONF_OPTS += --enable-postproc\nelse\nendif\n", "")
    if "--disable-omx" in mk_text or "postproc" in mk_text:
        raise ValueError("FFmpeg 9 recipe still names removed OMX/postproc options")
    mk.write_text(mk_text)
    hash_text = hashes.read_text()
    if ARCHIVE not in hash_text:
        old = next(line for line in hash_text.splitlines() if "ffmpeg-" in line and line.endswith(".tar.xz"))
        hash_text = hash_text.replace(old, f"sha256  {ARCHIVE_SHA256}  {ARCHIVE}")
    hash_text, count = re.subn(r'^sha256\s+[0-9a-f]{64}\s+LICENSE\.md$',
                              f'sha256  {LICENSE_SHA256}  LICENSE.md', hash_text, flags=re.M)
    if count != 1:
        raise ValueError('expected FFmpeg license hash missing')
    hashes.write_text(hash_text)
    # Buildroot 2025.02 carries fixes for the 6.1 branch. FFmpeg 9 already
    # contains those fixes, and several target unrelated hardware paths that
    # are disabled in the Y2 audio-only configuration.
    # Our own patches (buildroot/patches/ffmpeg, "*-y2-*.patch") are for FFmpeg 9 and stay;
    # modernize_buildroot copies them in and removes the ones dropped from the source tree.
    for patch in package.glob("*.patch"):
        if "-y2-" not in patch.name:
            patch.rename(patch.with_name(patch.name + ".ffmpeg6"))


if __name__ == "__main__":
    import sys
    apply(Path(sys.argv[1]), Path(sys.argv[2]))
