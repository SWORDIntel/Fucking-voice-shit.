#!/usr/bin/env python3
"""Compare local UTF-8 transcripts without uploading audio or text."""
import argparse
from pathlib import Path
import re
import unicodedata


def words(text):
    text = unicodedata.normalize("NFKC", text).casefold().replace("’", "'")
    return re.findall(r"[^\W_]+(?:'[^\W_]+)*", text)


def edit_count(reference, hypothesis):
    row = list(range(len(hypothesis) + 1))
    for i, a in enumerate(reference, 1):
        current = [i]
        for j, b in enumerate(hypothesis, 1):
            current.append(min(current[-1] + 1, row[j] + 1, row[j - 1] + (a != b)))
        row = current
    return row[-1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("transcripts", type=Path, nargs="+")
    args = parser.parse_args()
    ref = words(args.reference.read_text(encoding="utf-8"))
    if not ref:
        parser.error("reference contains no words")
    for path in args.transcripts:
        hyp = words(path.read_text(encoding="utf-8"))
        errors = edit_count(ref, hyp)
        print(f"{path.name}: WER {100 * errors / len(ref):.2f}% "
              f"({errors} edits / {len(ref)} reference words; hypothesis {len(hyp)} words)")


if __name__ == "__main__":
    main()
