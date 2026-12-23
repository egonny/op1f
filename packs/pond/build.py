#!/usr/bin/env python3
"""Build pond.pack against the open-field checkout in this repository (or the one OPEN_FIELD names).

    python3 build.py

The Blackfin toolchain must be fetched first (open-field/docs/build.md, "Prerequisites"). The recordings are a file of
their own here, pond.bin (make_bank.py makes it), and go into the pack's file a quarter smaller (squeeze.py), behind the part
the unit loads at the start.
"""

import json
import os
import shutil
import subprocess
import sys

from squeeze import squeeze

HERE = os.path.dirname(os.path.abspath(__file__))
OPEN_FIELD = os.path.abspath(os.environ.get("OPEN_FIELD") or os.path.join(HERE, "..", "..", "open-field"))
TOOL = os.path.join(OPEN_FIELD, "tools", "pack_build.py")
PIECE = 1 << 20                                            # the base's ART_LARGEST (module/build_r6d_cards.cpp)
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
    for p in recipe["pictures"]:
        p["file"] = os.path.join(HERE, p["file"])
    # The recordings go where a pack keeps its pictures, in pieces: the base leaves out a pack that carries a larger one.
    bank_path = os.path.join(HERE, "pond.bin")
    if not os.path.isfile(bank_path):
        subprocess.run([sys.executable, os.path.join(HERE, "make_bank.py")], cwd=HERE, check=True)
    with open(bank_path, "rb") as f:
        bank = squeeze(f.read())
    for at in range(0, len(bank), PIECE):
        name = "pond.%d.bin" % (at // PIECE + 1)
        with open(os.path.join(BUILD, name), "wb") as f:
            f.write(bank[at:at + PIECE])
        recipe["pictures"].append({"name": name, "file": os.path.join(BUILD, name)})
    for ask in recipe["card"]["asks"]:
        for sound in ask.get("sounds", []):
            shutil.copy(os.path.join(HERE, sound["file"]), BUILD)
            sound["file"] = os.path.basename(sound["file"])
    resolved = os.path.join(BUILD, "recipe.json")
    with open(resolved, "w", encoding="utf-8") as f:
        json.dump(recipe, f, indent=2)
    generated("card", resolved, "pond_card.s")
    generated("pictures", resolved, "pond_pictures.s")
    pack = os.path.join(OUT, "pond.pack")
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
    if os.path.getsize(pack) > 4 << 20:                    # open-field's door takes no larger pack file
        os.remove(pack)
        sys.exit("the pack is over 4 MiB: the install page could not send it")


if __name__ == "__main__":
    main()
