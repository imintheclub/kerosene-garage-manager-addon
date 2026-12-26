"""Read Kerosene's local catalogs and print vehicle/part associations as CSV."""
import argparse
import csv
import os
import re
import sys
from collections import defaultdict
from pathlib import Path

_local = Path.home() / "AppData" / "Local"
_catalog = Path("darner/mods/Kerosene")
DEFAULT = Path(os.environ.get("LOCALAPPDATA", _local)) / _catalog
if not DEFAULT.is_dir() and (_local / _catalog).is_dir():
    DEFAULT = _local / _catalog


def rows(path):
    with path.open(encoding="utf-8-sig") as stream:
        for line in stream:
            line = line.strip()
            if line and not line.startswith("#"):
                yield line.split("|")


def query(root, model=None, pattern=""):
    labels = {}
    for tag, key, label, *_ in rows(root / "vehicle_parts.txt"):
        if tag == "P":
            labels[int(key, 16)] = label
    roster = {}
    for category, name, *metadata in rows(root / "vehicles.txt"):
        title = next((x[6:] for x in metadata if x.startswith("title=")), name)
        roster.setdefault(name, (category, title))
    linked = defaultdict(dict)
    owners = defaultdict(set)
    for name, raw in rows(root / "vehicle_model_parts.txt"):
        for token in raw.split(","):
            if token:
                part = int(token, 16)
                linked[name][part] = None
                owners[part].add(name)
    match = re.compile(pattern, re.I).search
    for name in sorted(roster.keys() | linked.keys()):
        if model and name != model:
            continue
        category, title = roster.get(name, ("", name))
        for part in linked[name] or (None,):
            key = f"0x{part:08X}" if part is not None else ""
            label = labels.get(part, "")
            if match(label) or match(key):
                yield name, title, category, key, label, len(owners[part])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=DEFAULT)
    parser.add_argument("--model", help="exact model code, e.g. cometretro")
    parser.add_argument("--match", default="", help="regex on label or hex part ID")
    args = parser.parse_args()
    sys.stdout.reconfigure(encoding="utf-8")
    writer = csv.writer(sys.stdout, lineterminator="\n")
    writer.writerow(["model", "title", "category", "part_id", "label", "linked_models"])
    writer.writerows(query(args.root, args.model, args.match))
