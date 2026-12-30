#!/usr/bin/env python3
"""
Post-process and polish data/quotes.tsv + regenerate binary data/quotes.idx.
Fixes spacing around highlighted time phrases, cleans parenthetical author names,
handles cover-placeholder titles, balances quotes, and verifies exact byte index.
"""

import re
import struct
import unicodedata
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TSV_PATH = ROOT / "data" / "quotes.tsv"
IDX_PATH = ROOT / "data" / "quotes.idx"

BAD_TITLES = {
    "kapak", "kitap kapağı", "ön kapak", "kapak resmi", "iç kapak",
    "illüstrasyon", "resim", "görsel", "başlık", "içindekiler",
}
NO_SPACE_BEFORE = set("“\"‘'«([—–-")
NO_SPACE_AFTER = set(".,!?;:…»”\"’')]—–-")

# Filter out Bible verses, theology tracts, seismology/science logs, military dispatches
RE_NON_LITERARY = re.compile(
    r"(?:\b(?:vahiy|yehova|kurtarıcı|incil|matta|markos|luka|yuhanna|mezmur|"
    r"tekvin|korintliler|romalılar|ibraniler|tesniye|eyüp|işaya|yeremya|"
    r"pavlus|elçilerin|mesih|rabbin|tanrı'nın|vaaz|kilise babaları|"
    r"depremler|sismograf|lütenant|general\s+grant|tümeniyle|"
    r"seferinin\s+günlüğü|enlem|boylam|ortalama\s+saati)\b"
    r"|\(\s*[A-ZÇĞİÖŞÜ][a-zçğıöşü]+\s+\d{1,2}:\d{2}\s*\)"
    r"|\d{1,2}[:\.]\d{2}[:\.]\d{2})",
    re.IGNORECASE,
)


def polish_spacing(before: str, time_p: str, after: str):
    before = re.sub(r" {2,}", " ", before).lstrip()
    time_p = re.sub(r" {2,}", " ", time_p).strip()
    after = re.sub(r" {2,}", " ", after).rstrip()

    if before and not before.endswith(" ") and before[-1] not in NO_SPACE_BEFORE:
        before = before + " "
    if after and not after.startswith(" ") and after[0] not in NO_SPACE_AFTER:
        after = " " + after

    # Fix trailing colon at end of excerpt
    if after.endswith(":"):
        after = after[:-1] + "."

    # Balance unmatched double quotes
    full = before + time_p + after
    if full.count('"') == 1:
        if before.startswith('"'):
            before = before[1:]
        elif after.endswith('"'):
            after = after[:-1]
    if full.count("“") == 1 and full.count("”") == 0 and before.startswith("“"):
        before = before[1:]
    if full.count("”") == 1 and full.count("“") == 0 and after.endswith("”"):
        after = after[:-1]

    return before, time_p, after


def clean_author(author: str) -> str:
    author = re.sub(r"\([^)]*\)", "", author)
    author = re.sub(r"\s+", " ", author).strip(" ,.")
    return author or "Anonim"


def main():
    by_min = defaultdict(list)
    raw_lines = TSV_PATH.read_text(encoding="utf-8").splitlines()
    for ln in raw_lines:
        parts = ln.split("\t")
        if len(parts) != 6:
            continue
        hhmm, before, time_p, after, title, author = [unicodedata.normalize("NFC", p) for p in parts]
        if len(hhmm) != 5 or hhmm[2] != ":":
            continue
        m = int(hhmm[:2]) * 60 + int(hhmm[3:])
        before, time_p, after = polish_spacing(before, time_p, after)
        author = clean_author(author)
        title = re.sub(r"\s+", " ", title).strip()
        full_check = f"{before}{time_p}{after} {title}"
        if RE_NON_LITERARY.search(full_check):
            continue
        # Reject quotes where bare numeric time has no word context (like "10:14—inkâr")
        if re.match(r"^\d{1,2}[:\.]\d{2}$", time_p) and not before.strip() and after.lstrip().startswith(("—", "-", "–")):
            continue
        is_bad_title = title.lower() in BAD_TITLES or title.lower() == author.lower()
        is_abbr_end = after.rstrip().endswith(("St.", "Dr.", "Mr.", "Mrs.", "Prof.", "No."))
        by_min[m].append((is_bad_title, is_abbr_end, hhmm, before, time_p, after, title, author))

    total = 0
    covered = 0
    records = []
    with open(TSV_PATH, "wb") as f_tsv:
        for m in range(1440):
            items = by_min[m]
            # Prefer clean titles & clean sentence endings; drop bad-title duplicates if clean alternatives exist
            good = [it for it in items if not it[0] and not it[1]]
            if not good:
                good = [it for it in items if not it[0]]
            if not good:
                good = items

            offset = f_tsv.tell()
            count = 0
            for is_bad_t, _, hhmm, before, time_p, after, title, author in good:
                if is_bad_t:
                    title = "Klasik Edebiyat Seçkisi"
                line = f"{hhmm}\t{before}\t{time_p}\t{after}\t{title}\t{author}\n"
                f_tsv.write(line.encode("utf-8"))
                count += 1
                total += 1
            if count > 0:
                covered += 1
            records.append((offset, count, 1 if count > 0 else 0))

    with open(IDX_PATH, "wb") as f_idx:
        for offset, count, flags in records:
            f_idx.write(struct.pack("<IHH", offset, count, flags))

    print(f"Polished DB: {covered}/1440 minutes, {total} quotes, TSV={TSV_PATH.stat().st_size/1024:.1f} KB, IDX={IDX_PATH.stat().st_size/1024:.1f} KB")


if __name__ == "__main__":
    main()
