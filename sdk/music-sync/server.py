#!/usr/bin/env python3
"""A small music server for making sync apps: enough of the OpenSubsonic API (https://opensubsonic.netlify.app) for Music
Sync, from a folder on this computer. It has no database and no transcoding, and it is not one to put on the internet;
for daily use take Navidrome or another.

  python3 server.py ~/Music --user me --password secret

Songs are read from  Artist/Album/01 Title.flac  (names only, no tags). Every .m3u or .m3u8 file is a playlist, and what
starred.m3u8 at the top lists is starred. Changes in the folder count at once.

To see what an app does on a bad day:  --slow 200 (KB a second), --break-after 500 (KB, every second file ends there),
--error 3 (every third file is not given).   SPDX-License-Identifier: MIT
"""
import argparse
import hashlib
import hmac
import http.server
import itertools
import json
import re
import time
import urllib.parse
from pathlib import Path

KINDS = {"flac": "audio/flac", "mp3": "audio/mpeg", "m4a": "audio/mp4", "ogg": "audio/ogg", "opus": "audio/ogg",
         "wav": "audio/x-wav", "aiff": "audio/x-aiff", "wma": "audio/x-ms-wma"}
PIECE = 64 * 1024


def an_id(path: Path) -> str:
    return hashlib.md5(str(path).encode()).hexdigest()


class Library:
    """What is in the folder now."""

    def __init__(self, folder: Path):
        self.folder = folder.resolve()
        self.songs, self.albums, self.covers, self.playlists, self.starred = {}, {}, {}, {}, []
        for path in sorted(self.folder.rglob("*")):
            if path.suffix[1:].lower() in KINDS and path.is_file() and not path.name.startswith("."):
                self.add(path)
        for path in sorted(self.folder.rglob("*.m3u*")):
            named = [(path.parent / line.strip()).resolve() for line in path.read_text(encoding="utf-8", errors="replace").splitlines()
                     if line.strip() and not line.startswith("#")]
            songs = [self.songs[an_id(song)] for song in named if an_id(song) in self.songs]
            if path == self.folder / "starred.m3u8":
                self.starred = songs
            else:
                self.playlists[an_id(path)] = {"id": an_id(path), "name": path.stem, "songCount": len(songs), "entry": songs}

    def add(self, path: Path) -> None:
        about = re.fullmatch(r"(?:(?:(\d)-)?(\d{1,3})[ ._-]+)?(.+)", path.stem)
        folders = path.relative_to(self.folder).parts[:-1]
        album = an_id(path.parent)
        song = {"id": an_id(path), "isDir": False, "type": "music", "title": about[3], "suffix": path.suffix[1:].lower(),
                "album": folders[-1] if folders else "Unknown Album", "artist": folders[0] if folders else "Unknown Artist",
                "size": path.stat().st_size, "contentType": KINDS[path.suffix[1:].lower()], "albumId": album}
        if about[2]:
            song |= {"track": int(about[2]), "discNumber": int(about[1] or 1)}
        cover = next((path.parent / name for name in ("cover.jpg", "folder.jpg", "cover.png") if (path.parent / name).is_file()), None)
        if cover:
            song["coverArt"] = an_id(cover)
            self.covers[an_id(cover)] = cover
        self.songs[song["id"]] = song
        self.albums.setdefault(album, {"id": album, "name": song["album"], "song": []})["song"].append(song)

    def file(self, wanted: str) -> Path | None:
        return next((path for path in self.folder.rglob("*") if an_id(path) == wanted), None) if wanted in self.songs else None


class Refused(Exception):
    def __init__(self, code: int, message: str):
        self.answer = {"code": code, "message": message}


class Handler(http.server.BaseHTTPRequestHandler):
    settings: argparse.Namespace
    files = itertools.count(1)          # how many were asked for

    def do_GET(self):
        address = urllib.parse.urlsplit(self.path)
        self.asked = dict(urllib.parse.parse_qsl(address.query))
        name = re.fullmatch(r"/rest/(\w+?)(\.view)?", address.path)
        try:
            self.log_in()
            what = getattr(self, "on_" + name[1], None) if name else None
            if not what:
                raise Refused(0, "This small server can't do that.")
            answer = what(Library(self.settings.folder))
            if answer is not None:
                self.say({"status": "ok", **answer})
        except Refused as refused:
            self.say({"status": "failed", "error": refused.answer})

    def log_in(self):
        user, password = self.settings.user, self.settings.password
        if "apiKey" in self.asked:
            good = hmac.compare_digest(self.asked["apiKey"].encode(), password.encode())
        else:
            token = hashlib.md5((password + self.asked.get("s", "")).encode()).hexdigest()
            good = self.asked.get("u") == user and hmac.compare_digest(self.asked.get("t", "").encode(), token.encode())
        if not good:
            raise Refused(40, "Wrong username or password.")

    def say(self, answer: dict):
        body = json.dumps({"subsonic-response": {"version": "1.16.1", "type": "y2-example", "serverVersion": "1",
                                                 "openSubsonic": True, **answer}}, ensure_ascii=False).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def one_of(self, things: dict):
        found = things.get(self.asked.get("id", ""))
        if not found:
            raise Refused(70, "Not found.")
        return found

    # ---- The questions; https://opensubsonic.netlify.app/docs/endpoints/ says what each has to answer ----

    def on_ping(self, _):
        return {}

    def on_getOpenSubsonicExtensions(self, _):
        return {"openSubsonicExtensions": [{"name": "apiKeyAuthentication", "versions": [1]}]}

    def on_getPlaylists(self, library):
        return {"playlists": {"playlist": [{k: v for k, v in one.items() if k != "entry"} for one in library.playlists.values()]}}

    def on_getPlaylist(self, library):
        return {"playlist": self.one_of(library.playlists)}

    def on_getStarred2(self, library):
        return {"starred2": {"song": library.starred}}

    def on_getAlbum(self, library):
        return {"album": self.one_of(library.albums)}

    def on_getSong(self, library):
        return {"song": self.one_of(library.songs)}

    def on_getCoverArt(self, library):
        self.give(self.one_of(library.covers), "image/jpeg")

    def on_download(self, library):
        song = self.one_of(library.songs)
        self.give(library.file(song["id"]), song["contentType"], count=True)

    def on_stream(self, library):
        if self.asked.get("format", "raw") != "raw":
            raise Refused(0, "This small server gives songs only as they are.")
        self.on_download(library)

    def give(self, path: Path, kind: str, count: bool = False):
        number = next(self.files) if count else 0
        s, size = self.settings, path.stat().st_size
        if s.error and number and number % s.error == 0:
            self.send_error(500)
            return
        end = s.break_after * 1024 if s.break_after and number % 2 else size
        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(size))
        self.end_headers()
        with path.open("rb") as file:
            while end > 0 and (part := file.read(min(PIECE, end))):
                self.wfile.write(part)
                end -= len(part)
                if s.slow:
                    time.sleep(len(part) / 1024 / s.slow)
        self.close_connection = True

    def log_message(self, form, *arguments):
        """Without the login, which is in every address."""
        if not self.settings.quiet:
            print(re.sub(r"\b(u|t|s|apiKey)=[^&\s]*&?", "", form % arguments), flush=True)

    def handle(self):
        try:
            super().handle()
        except ConnectionError:
            pass                        # the app stopped in the middle


def serve(settings: argparse.Namespace) -> http.server.ThreadingHTTPServer:
    handler = type("Bound", (Handler,), {"settings": settings, "files": itertools.count(1)})
    return http.server.ThreadingHTTPServer((settings.address, settings.port), handler)


def options() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--user", default="me")
    parser.add_argument("--password", required=True, help="also taken as an API key")
    parser.add_argument("--address", default="0.0.0.0", help="where to listen; 127.0.0.1 for this computer alone")
    parser.add_argument("--port", type=int, default=4533)
    parser.add_argument("--slow", type=int, default=0, metavar="KB")
    parser.add_argument("--break-after", type=int, default=0, metavar="KB")
    parser.add_argument("--error", type=int, default=0, metavar="N")
    parser.add_argument("--quiet", action="store_true")
    return parser


if __name__ == "__main__":
    settings = options().parse_args()
    server = serve(settings)
    print(f"Serving {settings.folder} on port {server.server_port}; stop with Ctrl+C", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
