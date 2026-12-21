"""Generate the reviewed static guide file locally. Never upload or fetch content."""
import argparse
import hashlib
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parent


def require(condition, message):
    if not condition:
        raise ValueError(message)


def label(value, limit=256):
    return isinstance(value, str) and value.strip() and len(value.encode()) <= limit and min(value) >= " "


def source(root, name, folder):
    path = (root / name).resolve()
    require(path.is_relative_to((root / folder).resolve()), f"Invalid {folder} path {name}")
    text = path.read_text(encoding="utf-8")
    require(text.strip() and "\0" not in text, f"Empty or invalid file {name}")
    return text


def generate(root=ROOT):
    doc = json.loads((root / "catalog.json").read_text(encoding="utf-8"))
    require(doc["schema"] == "gadget-table-guidance/v1" and type(doc["version"]) is int
            and 1 <= doc["version"] <= 999999, "Invalid schema or edition")
    require(label(doc["publishedBy"]) and label(doc["publishedAt"], 64)
            and label(doc["changeSummary"], 2048), "Missing edition details")
    require(1 <= len(doc["topics"]) <= 128, "Invalid topic count")
    ids = set()
    for row in doc["topics"]:
        key = row["id"]
        require(label(key, 64) and re.fullmatch(r"[a-z0-9]+(?:-[a-z0-9]+)*", key)
                and key != "startup" and key not in ids, f"Invalid or duplicate ID {key}")
        ids.add(key)
        require(label(row["title"]) and label(row["category"]) and label(row["summary"], 2048), key)
        text = source(root, row.pop("file"), "topics")
        if section := row.pop("section", None):
            marker = "## " + section + "\n"
            require(text.count(marker) == 1, f"Missing or ambiguous section {key}")
            text = text[text.index(marker):].split("\n## ", 1)[0]
        row["text"] = text
        example = row.pop("exampleFile", "")
        row.setdefault("exampleSource", "")
        row.setdefault("exampleNote", "")
        require(bool(example) == bool(row["exampleSource"]) and isinstance(row["exampleNote"], str)
                and "\0" not in row["exampleNote"], f"Invalid example {key}")
        for path in [row["source"]] + ([row["exampleSource"]] if example else []):
            require(label(path) and not re.search(r"^/|[:\\]|\.\.", path), f"Invalid source {key}")
        row["exampleCode"] = source(root, example, "examples") if example else ""
        body = "\n".join(row[k] for k in ("text", "exampleSource", "exampleCode", "exampleNote"))
        row["revision"] = hashlib.sha256(body.encode()).hexdigest()[:12]
    require(doc["start"] in ids, "Missing start topic")
    data = (json.dumps(doc, ensure_ascii=False, indent=2) + "\n").encode()
    require(len(data) <= 4 * 1024 * 1024 and b')WORKSHOP"' not in data, "Cannot embed this edition")
    return data


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--check", action="store_true", help="Compare existing outputs without writing")
    cli.add_argument("--output", action="append", type=Path, required=True)
    args = cli.parse_args()
    data = generate()
    for target in args.output:
        if args.check:
            require(target.read_bytes().replace(b"\r\n", b"\n") == data, f"Stale snapshot {target}")
        else:
            target.write_bytes(data)
        print(target, hashlib.sha256(data).hexdigest())
