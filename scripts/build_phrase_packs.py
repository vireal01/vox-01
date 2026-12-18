#!/usr/bin/env python3
"""Validate authored VOX-01 text and emit immutable firmware tables."""

import argparse
import json
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
PACKS = ("cyberpunk", "ai", "glitch", "space")
CATEGORIES = ("adjective", "mass_noun", "count_noun", "verb", "status", "subject", "action", "place")
TAGS = {"data": 1, "entity": 2, "place": 4, "concept": 8}
PATTERNS = {
    ("adjective", "plural_or_mass"),
    ("the", "adjective", "singular_or_mass"),
    ("verb", "the", "object"),
    ("singular_or_mass", "status"),
    ("the", "subject", "action"),
    ("beyond", "the", "place"),
    ("inside", "the", "place"),
    ("where_is", "the", "subject"),
}


def require(condition, message):
    if not condition:
        raise ValueError(message)


def fields(item, required, optional=()):
    require(isinstance(item, dict), "expected an object")
    require(set(required) <= item.keys() <= set(required) | set(optional),
            f"unexpected or missing fields in {item!r}")


def number(value, maximum=255):
    require(type(value) is int and 1 <= value <= maximum, f"invalid positive integer: {value!r}")
    return value


def language(value, pattern):
    require(isinstance(value, str) and len(value) <= 60 and re.fullmatch(pattern, value),
            f"invalid text: {value!r}")
    return value


def tag_mask(values):
    require(isinstance(values, list) and values and all(isinstance(v, str) for v in values),
            f"invalid tags: {values!r}")
    require(len(set(values)) == len(values) and set(values) <= TAGS.keys(), f"invalid tags: {values!r}")
    return sum(TAGS[value] for value in values)


def read_pack(directory, pack_id):
    path = directory / f"{pack_id}.json"
    try:
        return compile_pack(pack_id, json.loads(path.read_text(encoding="utf-8")))
    except (ValueError, TypeError, KeyError) as error:
        raise ValueError(f"{path}: {error}") from error


def compile_pack(pack_id, data):
    fields(data, ("schema_version", "id", "label", "lexicon", "templates", "bank"))
    require(type(data["schema_version"]) is int and data["schema_version"] == 1, "unsupported schema version")
    require(data["id"] == pack_id, "pack ID must match its filename")
    language(data["label"], r"[A-Za-z]{1,9}")
    fields(data["lexicon"], CATEGORIES)
    tables = {}
    for category in CATEGORIES:
        entries = data["lexicon"][category]
        require(isinstance(entries, list) and entries, f"missing category: {category}")
        rows = []
        seen = set()
        for item in entries:
            noun = category in ("mass_noun", "count_noun")
            extra = ("tags",) if noun else ("accepts",) if category == "verb" else ()
            if category == "count_noun":
                extra += ("plural", "plural_syllables_hint")
            fields(item, ("text", "syllables_hint") + extra)
            value = language(item["text"], r"[a-z]+")
            require(value not in seen, f"duplicate {category}: {value}")
            seen.add(value)
            plural = language(item["plural"], r"[a-z]+") if "plural" in item else ""
            mask = tag_mask(item["tags"]) if noun else tag_mask(item["accepts"]) if category == "verb" else 0
            rows.append((value, plural, number(item["syllables_hint"], 30),
                         number(item["plural_syllables_hint"], 30) if plural else 0, mask))
        tables[category] = rows
    tables["noun"] = tables.pop("mass_noun") + tables.pop("count_noun")
    require(len({row[0] for row in tables["noun"]}) == len(tables["noun"]), "duplicate singular noun")
    for verb in tables["verb"]:
        require(all(any(noun[4] & bit for noun in tables["noun"]) for bit in TAGS.values() if verb[4] & bit),
                f"verb has unmatched object tags: {verb[0]}")

    require(isinstance(data["templates"], list) and data["templates"], "templates must be nonempty")
    templates = []
    identifiers = set()
    for item in data["templates"]:
        fields(item, ("id", "slots", "weight"))
        identifier = number(item["id"], 65535)
        require(identifier not in identifiers, f"duplicate template ID: {identifier}")
        identifiers.add(identifier)
        require(isinstance(item["slots"], list) and all(isinstance(slot, str) for slot in item["slots"]),
                "slots must be strings")
        slots = tuple(item["slots"])
        require(slots in PATTERNS, f"unsupported slot sequence: {slots}")
        slot_list = ", ".join(f"Slot::{slot}" for slot in slots)
        question = str(slots[0] == "where_is").lower()
        templates.append(f'{{{identifier}, {number(item["weight"])}, {question}, {{{slot_list}}}, {len(slots)}}}')

    require(isinstance(data["bank"], list) and data["bank"], "bank must be nonempty")
    bank = []
    seen = set()
    fallback_count = 0
    for item in data["bank"]:
        fields(item, ("text", "syllables_hint", "weight"), ("fallback",))
        value = language(item["text"], r"[A-Z][a-z]*(?: [a-z]+)*[.?]")
        require(value not in seen, f"duplicate bank phrase: {value}")
        seen.add(value)
        fallback = item.get("fallback", False)
        require(type(fallback) is bool, "fallback must be boolean")
        if fallback:
            require(len(value.split()) <= 3, f"fallback exceeds three words: {value}")
            fallback_count += 1
        bank.append(f'{{"{value}", {number(item["syllables_hint"])}, {number(item["weight"])}, {str(fallback).lower()}}}')
    require(fallback_count >= 3, "at least three short fallback phrases required")

    output = []
    for category, rows in tables.items():
        values = []
        for word, plural, syllables, plural_syllables, mask in rows:
            plural_literal = f'"{plural}"' if plural else "nullptr"
            values.append(f'{{"{word}", {plural_literal}, {syllables}, {plural_syllables}, {mask}}}')
        output.extend(table("Word", f"{pack_id}_{category}", values))
    output.extend(table("Template", f"{pack_id}_templates", templates))
    output.extend(table("BankEntry", f"{pack_id}_bank", bank))
    return output


def table(kind, name, rows):
    return [f"constexpr {kind} {name}[] = {{", *(f"    {row}," for row in rows), "};", ""]


def render(directory):
    output = ["// Generated by scripts/build_phrase_packs.py. Edit assets/text/*.json.", ""]
    for pack_id in PACKS:
        output.extend(read_pack(directory, pack_id))
    output.extend(["template<typename T, size_t N>", "constexpr Table<T> table(const T (&entries)[N]) {",
                   "    return {entries, N};", "}", "", "constexpr Pack packs[] = {"])
    for pack_id in PACKS:
        members = ("adjective", "noun", "verb", "status", "subject", "action", "place", "templates", "bank")
        output.append("    {")
        output.extend(f"        table({pack_id}_{member})," for member in members)
        output.append("    },")
    return "\n".join(output + ["};", ""])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input-dir", type=Path, default=ROOT / "assets/text")
    parser.add_argument("--output", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    try:
        expected = render(args.input_dir).encode("ascii")
        if args.check:
            require(args.output is not None, "--check requires --output")
            require(args.output.read_bytes() == expected, f"stale generated header: {args.output}")
        elif args.output:
            args.output.write_bytes(expected)
        else:
            sys.stdout.buffer.write(expected)
    except (OSError, ValueError) as error:
        print(error, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
