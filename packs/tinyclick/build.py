#!/usr/bin/env python3
"""Build tinyclick.pack against a local open-field checkout.

Set OPEN_FIELD to your local open-field checkout path (with the open-xy Blackfin
toolchain fetched per open-field/docs/build.md).
"""

import json
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def find_open_field():
    env = os.environ.get("OPEN_FIELD")
    if env:
        return os.path.abspath(env)
    for rel in ("../../../../git/open-field", "../../../open-field", "../../open-field", "../open-field"):
        cand = os.path.abspath(os.path.join(HERE, rel))
        if os.path.isfile(os.path.join(cand, "tools", "pack_build.py")):
            return cand
    sys.exit("Set OPEN_FIELD to your local open-field checkout path.")


OPEN_FIELD = find_open_field()
PACK_BUILD = os.path.join(OPEN_FIELD, "tools", "pack_build.py")
TABLE_BUILD = os.path.join(OPEN_FIELD, "tools", "table_build.py")

RECIPE = os.path.join(HERE, "recipe.json")
PROFILE = os.path.join(HERE, "profile.json")
CARD = os.path.join(HERE, "tinyclick_card.s")
TABLE = os.path.join(HERE, "tinyclick_table.s")
BUILD_DIR = os.path.join(HERE, "build")
OUT_DIR = os.path.join(HERE, "out")
OUT_PACK = os.path.join(OUT_DIR, "tinyclick.pack")


def run(cmd):
    print("+", " ".join(cmd))
    subprocess.run(cmd, cwd=OPEN_FIELD, check=True)


def sanitize_header_path(path, label):
    with open(path, encoding="utf-8") as f:
        text = f.read()
    text = re.sub(r"(from )[^;]+(; do not edit by hand\.)", r"\1" + label + r"\2", text, count=1)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    if os.path.exists(OUT_PACK):
        os.remove(OUT_PACK)
    if os.path.exists(BUILD_DIR):
        shutil.rmtree(BUILD_DIR)
    os.makedirs(BUILD_DIR, exist_ok=True)

    # Resolve source and table paths relative to this folder into temporary files for the tools.
    with open(PROFILE, encoding="utf-8") as f:
        profile = json.load(f)
    for t in profile["tables"]:
        t["file"] = os.path.join(HERE, t["file"])
    resolved_profile = os.path.join(BUILD_DIR, "profile.json")
    with open(resolved_profile, "w", encoding="utf-8") as f:
        json.dump(profile, f, indent=2)

    with open(RECIPE, encoding="utf-8") as f:
        recipe = json.load(f)
    recipe["sources"] = [os.path.join(HERE, s) for s in recipe["sources"]]
    resolved_recipe = os.path.join(BUILD_DIR, "recipe.json")
    with open(resolved_recipe, "w", encoding="utf-8") as f:
        json.dump(recipe, f, indent=2)

    run([sys.executable, "-I", TABLE_BUILD, "--profile", resolved_profile, "--all"])
    sanitize_header_path(TABLE, "profile.json")
    run([sys.executable, "-I", PACK_BUILD, "card", "--recipe", resolved_recipe, "--out", CARD])
    sanitize_header_path(CARD, "recipe.json")
    run([
        sys.executable, "-I", PACK_BUILD, "build3",
        "--recipe", resolved_recipe,
        "--profile", resolved_profile,
        "--build-dir", BUILD_DIR,
        "--out", OUT_PACK,
    ])
    said = subprocess.run([sys.executable, "-I", PACK_BUILD, "check", "--pack", OUT_PACK], cwd=OPEN_FIELD, check=True, capture_output=True, text=True).stdout
    print(said)
    wants = next(row for row in said.splitlines() if row.startswith("wants:"))[6:].replace("(optional)", "").split(",")
    strange = [w.strip() for w in wants if not w.strip().startswith("op1f_")]
    if strange:                                             # a memset, say: the loader would leave the pack out
        os.remove(OUT_PACK)
        sys.exit("the compiler calls what the unit does not have: " + ", ".join(strange))


if __name__ == "__main__":
    main()
