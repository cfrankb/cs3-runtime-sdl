#!/usr/bin/python

import ftplib
import io
import ntpath
import glob
import os
import sys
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
DEST_PIXELS = DEST_BASE + "/data/pixels/"
DEST_BOSSES = DEST_BASE + "/data/bosses/"
TAB = " " * 4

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


def copy_list(sync_list, patterns, dest, prefix):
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


def sync_data(sync_list):
    copy_list(sync_list, patterns=patterns_pixels, dest=DEST_PIXELS, prefix=None)

    patterns_bosses = [
        "data/bosses/bosses.ini",
        "data/bosses/data/*.json",
    ]
    copy_list(sync_list, patterns=patterns_bosses, dest=DEST_BOSSES, prefix='data/bosses/')
    if os.path.exists(join(DEST_BASE, "mapedit.qrc")):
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


def remote_crc(ftp, rpath):
    crc = [0]
    ftp.retrbinary("RETR " + rpath, lambda b: crc.__setitem__(0, zlib.crc32(b, crc[0])))
    return crc[0] & 0xFFFFFFFF


def ftp_mkdirs(ftp, rdir):
    ftp.cwd("/")
    for p in [x for x in rdir.split("/") if x]:
        try:
            ftp.mkd(p)
        except ftplib.error_perm:
            pass  # already exists or not allowed
        ftp.cwd(p)
    ftp.cwd("/")


def process_list_ftp(sync_list, ftp, remote_base, verbose):
    made = set()
    for f, dpath, backup in sync_list:
        if not os.path.exists(f):
            print(f"missing file: {f}")
            continue
        rel = dpath[len(DEST_BASE) + 1:] if dpath.startswith(DEST_BASE) else dpath
        rpath = remote_base + "/" + "/".join(rel.split(os.sep))
        rdir = rpath.rsplit("/", 1)[0]
        if rdir not in made:
            ftp_mkdirs(ftp, rdir)
            made.add(rdir)
        try:
            rcrc = remote_crc(ftp, rpath)
        except ftplib.error_perm:
            rcrc = None
        if rcrc is not None:
            if crc_of_file(f) == rcrc:
                if verbose:
                    print(f"[ ] {f}")
                continue
            print(f"[X] {f}")
        else:
            print(f"[X] {f} +{Path(f).stat().st_size} [missing]")
        if backup:
            try:
                ftp.rename(rpath, rpath + ".bak_" + datetime.datetime.now().strftime("%Y%m%d_%H%M%S"))
            except ftplib.error_perm:
                pass
        ftp.storbinary("STOR " + rpath, open(f, "rb"))


sync_list = []
sync_code(sync_list=sync_list)
sync_data(sync_list=sync_list)
sync_map(sync_list=sync_list)
process_list(sync_list=sync_list, action="copy", verbose=False)

if "--ftp" in sys.argv:
    # experimental: push only the patterns_pixels subset to the remote server
    push_list = []
    copy_list(push_list, patterns=patterns_pixels, dest=DEST_PIXELS, prefix=None)

    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import ftp as ftp_mod

    cfg = ftp_mod.read_config()
    remote_base = cfg.get("ftp", {}).get("path", "").rstrip("/")
    conn = ftp_mod.connect(cfg)
    process_list_ftp(sync_list=push_list, ftp=conn, remote_base=remote_base, verbose=False)

    # write manifest-list.txt: complete file list of the destination folder
    pix_dir = remote_base + "/" + DEST_PIXELS[len(DEST_BASE) + 1:].rstrip("/")
    names = sorted(n.rsplit("/", 1)[-1] for n in conn.nlst(pix_dir))
    names = [n for n in names if n != "manifest-list.txt"]
    conn.storbinary("STOR " + pix_dir + "/manifest-list.txt",
                    io.BytesIO("".join(n + "\n" for n in names).encode()))
    print(f"manifest-list.txt: {len(names)} files -> {pix_dir}")
    conn.quit()
