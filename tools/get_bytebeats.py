#!/usr/bin/env python3
"""Get the songs of the bytebeat composer at https://dollchan.net/bytebeat/ as files for the
jukebox, with their rates and modes.

    python3 tools/get_bytebeats.py "Chipisizer/music/Bytebeat"

With --site enbeat they come from https://chasyxx.github.io/EnBeat_NEW/, which has many of the
same songs and some of its own.

The songs belong to the people who made them.  Their names are in the files and folders.
Files that are there already are not loaded again, so a second run only gets what is new.
"""
from __future__ import annotations

import argparse
import gzip
import json
import re
import time
import urllib.error
import urllib.request
from pathlib import Path

SITES = {"dollchan": "https://dollchan.net/bytebeat/data/",
         "enbeat": "https://chasyxx.github.io/EnBeat_NEW/data/"}
SITE = SITES["dollchan"]
MODES = {"Signed Bytebeat": "signed", "Floatbeat": "floatbeat", "Funcbeat": "floatbeat",
         "Bitbeat": "bitbeat", "2048": "2048", "logmode": "logmode", "loghack": "loghack",
         "loghack2": "loghack2"}
WAIT = 0.15  # seconds between two songs, to be nice to the site


def load(address: str) -> bytes:
    request = urllib.request.Request(SITE + address, headers={"User-Agent": "get_bytebeats"})
    with urllib.request.urlopen(request, timeout=30) as answer:
        data = answer.read()
    return gzip.decompress(data) if data[:2] == b"\x1f\x8b" else data


def file_name(text: str, otherwise: str) -> str:
    """Something that every file system takes."""
    text = str(text)  # some names are numbers
    text = re.sub(r'[\\/:*?"<>|\x00-\x1f\x7f]', "_", text)
    text = re.sub(r"\s+", " ", text).strip(" .")
    while len(text.encode()) > 90:
        text = text[:-1]
    return text.strip(" .") or otherwise


def song_code(song: dict, cache: Path | None) -> str | None:
    if song.get("code") and not song.get("isTruncated"):
        return song["code"]
    for key, kind in (("fileOrig", "original"), ("fileMin", "minified"),
                      ("fileForm", "formatted")):
        if not song.get(key):
            continue
        kept = cache / kind / f"{song['hash']}.js" if cache else None
        if kept and kept.exists():
            return kept.read_text(encoding="utf-8")
        try:
            data = load(f"songs/{kind}/{song['hash']}.js")
        except urllib.error.URLError as error:
            print(f"  {song.get('name')}: {error}")
            continue
        time.sleep(WAIT)
        if kept:
            kept.parent.mkdir(parents=True, exist_ok=True)
            kept.write_bytes(data)
        return data.decode("utf-8")
    return song.get("codeMin")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--library", type=Path, help="all.gz, if you have it already")
    parser.add_argument("--cache", type=Path, help="keep the loaded songs here")
    parser.add_argument("--site", choices=sorted(SITES), default="dollchan")
    args = parser.parse_args()
    global SITE
    SITE = SITES[args.site]
    data = gzip.decompress(args.library.read_bytes()) if args.library else load("library/all.gz")
    library = json.loads(data)
    count = 0
    taken: set[str] = set()
    for group in library:
        author = group.get("author") or "Unknown"
        for song in group.get("songs") or []:
            name = song.get("name") or (song.get("description") or "")[:40] or "Untitled"
            folder = args.folder / file_name(author, "Unknown")
            place = folder / f"{file_name(name, 'Untitled')}.js"
            number = 2
            while str(place).lower() in taken:
                place = folder / f"{file_name(name, 'Untitled')} ({number}).js"
                number += 1
            taken.add(str(place).lower())
            if place.exists():
                continue
            code = song_code(song, args.cache)
            if not code:
                print(f"  {author} - {name}: no code")
                continue
            about = " ".join(f"{name} by {author} {song.get('date', '')}".split())
            url = song.get("url") or ""
            url = url[0] if isinstance(url, list) else url
            lines = [f"// bytebeat rate={round(float(song['sampleRate']))} "
                     f"mode={MODES.get(song.get('mode'), 'bytebeat')}",
                     f"// {about}" + (f"  {url}" if url else "")]
            folder.mkdir(parents=True, exist_ok=True)
            place.write_text("\n".join(lines) + "\n" + code.replace("\r\n", "\n"),
                             encoding="utf-8", newline="\n")
            count += 1
            if count % 100 == 0:
                print(f"{count} songs ...", flush=True)
    print(f"{count} songs in {args.folder}")


if __name__ == "__main__":
    main()
