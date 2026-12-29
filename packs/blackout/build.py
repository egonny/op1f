#!/usr/bin/env python3
"""Build blackout.pack against the open-field checkout in this repository (or the one OPEN_FIELD names).

    python3 build.py

The Blackfin toolchain must be fetched first (open-field/docs/build.md, "Prerequisites").
"""

import json
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
OPEN_FIELD = os.path.abspath(os.environ.get("OPEN_FIELD") or os.path.join(HERE, "..", "..", "open-field"))
TOOL = os.path.join(OPEN_FIELD, "tools", "pack_build.py")
BUILD, OUT = os.path.join(HERE, "build"), os.path.join(HERE, "out")


def run(*arguments):
    subprocess.run([sys.executable, "-I", TOOL, *arguments], cwd=OPEN_FIELD, check=True)


def generated(kind, recipe, name):
    """Have the tool write a source from the recipe; its head then names the recipe as it is kept here."""
    path = os.path.join(HERE, name)
    if os.path.exists(path):
        os.remove(path)
    run(kind, "--recipe", recipe, "--out", path)
    with open(path, encoding="utf-8") as f:
        text = f.read()
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text.replace(recipe, "recipe.json").replace(os.path.relpath(recipe, OPEN_FIELD), "recipe.json").replace(HERE + os.sep, ""))


def main():
    if not os.path.isfile(TOOL):
        sys.exit("open-field is not there: git submodule update --init")
    shutil.rmtree(BUILD, ignore_errors=True)
    os.makedirs(BUILD)
    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(HERE, "recipe.json"), encoding="utf-8") as f:
        recipe = json.load(f)
    recipe["sources"] = [os.path.join(HERE, s) for s in recipe["sources"]]
    for ask in recipe["card"]["asks"]:
        for sound in ask.get("sounds", []):
            shutil.copy(os.path.join(HERE, sound["file"]), BUILD)
            sound["file"] = os.path.basename(sound["file"])
    resolved = os.path.join(BUILD, "recipe.json")
    with open(resolved, "w", encoding="utf-8") as f:
        json.dump(recipe, f, indent=2)
    generated("card", resolved, "blackout_card.s")
    pack = os.path.join(OUT, "blackout.pack")
    if os.path.exists(pack):
        os.remove(pack)
    run("build3", "--recipe", resolved, "--profile", os.path.join(OPEN_FIELD, "profiles", "op1f-1.7.3.json"), "--build-dir", BUILD, "--out", pack)
    said = subprocess.run([sys.executable, "-I", TOOL, "check", "--pack", pack], cwd=OPEN_FIELD, check=True, capture_output=True, text=True).stdout
    print(said)
    wants = next(row for row in said.splitlines() if row.startswith("wants:"))[6:].replace("(optional)", "").split(",")
    strange = [w.strip() for w in wants if not w.strip().startswith("op1f_")]
    if strange:                                            # a division, say: the loader would leave the pack out
        os.remove(pack)
        sys.exit("the compiler calls what the unit does not have: " + ", ".join(strange))


if __name__ == "__main__":
    main()
