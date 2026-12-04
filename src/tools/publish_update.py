#!/usr/bin/env python3
"""
Generate a SHA-256 manifest.json + sprite sync list for the GitHub update repository
(https://github.com/halxo/handsome-jelly-bros-updates).
"""
import argparse
import glob
import hashlib
import json
import os
import shutil

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXE_PATH = os.path.join(ROOT, "build", "HandsomeJellyBros.exe")
SPRITES_SRC = os.path.join(ROOT, "assets", "sprites")
FEED_DIR = os.path.join(ROOT, "dist", "update-feed")


def sha256_file(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--version", default="1.0.7")
    ap.add_argument("--base-url", default="https://raw.githubusercontent.com/halxo/handsome-jelly-bros-updates/main")
    ap.add_argument("--notes", default="Auto-syncing sprites, Pause Menu + Volume, Level 100 Mega-Boss & Credits, and 2,500-Level Mega DLC Pack!")
    args = ap.parse_args()

    os.makedirs(FEED_DIR, exist_ok=True)
    dst_exe = os.path.join(FEED_DIR, "HandsomeJellyBros.exe")
    shutil.copy2(EXE_PATH, dst_exe)
    digest = sha256_file(dst_exe)

    sprites_dst = os.path.join(FEED_DIR, "sprites")
    os.makedirs(sprites_dst, exist_ok=True)
    sprite_names = []
    for sp in sorted(glob.glob(os.path.join(SPRITES_SRC, "*.tga"))):
        name = os.path.basename(sp)
        shutil.copy2(sp, os.path.join(sprites_dst, name))
        sprite_names.append(name)

    base = args.base_url.rstrip("/")
    manifest = {
        "game": "Handsome Jelly Bros",
        "engine": "Empathy 2D Engine",
        "version": args.version,
        "download_url": f"{base}/HandsomeJellyBros.exe",
        "sha256": digest,
        "sprites_base_url": f"{base}/sprites",
        "sprites": sprite_names,
        "notes": args.notes,
    }
    manifest_path = os.path.join(FEED_DIR, "manifest.json")
    with open(manifest_path, "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=2)
    print(f"Wrote {manifest_path} (v{args.version}, sha256={digest[:16]}..., {len(sprite_names)} sprites)")


if __name__ == "__main__":
    main()
