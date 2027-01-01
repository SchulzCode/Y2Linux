"""Hints about an app's source, from "What makes a good app" (docs/developer/APP-STANDARD.md).

`y2app check` shows them to the maker, and the store's checks to the maker and to the person who reads the code. They are
found by simple searches, so each may be wrong and none refuses an app: whether an app is good is for a person to say.
"""
import re

CODE = (".c", ".cc", ".cpp", ".h", ".hpp")
FILE_LINES = 800
FUNCTION_LINES = 120
SHOWN = 4
# Libraries somebody else wrote: not the maker's code.
FOREIGN = re.compile(r"(^|/)(vendor|third[_-]?party|external|deps)/|(^|/)(stb_|miniz|cJSON|sqlite3)", re.I)
TOKENS = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)
ADDRESS = re.compile(r"https?://([A-Za-z0-9-]+(?:\.[A-Za-z0-9-]+)+)(?::\d+)?", re.I)
# Addresses that only show what to write.
EXAMPLE = re.compile(r"(^|\.)(example\.(com|org|net)|example|invalid|test|localhost)$|^(127\.|10\.|192\.168\.|192\.0\.2\.|0\.0\.0\.0)", re.I)
SERVICES = ("audiobookshelf", "bookorbit", "jellyfin", "plex", "emby", "navidrome", "subsonic", "nextcloud", "youtube", "spotify",
            "deezer", "tidal", "soundcloud", "bandcamp", "kavita", "komga")
STREAMING = re.compile(r"(?<![a-z])(yt[-_]?dlp|youtube-dl|googlevideo|youtube|spotify|deezer|tidal\.com|soundcloud)(?![a-z])", re.I)
USES = {"sound": r"\by2_(sound_open|play|volume)\b", "network": r"\by2_(fetch|request|music_load(_checked)?|video_load|ask_nearby|phone_form)\b|\bsocket\s*\(|\bcurl_",
        "files": r"\by2_(open_file|list)\b", "vibration": r"\by2_vibrate\b", "listening": r"\by2_listening_read\b",
        "music": r"\by2_music_(load(_checked)?|add|list|remove|storages)\b", "video": r"\by2_video_(load|add|list|remove)\b"}
# Sound handed over without looking at how much was taken: a call alone, or one only asked whether it failed.
UNCOUNTED = re.compile(r"(?:[;{})]|\bif\s*\()\s*y2_sound_write\s*\([^;{}]{0,300}?\)\s*(?:;|<\s*0|==\s*-\s*1)")
# The seconds since the start as a float: (float)frame / RATE.
FLOAT_CLOCK = re.compile(r"\bfloat\s+\w+\s*=\s*\(\s*float\s*\)\s*\w+\s*/\s*(?:\(\s*float\s*\)\s*)?(?:\w*rate\w*|(?:44100|48000|22050)\b)", re.I)
# A function's first line: a name and its arguments at the start of a line, up to the brace.
FUNCTION = re.compile(r"^(?!else|if|for|while|switch|do\b|struct|enum|union|typedef|namespace|class)[A-Za-z_][^;{}()=]*?(\w+)\s*\([^;{}]*\)\s*(?:const\s*)?\{", re.M)


def without(text: str, strings: bool) -> str:
    """`text` with its comments, and its strings if asked, made empty; the lines stay where they are."""
    def empty(found) -> str:
        whole = found[0]
        return whole if whole[0] in "\"'" and not strings else re.sub(r"[^\n]", " ", whole)
    return TOKENS.sub(empty, text)


def functions(code: str):
    """The name, first line and length of each function; `code` has no comments and strings."""
    for found in FUNCTION.finditer(code):
        depth, at = 1, found.end()
        while depth and at < len(code):
            depth += {"{": 1, "}": -1}.get(code[at], 0)
            at += 1
        yield found[1], code.count("\n", 0, found.start()) + 1, code.count("\n", found.start(), at) + 1


def listed(items) -> str:
    items = list(items)
    more = f" and {len(items) - SHOWN} more" if len(items) > SHOWN else ""
    return ", ".join(items[:SHOWN]) + more


def hints(manifest: dict, files: dict) -> list:
    """What to look at again in an app: `files` are its names and bytes. Each hint is a sentence or two."""
    own = {name: data.decode("utf-8", "replace") for name, data in sorted(files.items())
           if name.endswith(CODE) and not FOREIGN.search(name)}
    said = {name: without(text, False) for name, text in own.items()}
    code = {name: without(text, True) for name, text in own.items()}
    everything, texts = "\n".join(code.values()), "\n".join(said.values())
    wanted = manifest.get("permissions", [])
    return [*for_everybody(manifest, said, texts), *setup(texts, wanted), *permissions(wanted, everything),
            *service_apart(said, code), *sdk_first(code, texts, everything), *sound(everything), *readable(own, code)]


def for_everybody(manifest: dict, said: dict, texts: str):
    hosts = sorted({host.lower() for host in ADDRESS.findall(texts) if not EXAMPLE.search(host)})
    if hosts:
        yield (f"Addresses in the code: {listed(hosts)}. Fine for a public service everybody can use; "
               "a server of your own must not be in it, also not as a default.")
    named = f"{manifest.get('id', '')} {manifest.get('name', '')}".lower()
    if service := next((s for s in SERVICES if re.search(rf"\b{s}", named)), None):
        yield (f'The id or name is about one service ("{service}"). Could the app work with others of its kind later? Then give it a '
               "general id now: it can't change after the first release.")
    if found := sorted({word.lower() for word in STREAMING.findall(texts)}):
        yield (f"The code names {listed(found)}. Apps that take music or videos from streaming services are not accepted; "
               "please say in the form what it does there.")


def setup(texts: str, wanted: list):
    if "network" in wanted and re.search(r'"https://"', texts) and not re.search(r'"http://', texts):
        yield ("The address of a server seems to need https. Many people's servers at home have only http: allow it for private "
               "addresses, with a warning.")


def permissions(wanted: list, everything: str):
    for name in wanted:
        if name in USES and not re.search(USES[name], everything):
            yield f'The permission "{name}" is asked for, but no function that needs it is used.'
    adds = {"music", "video"} & set(wanted)
    if adds and re.search(r"\by2_(music|video)_remove\b", everything) and not re.search(r"y2_(confirm|question)\b", everything):
        yield "It removes music or videos, but never asks with y2_confirm or y2_question."
    if adds and not re.search(r"\by2_(choose_storage|music_storages)\b", everything):
        yield "The owner should choose where music and videos are saved: y2_choose_storage."


def service_apart(said: dict, code: dict):
    """Which files read the answers of a server: fields with a path or at least two different ones."""
    readers = [name for name, text in said.items()
               if name.endswith((".c", ".cc", ".cpp")) and len(set(re.findall(r'\by2_json_\w+\s*\([^;"]*"([^"]+)"', text))) > 1]
    if len(readers) > 1:
        yield (f"{len(readers)} files read JSON fields ({listed(readers)}). Keep what belongs to one service in one file, so that another "
               "service means one new file.")


def sdk_first(code: dict, texts: str, everything: str):
    if re.search(r"\bdlopen\s*\(|\bcurl_easy_", everything):
        yield ("It loads a library of the player itself (dlopen or curl). Those can change with any update: use the SDK's functions, "
               "such as y2_request, or put the library's source into the app.")
    if re.search(r"\b(sleep|usleep|nanosleep)\s*\(|sleep_for", everything):
        yield "It uses sleep. Wait with y2_wait, so that buttons and the end of the app are noticed."


def sound(everything: str):
    if UNCOUNTED.search(everything) and "y2_sound_waiting" not in everything:
        yield ("Sound may stutter on the player: y2_sound_write returns how many frames it took, and nothing looks at that. Write until it "
               "takes less than you gave, or keep about 0.06 s ready with y2_sound_waiting; one piece for each picture is often too little.")
    if "y2_sound_write" in everything and FLOAT_CLOCK.search(everything):
        yield ("Sound may get rougher the longer it plays: the time in seconds is a float, which loses precision after some minutes. "
               "Keep a phase for each voice and add freq / rate for every frame.")
    if re.search(r"\by2_play(_in)?\s*\(", everything) and "y2_play_on" not in everything:
        yield "It uses y2_play without y2_play_on, so nothing is heard: call y2_play_on at least every 20 ms."


def readable(own: dict, code: dict):
    if long := [f"{name} ({text.count(chr(10)) + 1} lines)" for name, text in own.items()
                if text.count("\n") >= FILE_LINES and name.endswith((".c", ".cc", ".cpp"))]:
        yield f"Long files: {listed(long)}. One file, one job."
    long = [f"{function} in {name}:{line} ({length} lines)" for name, text in code.items()
            for function, line, length in functions(text) if length > FUNCTION_LINES]
    if long:
        yield f"Long functions: {listed(long)}. Split them into steps with names."
    if open_work := [name for name, text in own.items() if re.search(r"\b(TODO|FIXME|XXX|HACK)\b", text)]:
        yield f"Unfinished notes (TODO, FIXME) in {listed(open_work)}."
