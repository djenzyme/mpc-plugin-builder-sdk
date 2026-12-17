"""Make the release zips and notes for one or all plugin sets.

Used by .github/workflows/release-sets.yml. Reads sets.json (next to this file), finds each plugin's
"<Manufacturer> - VST - <Name>" folder in the downloaded artifacts and writes, per set, into
<out>/<set>/:
  <Vendor>-<Set>-Set-v<version>.zip   every plugin folder of the set
  <Vendor>-<Plugin>-<plugin version>.zip   one per plugin
  notes.md, tag, title

  python .github/release-sets/make_release.py --set fx --version 1.0 --artifacts artifacts --out dist
"""
import argparse
import json
import os
import re
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))

REQUIREMENTS = """## Install

1. Unzip and copy each **"{vendor} - VST - <Name>"** folder into a `VST2 Plugins` folder on a drive the MPC can see.
2. The MPC needs **MPC OS 3.10.1 or later**, with external plugins switched on:
   **Preferences -> Enhancements (Beta) -> Enable Enhancements** and **External Plugin Support**.
3. The plugins appear under the manufacturer **{vendor}**.
"""

EFFECT_NOTE = ("**Effects** also run on the **MPC Sample** as Knob FX (firmware 1.4.0 or later; "
               "MIDI Config -> Dev Enhancements (Beta), then Custom Plug-In Support), installed through the "
               "MPC Sample's microSD card in SD Card Access mode.")
INSTRUMENT_NOTE = "**Instruments** do not run on the MPC Sample."


def safe(text):
    return re.sub(r"[^A-Za-z0-9.]+", "-", text).strip("-")


def find_folder(artifacts, artifact, name, vendor):
    want = "%s - VST - %s" % (vendor, name)
    base = os.path.join(artifacts, artifact)
    if not os.path.isdir(base):
        sys.exit("Artifact %s is missing: did its build run?" % artifact)
    for root, dirs, _files in os.walk(base):
        if want in dirs:
            return os.path.join(root, want)
        if os.path.basename(root) == want:
            return root
    sys.exit("No '%s' folder in artifact %s" % (want, artifact))


def add_folder(zf, folder):
    parent = os.path.dirname(folder)
    for root, _dirs, files in os.walk(folder):
        for f in sorted(files):
            path = os.path.join(root, f)
            zf.write(path, os.path.relpath(path, parent))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--set", required=True)
    ap.add_argument("--version", required=True)
    ap.add_argument("--artifacts", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()

    if not re.fullmatch(r"[0-9A-Za-z][0-9A-Za-z.\-]*", a.version):
        sys.exit("Version must be letters, digits, dots or dashes, e.g. 1.0")

    cfg = json.load(open(os.path.join(HERE, "sets.json"), encoding="utf-8"))
    vendor = cfg["vendor"]
    sets = [s for s in cfg["sets"] if a.set in ("all", s["id"])]
    if not sets:
        sys.exit("Unknown set %s" % a.set)

    for s in sets:
        out = os.path.join(a.out, s["id"])
        os.makedirs(out, exist_ok=True)
        rows, kinds = [], set()
        set_zip = os.path.join(out, "%s-%s-Set-v%s.zip" % (safe(vendor), safe(s["title"]), a.version))
        with zipfile.ZipFile(set_zip, "w", zipfile.ZIP_DEFLATED) as whole:
            for p in s["plugins"]:
                folder = find_folder(a.artifacts, p["artifact"], p["name"], vendor)
                manifest = json.load(open(os.path.join(folder, "plugin.json"), encoding="utf-8"))
                kind = manifest.get("kind", "")
                kinds.add(kind)
                one = os.path.join(out, "%s-%s-%s.zip" % (safe(vendor), safe(p["name"]), manifest["version"]))
                with zipfile.ZipFile(one, "w", zipfile.ZIP_DEFLATED) as zf:
                    add_folder(zf, folder)
                add_folder(whole, folder)
                desc = manifest.get("description", "").replace("|", "/")
                rows.append("| %s | %s | %s | %s |" % (p["name"], manifest["version"], kind, desc))
                print("  %s %s (%s)" % (p["name"], manifest["version"], kind))

        notes = ["**%s %s set, release %s**: %d plugin%s. Download the set zip for all of them, or a single "
                 "plugin's zip." % (vendor, s["title"], a.version, len(rows), "" if len(rows) == 1 else "s"), "",
                 "| Plugin | Version | Type | What it does |", "|---|---|---|---|"] + rows + ["",
                 REQUIREMENTS.format(vendor=vendor)]
        if "effect" in kinds:
            notes.append(EFFECT_NOTE)
        if "instrument" in kinds:
            notes += ["", INSTRUMENT_NOTE]
        notes += ["", "Each plugin folder holds its own README and licence."]
        open(os.path.join(out, "notes.md"), "w", encoding="utf-8").write("\n".join(notes) + "\n")
        open(os.path.join(out, "tag"), "w").write("%s-v%s" % (s["id"], a.version))
        open(os.path.join(out, "title"), "w").write("%s %s set v%s" % (vendor, s["title"], a.version))
        print("Set %s ready: tag %s-v%s" % (s["title"], s["id"], a.version))


if __name__ == "__main__":
    main()
