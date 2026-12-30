#!/usr/bin/env python3
"""
Yazar Saati — Açık Kaynak Veri Seti Paketleyici (Dataset Packager)

data/demo_tr.tsv (saf Türk yazarlar) ve data/quotes.tsv dosyalarını birleştirir,
data/quotes.idx ikili indeksini günceller ve diğer geliştiricilerin web, mobil,
Raspberry Pi, E-Ink veya ESP32 projelerinde doğrudan kullanabileceği standart
dosyaları dataset/ klasörüne üretir:

  - dataset/quotes.json           (Dakika bazlı ana JSON veri seti + metadata)
  - dataset/quotes.csv            (RFC-4180 UTF-8 CSV)
  - dataset/quotes.tsv            (ESP32/gömülü sistemler için hafif TSV)
  - dataset/quotes.idx            (1440 × 8 bayt O(1) ikili indeks)
  - dataset/turkish_authors.json  (Sadece Türk yazarlar seçkisi — JSON)
  - dataset/turkish_authors.csv   (Sadece Türk yazarlar seçkisi — CSV)
  - dataset/missing_minutes.json  (Eksik dakikalar listesi — JSON)
  - dataset/missing_minutes.txt   (Eksik dakikalar listesi — düz metin)
  - dataset/COVERAGE.md           (24×60 saatlik görsel kapsama haritası)
"""

import csv
import datetime
import json
import re
import shutil
import struct
import unicodedata
from collections import Counter, defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DATA_DIR = ROOT / "data"
DATASET_DIR = ROOT / "dataset"

DEMO_TSV = DATA_DIR / "demo_tr.tsv"
QUOTES_TSV = DATA_DIR / "quotes.tsv"
QUOTES_IDX = DATA_DIR / "quotes.idx"

KNOWN_TURKISH_AUTHORS = {
    "sabahattin ali",
    "ömer seyfettin",
    "oğuz atay",
    "orhan kemal",
    "mehmet rauf",
    "cemal süreya",
    "ümit yaşar oğuzcan",
    "halit ziya uşaklıgil",
    "halid ziya uşaklıgil",
    "ahmet hamdi tanpınar",
    "yusuf atılgan",
    "sait faik abasıyanık",
    "yaşar kemal",
    "peyami safa",
    "reşat nuri güntekin",
    "hüseyin rahmi gürpınar",
    "ahmet mithat efendi",
    "memduh şevket esendal",
    "yakup kadri karaosmanoğlu",
    "halide edib adıvar",
    "orhan pamuk",
    "ihsan oktay anar",
    "tezer özlü",
    "nazım hikmet",
    "orhan veli kanık",
}


def tr_lower(s: str) -> str:
    return s.replace("İ", "i").replace("I", "ı").lower()


def is_turkish_author(author: str) -> bool:
    return tr_lower(author.strip()) in KNOWN_TURKISH_AUTHORS


def norm_key(before: str, tp: str, after: str) -> str:
    full = (before + tp + after).strip()
    return tr_lower(re.sub(r"\W+", "", full)[:80])


def read_tsv(path: Path):
    rows = []
    if not path.exists():
        return rows
    for ln in path.read_text(encoding="utf-8").splitlines():
        parts = ln.split("\t")
        if len(parts) != 6:
            continue
        hhmm, before, tp, after, title, author = [unicodedata.normalize("NFC", p) for p in parts]
        if len(hhmm) != 5 or hhmm[2] != ":":
            continue
        h, m = int(hhmm[:2]), int(hhmm[3:])
        if not (0 <= h <= 23 and 0 <= m <= 59):
            continue
        rows.append({
            "minute": h * 60 + m,
            "time": hhmm,
            "before": before,
            "time_phrase": tp,
            "after": after,
            "quote": (before + tp + after).strip(),
            "title": title.strip(),
            "author": author.strip(),
            "turkish_author": is_turkish_author(author),
        })
    return rows


def main():
    DATASET_DIR.mkdir(parents=True, exist_ok=True)

    demo_rows = read_tsv(DEMO_TSV)
    main_rows = read_tsv(QUOTES_TSV)

    # Merge demo_tr.tsv into main quotes with highest priority per minute (deduped)
    by_min = defaultdict(list)
    seen_per_min = defaultdict(set)

    # Priority 1: Turkish author demo rows first
    for r in demo_rows:
        k = norm_key(r["before"], r["time_phrase"], r["after"])
        if k not in seen_per_min[r["minute"]]:
            r["turkish_author"] = True
            by_min[r["minute"]].append(r)
            seen_per_min[r["minute"]].add(k)

    # Priority 2: Existing mined Turkish book quotes (keep up to 3 per minute)
    for r in main_rows:
        k = norm_key(r["before"], r["time_phrase"], r["after"])
        if k in seen_per_min[r["minute"]]:
            continue
        if len(by_min[r["minute"]]) >= 3 and not r["turkish_author"]:
            continue
        by_min[r["minute"]].append(r)
        seen_per_min[r["minute"]].add(k)

    # Re-write merged data/quotes.tsv and exact binary data/quotes.idx
    index_records = []
    all_merged = []
    missing_minutes = []
    minutes_map = {}

    with open(QUOTES_TSV, "wb") as f_tsv:
        for mod in range(1440):
            hhmm = f"{mod // 60:02d}:{mod % 60:02d}"
            items = by_min[mod]
            offset = f_tsv.tell()
            count = len(items)
            if count > 0:
                minutes_map[hhmm] = []
                for it in items:
                    line = f"{it['time']}\t{it['before']}\t{it['time_phrase']}\t{it['after']}\t{it['title']}\t{it['author']}\n"
                    f_tsv.write(line.encode("utf-8"))
                    all_merged.append(it)
                    minutes_map[hhmm].append({
                        "time": it["time"],
                        "before": it["before"],
                        "time_phrase": it["time_phrase"],
                        "after": it["after"],
                        "quote": it["quote"],
                        "title": it["title"],
                        "author": it["author"],
                        "turkish_author": it["turkish_author"],
                    })
            else:
                missing_minutes.append(hhmm)
            index_records.append((offset, count, 1 if count > 0 else 0))

    with open(QUOTES_IDX, "wb") as f_idx:
        for off, cnt, fl in index_records:
            f_idx.write(struct.pack("<IHH", off, cnt, fl))

    # Copy ESP32-ready binary & TSV files to dataset/
    shutil.copy2(QUOTES_TSV, DATASET_DIR / "quotes.tsv")
    shutil.copy2(QUOTES_IDX, DATASET_DIR / "quotes.idx")

    # Compute rich statistics
    covered_count = len(minutes_map)
    missing_count = len(missing_minutes)
    coverage_pct = round(covered_count / 14.4, 2)
    unique_authors = sorted({r["author"] for r in all_merged})
    unique_books = sorted({(r["title"], r["author"]) for r in all_merged})
    tr_author_quotes = [r for r in all_merged if r["turkish_author"]]
    today_str = datetime.date.today().isoformat()

    metadata = {
        "name": "Yazar Saati — Türkçe Edebiyat Saati Alıntı Veri Seti",
        "version": "1.0.0",
        "language": "tr",
        "generated_at": today_str,
        "total_minutes": 1440,
        "covered_minutes": covered_count,
        "missing_minutes": missing_count,
        "coverage_percent": coverage_pct,
        "total_quotes": len(all_merged),
        "turkish_author_quotes": len(tr_author_quotes),
        "unique_authors": len(unique_authors),
        "unique_books": len(unique_books),
        "sources": [
            "Türkçe Vikikaynak (tr.wikisource.org) — Kamu malı / CC BY-SA 4.0 Türk edebiyatı eserleri",
            "Türkçe Vikisöz (tr.wikiquote.org) — CC BY-SA 4.0 Türk yazar alıntıları",
            "crudfab/kitaplar-tr (Hugging Face) — CC0-1.0 Türkçeye çevrilmiş kamu malı klasikler",
        ],
    }

    # 1. dataset/quotes.json
    (DATASET_DIR / "quotes.json").write_text(
        json.dumps({"metadata": metadata, "minutes": minutes_map}, ensure_ascii=False, indent=2) + "\n",
        encoding="utf-8",
    )

    # 2. dataset/quotes.csv
    csv_fields = ["time", "before", "time_phrase", "after", "quote", "title", "author", "turkish_author"]
    with open(DATASET_DIR / "quotes.csv", "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=csv_fields)
        w.writeheader()
        for r in all_merged:
            w.writerow({k: r[k] for k in csv_fields})

    # 3. dataset/turkish_authors.json & .csv
    tr_clean = [
        {
            "time": r["time"],
            "before": r["before"],
            "time_phrase": r["time_phrase"],
            "after": r["after"],
            "quote": r["quote"],
            "title": r["title"],
            "author": r["author"],
        }
        for r in demo_rows
    ]
    (DATASET_DIR / "turkish_authors.json").write_text(
        json.dumps(
            {
                "metadata": {
                    "name": "Yazar Saati — Saf Türk Yazarlar Seçkisi",
                    "language": "tr",
                    "generated_at": today_str,
                    "total_quotes": len(tr_clean),
                    "authors": sorted({r["author"] for r in tr_clean}),
                },
                "quotes": tr_clean,
            },
            ensure_ascii=False,
            indent=2,
        ) + "\n",
        encoding="utf-8",
    )
    with open(DATASET_DIR / "turkish_authors.csv", "w", encoding="utf-8", newline="") as f:
        tr_fields = ["time", "before", "time_phrase", "after", "quote", "title", "author"]
        w = csv.DictWriter(f, fieldnames=tr_fields)
        w.writeheader()
        for r in tr_clean:
            w.writerow(r)

    # 4. dataset/missing_minutes.json & .txt
    missing_by_hour = defaultdict(list)
    for hhmm in missing_minutes:
        missing_by_hour[hhmm[:2]].append(hhmm)

    (DATASET_DIR / "missing_minutes.json").write_text(
        json.dumps(
            {
                "total_minutes": 1440,
                "covered_minutes": covered_count,
                "missing_count": missing_count,
                "coverage_percent": coverage_pct,
                "missing_minutes": missing_minutes,
                "by_hour": dict(missing_by_hour),
            },
            ensure_ascii=False,
            indent=2,
        ) + "\n",
        encoding="utf-8",
    )
    (DATASET_DIR / "missing_minutes.txt").write_text(
        "\n".join(missing_minutes) + "\n",
        encoding="utf-8",
    )

    # 5. dataset/COVERAGE.md (Visual 24x60 minute coverage heatmap + hourly breakdown)
    cov_lines = [
        "# Dakika Kapsama Raporu (00:00 – 23:59)",
        "",
        f"- **Kapsanan benzersiz dakika:** **{covered_count} / 1440** (**%{coverage_pct:.1f}**)",
        f"- **Eksik dakika:** **{missing_count} / 1440**",
        f"- **Toplam alıntı:** **{len(all_merged)}** ({len(unique_books)} kitap, {len(unique_authors)} yazar)",
        f"- **Saf Türk yazarlar demo seçkisi:** **{len(tr_clean)}** alıntı",
        "",
        "## 24×60 Görsel Kapsama Haritası",
        "`█` = en az 1 gerçek kitap alıntısı var &nbsp;|&nbsp; `·` = eksik dakika",
        "",
        "```text",
        "Saat   0         1         2         3         4         5        Dolu",
        "       012345678901234567890123456789012345678901234567890123456789",
    ]
    for hr in range(24):
        bar = []
        cnt = 0
        for mn in range(60):
            hhmm = f"{hr:02d}:{mn:02d}"
            if hhmm in minutes_map:
                bar.append("█")
                cnt += 1
            else:
                bar.append("·")
        cov_lines.append(f"{hr:02d}:xx  {''.join(bar)}  {cnt:2d}/60")
    cov_lines.extend([
        "```",
        "",
        "## Saatlik Eksik Dakikalar",
        "Katkı yapmak istediğiniz bir dakikayı seçip gerçek bir Türkçe kitaptan alıntı ile Pull Request açabilirsiniz:",
        "",
        "| Saat | Dolu | Eksik | Eksik Dakikalar |",
        "|---|---:|---:|---|",
    ])
    for hr in range(24):
        hkey = f"{hr:02d}"
        miss = missing_by_hour.get(hkey, [])
        done = 60 - len(miss)
        miss_str = ", ".join(f"`{m}`" for m in miss) if miss else "Eksik yok!"
        cov_lines.append(f"| `{hkey}:xx` | {done}/60 | {len(miss)} | {miss_str} |")

    cov_lines.append("")
    (DATASET_DIR / "COVERAGE.md").write_text("\n".join(cov_lines), encoding="utf-8")

    print(json.dumps(metadata, ensure_ascii=False, indent=2))
    print("\nPackaged dataset files:")
    for p in sorted(DATASET_DIR.iterdir()):
        print(f"  {p.name:24s} {p.stat().st_size / 1024:7.1f} KB")


if __name__ == "__main__":
    main()
