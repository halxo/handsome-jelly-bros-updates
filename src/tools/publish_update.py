#!/usr/bin/env python3
"""
Generate a SHA-256 manifest.json for the GitHub update repository
(https://github.com/halxo/handsome-jelly-bros-updates).
"""
import argparse
import hashlib
import json
import os
import shutil

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXE_PATH = os.path.join(ROOT, "build", "HandsomeJellyBros.exe")
FEED_DIR = os.path.join(ROOT, "dist", "update-feed")


def sha256_file(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--version", default="1.0.1")
    ap.add_argument("--base-url", default="https://raw.githubusercontent.com/halxo/handsome-jelly-bros-updates/main")
    ap.add_argument("--notes", default="Super Mario jump height (237px), one-way floating platforms, 100 levels, and direct GitHub updates!")
    args = ap.parse_args()

    os.makedirs(FEED_DIR, exist_ok=True)
    dst_exe = os.path.join(FEED_DIR, "HandsomeJellyBros.exe")
    shutil.copy2(EXE_PATH, dst_exe)
    digest = sha256_file(dst_exe)

    manifest = {
        "game": "Handsome Jelly Bros",
        "engine": "Empathy 2D Engine",
        "version": args.version,
        "download_url": f"{args.base_url.rstrip('/')}/HandsomeJellyBros.exe",
        "sha256": digest,
        "notes": args.notes,
    }
    manifest_path = os.path.join(FEED_DIR, "manifest.json")
    with open(manifest_path, "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=2)
    print(f"Wrote {manifest_path} (v{args.version}, sha256={digest[:16]}...)")


if __name__ == "__main__":
    main()
