"""Compare menu assignments with an unmodified LSB source tree.

The source data is a proxy for normal donor behavior. No game DAT is read.
The live server still owns range, target, loadout, TP and cooldown checks.
"""
import argparse
from collections import Counter, defaultdict
import csv
import json
from pathlib import Path
import re

import yaml


WEAPONS = {
    "Sword": "sword", "Dagger": "dagger", "Dagger + crossbow": "dagger",
    "Hand-to-hand": "hand_to_hand", "Club + shield": "club", "Great sword": "great_sword",
    "Crossbow": "marksmanship",
}


def compare(registry, source):
    sql = (source / "sql/abilities.sql").read_text(encoding="utf-8")
    records = re.findall(r"INSERT INTO `abilities` VALUES \(([^\n;]+)\);", sql)
    abilities = {int(row[0]): row for row in csv.reader(records, quotechar="'", escapechar=chr(92))}
    table = yaml.safe_load((source / "data/weapon_skills.yaml").read_text(encoding="utf-8"))
    weapons = {r["id"]: r for r in table["weapon_skills"].values()}
    report = defaultdict(list)
    counts = Counter()
    for kit in json.loads(registry.read_text(encoding="utf-8")):
        for entry in kit["actions"]:
            kind = entry["kind"]
            if kind not in ("Ability", "Weapon skill"):
                continue
            counts[kind] += 1
            number = entry["id"]
            label = f"{kit['name']} {number} {entry['title']}"
            if kind == "Ability":
                donor = abilities[number]
                target = int(donor[4])
                group = int(donor[6])
                distance = float(donor[13])
                if target & entry["validTarget"] != entry["validTarget"]:
                    raise ValueError(f"Required target unavailable for {label}")
                if target != entry["validTarget"]:
                    report["Wider target mask"].append(f"{label} ({target} to {entry['validTarget']})")
                if group != entry["recastId"]:
                    report["Shared recast remap"].append(f"{label} ({group} to {entry['recastId']})")
                if int(donor[5]) != entry["cooldown"]:
                    counts["duration"] += 1
            else:
                donor = weapons[number]
                if entry["validTarget"] != 4 or donor["target"] != ["hostile"]:
                    raise ValueError(f"Unexpected weapon skill target for {label}")
                family = entry["weapon"]
                distance = donor["range"]
                if family == "Any legal melee family":
                    report["Variable weapon family"].append(f"{label} ({donor['skill']})")
                elif WEAPONS[family] != donor["skill"]:
                    raise ValueError(f"Wrong weapon family for {label}")
                if kit["key"] == "scarletweaver":
                    report["Control usable below 1000 TP"].append(label)
            if distance != entry["range"]:
                if entry["target"] == "Melee" and distance == 3:
                    counts[f"{kind} melee"] += 1
                else:
                    direction = "shorter" if distance < entry["range"] else "longer"
                    report[f"{kind} with {direction} donor range"].append(
                        f"{label} ({distance:g} to {entry['range']})")
    if counts["Ability"] != 59 or counts["Weapon skill"] != 56:
        raise ValueError("Missing actions in the eight-kit registry")
    print("Compared all 59 ability choices and 56 weapon skills with the base LSB carriers.")
    print(f"{counts['duration']} ability recast durations differ from the donors.")
    print("Ordinary melee reach (donor 3, menu 4)")
    print(f"  Ability count {counts['Ability melee']}, weapon skill count {counts['Weapon skill melee']}")
    for category, entries in sorted(report.items()):
        print(f"{category} ({len(entries)})")
        for entry in entries:
            print(f"  {entry}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("registry", type=Path, help="Server registry/eight_souls.json")
    parser.add_argument("source", type=Path, help="LSB tree containing sql and data directories")
    args = parser.parse_args()
    compare(args.registry, args.source)
