#!/usr/bin/python

import ntpath
import glob
import os
import datetime
import zlib
import shutil
from pathlib import Path
from os.path import join

BLOCK = 1024 * 1024


def crc_of_file(file_path: str):
    crc = 0
    with open(file_path, "rb") as f:
        while True:
            block = f.read(BLOCK)
            if not block:
                break
            crc = zlib.crc32(block, crc)
    return crc & 0xFFFFFFFF


DEST_BASE = "/home/cfrankb/toolkit/qt/cs3-map-edit/src"
DEST_CODE = DEST_BASE + "/runtime/"
DEST_PIXELS = DEST_BASE + "/data/"
DEST_BOSSES = DEST_BASE + "/data/bosses/"
TAB = " " * 4


def is_excluded(f: str):
    excluded_basename = [
        "main.cpp",
        #"menuitem.*",
        "assetman*",
        "recorder.*",
        #"menu.*",
        "parseargs.*",
        "runtime.*",
        "steam_helper.*",
        "engine_hw.*",
        #"engine.*",
        #"menumanager.*",
        "tileset_tex.*",
        "font8x8.h"
    ]
    excluded_path = [
        'src/shared/logger.h'
    ]

    bn = ntpath.basename(f)
    for e in excluded_basename:
        if e.endswith("*") and bn.startswith(e[0:-1]):
            return True
        elif bn == e:
            return True
    for e in excluded_path:
        if f == e:
            return True
    return False


def get_modif(file_path):
    modification_timestamp = os.path.getmtime(file_path)
    modification_datetime = datetime.datetime.fromtimestamp(modification_timestamp)
    return modification_datetime


def sync_code(sync_list):
    paths = ["src", "src/shared"]
    for path in paths:
        files = glob.glob(path + "/*")
        files.sort()
        for f in files:
            if (
                f.endswith(".cpp") or f.endswith(".h") or f.endswith(".inc")
            ) and not is_excluded(f):
                sync_list.append([f, DEST_CODE + "/".join(f.split("/")[1:]), False])


def sync_data(sync_list):
    def copy_list(patterns, dest, prefix):
        for pattern in patterns:
            matches = sorted(glob.glob(pattern))
            if not matches:
                continue  # or warn(f"no match: {pattern}") to catch typos
            for f in matches:
                if prefix:
                    item = [f, dest + f[len(prefix):], False]
                else:
                    item = [f, dest + ntpath.basename(f), False]
                sync_list.append(item)

    patterns_pixels = [
        "data/pixels/animz.obl",
        "data/pixels/sheet[0-9].obl",
        "data/pixels/tiles.obl",
        "data/pixels/uisheet.png",
        "data/pixels/layer[0-9].png",
        "data/pixels/layer[0-9].json", 
        "data/pixels/sfx.png",
       # "data/bosses/bosses.ini",
    ]
    copy_list(patterns=patterns_pixels, dest=DEST_PIXELS, prefix=None)

    patterns_bosses = [
        "data/bosses/bosses.ini",
        "data/bosses/data/*.json",
    ]
    copy_list(patterns=patterns_bosses, dest=DEST_BOSSES, prefix='data/bosses/')
    os.utime(join(DEST_BASE, "mapedit.qrc"))

def sync_map(sync_list):
    sync_list.append(["tests/in/levels2.mapz", "data/levels.mapz", True])


def process_list(sync_list, action, verbose):
    if action == "copy":
        tfile = open("sync.log", "a")
        now = datetime.datetime.now()
        dt = str(now).split(".")[0]
        tfile.write(f"{dt}\n")

    for u in sync_list:
        f, dpath, backup = u
        if not os.path.exists(f):
            print(f"missing file: {f}")
            continue
        if os.path.isfile(dpath):
            m2 = str(get_modif(dpath))[0:-7]
            if crc_of_file(f) != crc_of_file(dpath):
                s1 = Path(f).stat().st_size
                s2 = Path(dpath).stat().st_size
                diff = s1 - s2
                diff = str(diff) if diff < 0 else "+" + str(diff)
                print(f"[X] {f} {diff}")
            else:
                if verbose:
                    print(f"[ ] {f}")
                continue
        else:
            s1 = Path(f).stat().st_size
            print(f"[X] {f} +{s1} [missing]")

        if action != "copy":
            continue
        if backup and os.path.isfile(dpath):
            # levels.mapz.bak_20251015_223435
            suffix = m2.replace("-", "").replace(":", "").replace(" ", "_")
            dpath_bak = f"{dpath}.bak_{suffix}"
            shutil.copy2(dpath, dpath_bak)
            tfile.write(f'{TAB}backup "{dpath}" to "{dpath_bak}"\n')
        shutil.copy2(f, dpath)
        tfile.write(f'{TAB}copy "{f}" to "{dpath}"\n')

    if action == "copy":
        tfile.write("\n")


sync_list = []

sync_code(sync_list=sync_list)
sync_data(sync_list=sync_list)
sync_map(sync_list=sync_list)

process_list(sync_list=sync_list, action="copy", verbose=False)
