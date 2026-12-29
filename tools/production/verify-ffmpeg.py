#!/usr/bin/env python3
"""Fail closed on the FFmpeg component manifest reported by Reborn."""
import argparse
import json
import re
import shutil
import subprocess
from pathlib import Path

REQUIRED_DEMUXERS = {
    "flac", "mp3", "mov", "ogg", "wav", "aac", "aiff", "ape", "wv",
    # Video (docs/design/video-playback.md): Matroska/WebM, AVI, subtitle files.
    "matroska", "avi", "srt", "ass", "webvtt",
}
REQUIRED_DECODERS = {
    "flac", "mp3", "mp3float", "aac", "alac", "vorbis", "opus", "ape", "wavpack",
    "pcm_s16le", "pcm_s16be", "pcm_s24le", "pcm_s24be", "pcm_s32le", "pcm_s32be",
    "pcm_f32le", "pcm_f32be",
    # The sound of video files.
    "ac3",
}
REQUIRED_ARTWORK = {"mjpeg", "png", "webp"}
# Video in software (H.264 and MPEG-4 also on the hardware decoder through the hwaccels
# h264_y2vdec and mpeg4_y2vdec) and
# subtitles as text. HEVC and AV1 stay out (owner decision 2026-11-11).
REQUIRED_VIDEO = {"h264", "mpeg4", "h263", "msmpeg4v3", "vp8", "vp9"}
REQUIRED_SUBTITLES = {"subrip", "ass", "movtext", "webvtt"}
REQUIRED_PARSERS = {
    "flac", "mpegaudio", "aac", "opus", "vorbis",
    "h264", "mpeg4video", "h263", "vp8", "vp9", "ac3",
}
REQUIRED_FILTERS = {
    "abuffer", "abuffersink", "aformat", "aresample", "volume", "equalizer", "lowshelf",
    "highshelf", "alimiter", "acrossfade", "amix", "atrim", "afade", "asetnsamples",
    # Audiobook speed (Beta 8.19).
    "atempo",
}
# The version pinned in ffmpeg9.py (read, not imported: that module needs a Reborn checkout of the same version).
VERSION = re.search(r'^VERSION = "([0-9.]+)"$', Path(__file__).with_name("ffmpeg9.py").read_text(), re.M).group(1)
EXPECTED_LIBRARIES = {
    "libavcodec": "63.1.103", "libavformat": "63.1.103", "libavutil": "61.1.103",
    "libavfilter": "12.1.103", "libswresample": "7.1.103", "libswscale": "10.1.103",
}
EXPECTED_DEMUXERS = REQUIRED_DEMUXERS
EXPECTED_PARSERS = REQUIRED_PARSERS
EXPECTED_FILTERS = REQUIRED_FILTERS - {"abuffer", "abuffersink"}
# FFmpeg's WebP decoder is implemented on top of its VP8 decoder (also a video decoder of
# its own since the video plan).
ALLOWED_ARTWORK_DEPENDENCY_DECODERS = {"vp8", "webp_anim"}


def check(value: dict) -> list[str]:
    failures: list[str] = []
    if VERSION not in value.get("version", ""):
        failures.append(f"runtime version is {value.get('version')!r}, expected FFmpeg {VERSION}")
    libraries = value.get("libraries", {})
    for name, version in EXPECTED_LIBRARIES.items():
        if libraries.get(name) != version:
            failures.append(f"{name} is {libraries.get(name)!r}, expected {version}")
    for field, required in {
        "demuxers": REQUIRED_DEMUXERS,
        "audio_decoders": REQUIRED_DECODERS,
        "artwork_decoders": REQUIRED_ARTWORK,
        "parsers": REQUIRED_PARSERS,
        "filters": REQUIRED_FILTERS,
    }.items():
        actual = set(value.get(field, []))
        missing = sorted(required - actual)
        if missing:
            failures.append(f"missing {field}: {', '.join(missing)}")
    if set(value.get("protocols", [])) != {"file"}:
        failures.append(f"protocol policy is {value.get('protocols')!r}, expected ['file']")
    if value.get("encoders"):
        failures.append(f"unexpected encoders: {value['encoders']!r}")
    if value.get("muxers"):
        failures.append(f"unexpected muxers: {value['muxers']!r}")
    configuration = value.get("configuration", "")
    for option in ("--disable-network", "--disable-avdevice", "--disable-programs"):
        if option not in configuration:
            failures.append(f"runtime configuration lacks {option}")
    return failures


def configured_components(path: Path, suffix: str) -> set[str]:
    pattern = re.compile(rf"^#define CONFIG_([A-Z0-9_]+)_{suffix} 1$")
    return {
        match.group(1).lower()
        for line in path.read_text().splitlines()
        if (match := pattern.match(line))
    }


def needed_libraries(path: Path) -> set[str]:
    readelf = shutil.which("readelf")
    if not readelf:
        raise RuntimeError("readelf is required for FFmpeg ELF boundary verification")
    result = subprocess.run(
        [readelf, "-d", str(path)], capture_output=True, text=True, check=True
    )
    return set(re.findall(r"Shared library: \[([^]]+)\]", result.stdout))


def reborn_failures(target: Path) -> list[str]:
    """Reborn loads FFmpeg only through its media library."""
    failures: list[str] = []
    player = target / "usr/bin/reborn"
    membrane = target / "usr/lib/reborn/libreborn_media.so"
    if not player.is_file():
        failures.append(f"missing Reborn player ELF: {player}")
    if not membrane.is_file():
        failures.append(f"missing lazy FFmpeg media membrane: {membrane}")
    if player.is_file() and membrane.is_file():
        try:
            player_needed = needed_libraries(player)
            membrane_needed = needed_libraries(membrane)
            direct = sorted(name for name in player_needed if name.startswith("libav"))
            if direct:
                failures.append(f"Reborn directly loads FFmpeg libraries: {', '.join(direct)}")
            # FFmpeg installs the full version in the filename in the target, but the
            # ELF SONAME intentionally contains only the ABI major version.
            # Verify both boundaries instead of comparing those two names as
            # if they were interchangeable.
            required_sonames = {
                f"{name}.so.{version.split('.')[0]}"
                for name, version in EXPECTED_LIBRARIES.items()
            }
            missing = sorted(required_sonames - membrane_needed)
            if missing:
                failures.append(f"media membrane missing FFmpeg libraries: {', '.join(missing)}")
            unexpected = sorted(
                name
                for name in membrane_needed
                if name.startswith("libav") and name not in required_sonames
            )
            if unexpected:
                failures.append(f"media membrane has unexpected FFmpeg libraries: {', '.join(unexpected)}")
        except (OSError, subprocess.CalledProcessError, RuntimeError) as error:
            failures.append(f"cannot inspect Reborn FFmpeg ELF boundary: {error}")
    return failures


def check_buildroot(output: Path, reborn: bool = True) -> list[str]:
    """Verify the generated FFmpeg build itself before image packaging.

    This is intentionally independent of the Buildroot .config: it reads the
    generated FFmpeg component header and the target rootfs libraries.
    The ARM runtime manifest is checked separately by the Reborn QEMU test.
    """
    failures: list[str] = []
    source = output / f"build/ffmpeg-{VERSION}"
    components = source / "config_components.h"
    config = source / "config.h"
    if not components.is_file() or not config.is_file():
        return [f"missing generated FFmpeg configuration under {source}"]
    target = output / "target"
    target_libs = {
        name: target / "usr/lib" / f"{name}.so.{version}"
        for name, version in EXPECTED_LIBRARIES.items()
    }
    for name, path in target_libs.items():
        if not path.is_file():
            failures.append(f"missing target {name} {path.name}")
    for name in ("ffmpeg", "ffplay", "ffprobe"):
        if (target / "usr/bin" / name).exists():
            failures.append(f"unexpected target CLI {name}")
    if list((target / "usr/lib").glob("libavdevice.so*")):
        failures.append("unexpected target libavdevice")
    if reborn:
        failures += reborn_failures(target)
    try:
        config_text = config.read_text()
        if re.search(r"^#define CONFIG_(?:NETWORK|AVDEVICE|PROGRAMS) 1$", config_text, re.M):
            failures.append("network, avdevice, or programs enabled in generated config")
    except OSError as error:
        failures.append(f"cannot read generated FFmpeg config: {error}")

    actual = {
        "demuxers": configured_components(components, "DEMUXER"),
        "decoders": configured_components(components, "DECODER"),
        "parsers": configured_components(components, "PARSER"),
        "filters": configured_components(components, "FILTER"),
        "protocols": configured_components(components, "PROTOCOL"),
        "encoders": configured_components(components, "ENCODER"),
        "muxers": configured_components(components, "MUXER"),
    }
    for name, required in {
        "demuxers": EXPECTED_DEMUXERS,
        "parsers": EXPECTED_PARSERS,
        "filters": EXPECTED_FILTERS,
    }.items():
        missing = sorted(required - actual[name])
        if missing:
            failures.append(f"generated FFmpeg missing {name}: {', '.join(missing)}")
    required_decoders = REQUIRED_DECODERS | REQUIRED_ARTWORK | REQUIRED_VIDEO | REQUIRED_SUBTITLES
    allowed_decoders = required_decoders | ALLOWED_ARTWORK_DEPENDENCY_DECODERS
    missing_decoders = sorted(required_decoders - actual["decoders"])
    if missing_decoders:
        failures.append(f"generated FFmpeg missing decoders: {', '.join(missing_decoders)}")
    unexpected_decoders = sorted(actual["decoders"] - allowed_decoders)
    if unexpected_decoders:
        failures.append(f"unexpected generated decoders: {', '.join(unexpected_decoders)}")
    if actual["protocols"] != {"file"}:
        failures.append(f"unexpected generated protocols: {sorted(actual['protocols'])}")
    if actual["encoders"]:
        failures.append(f"unexpected generated encoders: {sorted(actual['encoders'])}")
    if actual["muxers"]:
        failures.append(f"unexpected generated muxers: {sorted(actual['muxers'])}")
    unexpected_demuxers = sorted(actual["demuxers"] - EXPECTED_DEMUXERS)
    if unexpected_demuxers:
        failures.append(f"unexpected generated demuxers: {', '.join(unexpected_demuxers)}")
    return failures


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("manifest", type=Path, nargs="?")
    parser.add_argument("--buildroot-output", type=Path)
    parser.add_argument("--without-reborn", action="store_true")
    args = parser.parse_args()
    if args.buildroot_output:
        failures = check_buildroot(args.buildroot_output, not args.without_reborn)
        if failures:
            raise SystemExit("FFmpeg generated build rejected:\n- " + "\n- ".join(failures))
        print(json.dumps({"passed": True, "source": str(args.buildroot_output)}, indent=2))
        return 0
    if not args.manifest:
        parser.error("provide a runtime manifest or --buildroot-output")
    value = json.loads(args.manifest.read_text())
    failures = check(value)
    if failures:
        raise SystemExit("FFmpeg production manifest rejected:\n- " + "\n- ".join(failures))
    print(json.dumps({"passed": True, "version": value["version"], "libraries": value["libraries"]}, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
