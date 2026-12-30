#!/usr/bin/env python3
"""
Yazar Saati — Türkçe Kitap Alıntı Veritabanı Oluşturucu

Kaynaklar (öncelik sırasıyla):
  1. Kullanıcının kendi kitapları (./books/*.txt ve ./books/*.epub) — öncelik 4
  2. Türkçe Vikikaynak (tr.wikisource.org) telifsiz Türk edebiyatı klasikleri
     (Sabahattin Ali, Halit Ziya Uşaklıgil, Ömer Seyfettin vb.) — öncelik 3
  3. Açık kaynak CC0-1.0 Türkçe kitap derlemi (HuggingFace crudfab/kitaplar-tr,
     Türkçeye çevrilmiş dünya edebiyatı klasikleri) — öncelik 1-2

Çıktılar:
  - data/quotes.tsv  (ESP32 LittleFS'e yüklenecek UTF-8 alıntı dosyası)
  - data/quotes.idx  (1440 × 8 bayt = 11.5 KB O(1) ikili dakika indeksi)
  - tools/coverage_report.txt (Kapsama ve kaynak raporu)
"""

import argparse
import html
import os
import re
import struct
import sys
import unicodedata
import urllib.parse
import zipfile
from collections import defaultdict
from pathlib import Path
from typing import Dict, List, Optional, Tuple

import requests

from turkish_time_extractor import ExtractedQuote, extract_quotes_from_text, tr_lower

ROOT_DIR = Path(__file__).resolve().parent.parent
DATA_DIR = ROOT_DIR / "data"
BOOKS_DIR = ROOT_DIR / "books"
CACHE_DIR = Path("/tmp/yazarsaati_cache")

WIKISOURCE_API = "https://tr.wikisource.org/w/api.php"
HF_PARQUET_BASE = "https://huggingface.co/datasets/crudfab/kitaplar-tr/resolve/main/data"

# Preferred literary bookshelves/subjects in crudfab/kitaplar-tr
FICTION_KEYWORDS = (
    "fiction", "novel", "story", "stories", "literature", "adventure",
    "mystery", "detective", "romance", "classics", "gothic", "horror",
    "science fiction", "drama", "fantasy", "short stories", "crime",
)
NON_LITERARY_KEYWORDS = (
    "dictionary", "encyclopedia", "catalogue", "catalog", "bibliography",
    "index", "almanac", "calendar", "census", "statute", "law", "treatise",
    "manual", "handbook", "grammar", "textbook", "bible", "testament",
    "cookery", "cooking", "recipes", "botany", "geology", "astronomy",
    "mathematics", "chemistry", "physics", "anatomy", "medicine", "surgery",
    "directory", "register", "proceedings", "transactions", "report of",
)


def tr_title_case(s: str) -> str:
    """Turkish-aware Title Case for ALL-CAPS headings."""
    words = s.split()
    out = []
    small = {"ve", "ile", "ya", "da", "de", "ki", "mi", "mı", "mu", "mü", "bir", "için"}
    for i, w in enumerate(words):
        lw = tr_lower(w)
        if i > 0 and lw in small:
            out.append(lw)
        elif lw:
            first = lw[0]
            if first == "i":
                up = "İ"
            elif first == "ı":
                up = "I"
            else:
                up = first.upper()
            out.append(up + lw[1:])
    return " ".join(out)


def clean_author_name(raw: str) -> str:
    """Convert 'Twain, Mark, 1835-1910' -> 'Mark Twain'."""
    if not raw:
        return "Anonim"
    # Take primary author if separated by ';'
    raw = raw.split(";")[0].strip()
    # Strip birth/death years, parenthetical expansions, and roles like [Translator]
    raw = re.sub(r"\[[^\]]+\]", "", raw)
    raw = re.sub(r"\([^)]*\)", "", raw)
    raw = re.sub(r",?\s*\d{3,4}?\s*-\s*\d{0,4}\??", "", raw)
    raw = re.sub(r",?\s*(?:b\.|d\.|fl\.|ca\.)\s*\d{3,4}", "", raw)
    raw = raw.strip(" ,;")
    if "," in raw:
        parts = [p.strip() for p in raw.split(",", 1)]
        if parts[1] and not any(k in parts[1].lower() for k in ("sir", "lord", "jr", "sr", "baron")):
            raw = f"{parts[1]} {parts[0]}"
        elif parts[1]:
            raw = f"{parts[1]} {parts[0]}"
    raw = re.sub(r"\s+", " ", raw).strip(" ,.")
    return raw[:48] if raw else "Anonim"


def extract_turkish_title(text: str, fallback_title: str, author_clean: str = "") -> str:
    """Try to read the translated Turkish title from the top lines of book text."""
    bad_exact = {
        "kapak", "kitap kapağı", "ön kapak", "kapak resmi", "iç kapak",
        "illüstrasyon", "resim", "görsel", "başlık", "içindekiler", "önsöz",
        "giriş", "ithaf", "birinci bölüm", "bölüm 1", "bölüm i",
    }
    lines = [ln.strip() for ln in text[:1200].splitlines() if ln.strip()]
    for ln in lines[:6]:
        low = tr_lower(ln)
        if low in bad_exact or any(bad in low for bad in ("bölüm", "içindekiler", "önsöz", "giriş", "proje gutenberg", "çeviren", "yazan", "kapak", "illüstrasyon", "resim")):
            continue
        if 3 <= len(ln) <= 72 and not ln.endswith(".") and not re.match(r"^\d+$", ln):
            cleaned = re.sub(r"[*_#\"]+", "", ln).strip(" -—:")
            if len(cleaned) >= 3 and tr_lower(cleaned) != tr_lower(author_clean):
                alpha = [c for c in cleaned if c.isalpha()]
                if alpha and sum(c.isupper() for c in alpha) / len(alpha) > 0.7:
                    cleaned = tr_title_case(cleaned)
                return cleaned[:60]
    ft = re.sub(r"\s*[\r\n]+\s*", " — ", fallback_title or "Bilinmeyen Eser")
    ft = ft.split(":")[0].strip()
    return ft[:60]


# ---------------------------------------------------------------------------
# Source 1: Local user books (./books/*.txt, ./books/*.epub)
# ---------------------------------------------------------------------------

def read_epub_text(path: Path) -> Tuple[str, str, str]:
    """Extract plain text, title, and author from an EPUB file without extra deps."""
    title = path.stem.replace("_", " ").replace("-", " ")
    author = "Türk Edebiyatı"
    chunks: List[str] = []
    with zipfile.ZipFile(path, "r") as zf:
        for name in zf.namelist():
            if name.lower().endswith(".opf"):
                opf = zf.read(name).decode("utf-8", errors="ignore")
                mt = re.search(r"<dc:title[^>]*>(.*?)</dc:title>", opf, re.I | re.S)
                ma = re.search(r"<dc:creator[^>]*>(.*?)</dc:creator>", opf, re.I | re.S)
                if mt:
                    title = html.unescape(re.sub(r"<[^>]+>", "", mt.group(1))).strip()
                if ma:
                    author = html.unescape(re.sub(r"<[^>]+>", "", ma.group(1))).strip()
        html_files = sorted(
            n for n in zf.namelist()
            if n.lower().endswith((".xhtml", ".html", ".htm"))
        )
        for hf in html_files:
            raw = zf.read(hf).decode("utf-8", errors="ignore")
            raw = re.sub(r"<(script|style)[^>]*>.*?</\1>", "", raw, flags=re.I | re.S)
            raw = re.sub(r"</?(p|div|br|h[1-6]|li)[^>]*>", "\n\n", raw, flags=re.I)
            plain = html.unescape(re.sub(r"<[^>]+>", "", raw))
            chunks.append(plain)
    return "\n\n".join(chunks), title, author


def mine_local_books(bucket: Dict[int, List[ExtractedQuote]]) -> int:
    if not BOOKS_DIR.exists():
        return 0
    count = 0
    for p in sorted(BOOKS_DIR.iterdir()):
        if p.suffix.lower() == ".txt":
            # Expect "Yazar - Kitap Adi.txt" or "Kitap Adi.txt"
            stem = p.stem
            if " - " in stem:
                author, title = [x.strip() for x in stem.split(" - ", 1)]
            else:
                title, author = stem, "Türk Edebiyatı"
            text = p.read_text(encoding="utf-8", errors="ignore")
        elif p.suffix.lower() == ".epub":
            text, title, author = read_epub_text(p)
        else:
            continue
        for q in extract_quotes_from_text(text, title=title, author=author, priority=4):
            bucket[q.minute_of_day].append(q)
            count += 1
    return count


# ---------------------------------------------------------------------------
# Source 2: Turkish Wikisource (tr.wikisource.org) public-domain Turkish classics
# ---------------------------------------------------------------------------

def _ws_get(params: dict) -> dict:
    params = dict(params, format="json")
    headers = {"User-Agent": "YazarSaatiHobbyProject/1.0 (ESP32 Turkish Literature Clock)"}
    r = requests.get(WIKISOURCE_API, params=params, headers=headers, timeout=20)
    r.raise_for_status()
    return r.json()


def _ws_fetch_pages_text(titles: List[str]) -> Dict[str, str]:
    """Fetch full rendered HTML text from Wikisource politely (avoiding Wikimedia 429)."""
    import time
    sess = requests.Session()
    sess.headers["User-Agent"] = "YazarSaati/1.0 (https://github.com/local; ESP32 Turkish hobby clock)"
    out: Dict[str, str] = {}
    for title in titles:
        for attempt in range(3):
            try:
                r = sess.get(WIKISOURCE_API, params={
                    "action": "parse",
                    "page": title,
                    "prop": "text",
                    "disableeditsection": "1",
                    "format": "json",
                }, timeout=20)
                if r.status_code == 429:
                    time.sleep(1.0 * (attempt + 1))
                    continue
                r.raise_for_status()
                raw_html = r.json().get("parse", {}).get("text", {}).get("*", "")
                if not raw_html:
                    break
                cleaned = re.sub(r"<(style|script|table)[^>]*>.*?</\1>", " ", raw_html, flags=re.I | re.S)
                cleaned = re.sub(r'<div[^>]+class="[^"]*(?:headertemplate|ws-noexport|footertemplate|navbox|license|sister)[^"]*"[^>]*>.*?</div>', " ", cleaned, flags=re.I | re.S)
                cleaned = re.sub(r"<sup[^>]*>.*?</sup>", "", cleaned, flags=re.I | re.S)
                cleaned = re.sub(r"</?(?:p|div|br|h[1-6]|li)[^>]*>", "\n\n", cleaned, flags=re.I)
                plain = html.unescape(re.sub(r"<[^>]+>", "", cleaned))
                plain = re.sub(r"[ \t]+", " ", plain)
                plain = re.sub(r"\n{3,}", "\n\n", plain).strip()
                if len(plain) > 200:
                    out[title] = plain
                break
            except Exception:
                time.sleep(0.4)
        time.sleep(0.06)
    return out


def mine_turkish_wikisource(bucket: Dict[int, List[ExtractedQuote]]) -> int:
    print("[1/3] Türkçe Vikikaynak'tan telifsiz Türk edebiyatı eserleri taranıyor...")
    works: List[Tuple[str, str, str]] = []  # (page_title, book_title, author)

    # 1) Ömer Seyfettin stories
    try:
        d = _ws_get({
            "action": "query",
            "list": "categorymembers",
            "cmtitle": "Kategori:Ömer Seyfettin hikayeleri",
            "cmlimit": "200",
        })
        for m in d.get("query", {}).get("categorymembers", []):
            t = m["title"]
            if not t.startswith("Kategori:"):
                clean_t = re.sub(r"\s*\([^)]+\)$", "", t)
                works.append((t, clean_t, "Ömer Seyfettin"))
    except Exception as e:
        print(f"  [warn] Ömer Seyfettin listesi alınamadı: {e}")

    # 2) Kuyucaklı Yusuf chapters (Sabahattin Ali)
    try:
        d = _ws_get({
            "action": "query",
            "list": "categorymembers",
            "cmtitle": "Kategori:Kuyucaklı Yusuf",
            "cmlimit": "100",
        })
        for m in d.get("query", {}).get("categorymembers", []):
            t = m["title"]
            if not t.startswith("Kategori:"):
                works.append((t, "Kuyucaklı Yusuf", "Sabahattin Ali"))
    except Exception as e:
        print(f"  [warn] Kuyucaklı Yusuf alınamadı: {e}")

    # 3) Named Turkish classics on tr.wikisource.org
    explicit_pages = [
        ("Kürk Mantolu Madonna", "Kürk Mantolu Madonna", "Sabahattin Ali"),
        ("Aşk-ı Memnu/Bölüm 1", "Aşk-ı Memnu", "Halit Ziya Uşaklıgil"),
        ("Aşk-ı Memnu/Bölüm 2", "Aşk-ı Memnu", "Halit Ziya Uşaklıgil"),
        ("Aşk-ı Memnu/Bölüm 3", "Aşk-ı Memnu", "Halit Ziya Uşaklıgil"),
        ("Birdenbire Sönen Kandilin Hikâyesi", "Birdenbire Sönen Kandilin Hikâyesi", "Hüseyin Rahmi Gürpınar"),
        ("Kesik Bıyık", "Kesik Bıyık", "Hüseyin Rahmi Gürpınar"),
    ]
    works.extend(explicit_pages)

    # Also search for subpages of Ahmet Metin ve Şirzad (Ahmet Mithat Efendi)
    try:
        d = _ws_get({
            "action": "query",
            "list": "categorymembers",
            "cmtitle": "Kategori:Ahmet Metin ve Şirzad",
            "cmlimit": "100",
        })
        for m in d.get("query", {}).get("categorymembers", []):
            t = m["title"]
            if not t.startswith("Kategori:"):
                works.append((t, "Ahmet Metin ve Şirzad", "Ahmet Mithat Efendi"))
    except Exception:
        pass

    page_meta = {p: (bt, au) for p, bt, au in works}
    texts = _ws_fetch_pages_text(list(page_meta.keys()))
    found = 0
    for p_title, txt in texts.items():
        bt, au = page_meta.get(p_title, (p_title, "Türk Edebiyatı"))
        for q in extract_quotes_from_text(txt, title=bt, author=au, priority=3):
            bucket[q.minute_of_day].append(q)
            found += 1

    covered = sum(1 for m in range(1440) if bucket[m])
    print(f"  -> Vikikaynak: {len(texts)} sayfa tarandı, {found} aday alıntı, {covered} benzersiz dakika.")
    return found


# ---------------------------------------------------------------------------
# Source 3: CC0-1.0 Turkish Books Corpus (crudfab/kitaplar-tr on HuggingFace)
# ---------------------------------------------------------------------------

def is_literary_book(title: str, subjects: str, bookshelves: str) -> Tuple[bool, int]:
    """Filter out dictionaries/manuals/Bibles and prioritize fiction/classics."""
    meta = f"{title} {subjects} {bookshelves}".lower()
    if any(bad in meta for bad in NON_LITERARY_KEYWORDS):
        return False, 0
    if any(good in meta for good in FICTION_KEYWORDS):
        return True, 2
    return True, 1


def _process_book_worker(args_tuple):
    raw_t, raw_a, raw_s, raw_sh, txt = args_tuple
    if not txt or len(txt) < 1500:
        return []
    ok, prio = is_literary_book(raw_t or "", raw_s or "", raw_sh or "")
    if not ok:
        return []
    author = clean_author_name(raw_a or "")
    tr_title = extract_turkish_title(txt, raw_t or "", author_clean=author)
    return list(extract_quotes_from_text(txt, title=tr_title, author=author, priority=prio))


def mine_hf_kitaplar_tr(
    bucket: Dict[int, List[ExtractedQuote]],
    max_shards: int = 6,
    target_minutes: int = 1425,
    max_per_minute_pool: int = 10,
) -> int:
    from concurrent.futures import ProcessPoolExecutor
    import pyarrow.parquet as pq

    CACHE_DIR.mkdir(parents=True, exist_ok=True)
    total_found = 0
    workers = max(2, min(8, (os.cpu_count() or 4)))

    with ProcessPoolExecutor(max_workers=workers) as pool:
      for shard_idx in range(max_shards):
        covered_exact = sum(1 for m in range(1440) if bucket[m])
        if covered_exact >= target_minutes and shard_idx >= 2:
            print(f"  -> Hedef dakika kapsamasına ulaşıldı ({covered_exact}/1440), tarama tamamlandı.", flush=True)
            break

        shard_name = f"train-{shard_idx:05d}-of-00021.parquet"
        local_path = CACHE_DIR / shard_name
        url = f"{HF_PARQUET_BASE}/{shard_name}"

        if not local_path.exists():
            print(f"[2/3] Türkçe kitap derlemi indiriliyor: {shard_name} (~230 MB)...", flush=True)
            with requests.get(url, stream=True, timeout=60) as r:
                r.raise_for_status()
                with open(local_path, "wb") as f:
                    for chunk in r.iter_content(chunk_size=1024 * 1024):
                        if chunk:
                            f.write(chunk)
        else:
            print(f"[2/3] Önbellekten okunuyor: {shard_name}...", flush=True)

        pf = pq.ParquetFile(local_path)
        books_scanned = 0
        shard_quotes = 0
        for rg in range(pf.num_row_groups):
            table = pf.read_row_group(rg, columns=["title", "authors", "subjects", "bookshelves", "text"])
            rows = list(zip(
                table["title"].to_pylist(),
                table["authors"].to_pylist(),
                table["subjects"].to_pylist(),
                table["bookshelves"].to_pylist(),
                table["text"].to_pylist(),
            ))
            books_scanned += len(rows)
            for quotes in pool.map(_process_book_worker, rows, chunksize=8):
                for q in quotes:
                    m_list = bucket[q.minute_of_day]
                    if len(m_list) < max_per_minute_pool:
                        m_list.append(q)
                        shard_quotes += 1
                    else:
                        min_i = min(range(len(m_list)), key=lambda idx: m_list[idx].score)
                        if q.score > m_list[min_i].score:
                            m_list[min_i] = q
                            shard_quotes += 1

        total_found += shard_quotes
        covered_now = sum(1 for m in range(1440) if bucket[m])
        print(f"  -> Shard {shard_idx}: {books_scanned} kitap ({workers} çekirdek), {shard_quotes} alıntı. Kapsanan dakika: {covered_now}/1440", flush=True)

        try:
            local_path.unlink()
        except OSError:
            pass

    return total_found


# ---------------------------------------------------------------------------
# Selection, Deduplication & Binary Index Generation
# ---------------------------------------------------------------------------

def sanitize_field(s: str, keep_left_space: bool = False, keep_right_space: bool = False) -> str:
    s = unicodedata.normalize("NFC", s)
    s = s.replace("\t", " ").replace("\r", " ").replace("\n", " ").replace("\u00ad", "")
    s = re.sub(r" {2,}", " ", s)
    if not keep_left_space:
        s = s.lstrip()
    if not keep_right_space:
        s = s.rstrip()
    return s


def finalize_and_write(
    bucket: Dict[int, List[ExtractedQuote]],
    max_quotes_per_minute: int = 3,
):
    DATA_DIR.mkdir(parents=True, exist_ok=True)
    tsv_path = DATA_DIR / "quotes.tsv"
    idx_path = DATA_DIR / "quotes.idx"
    report_path = ROOT_DIR / "tools" / "coverage_report.txt"

    # Build final curated quotes per minute (deduplicated by author/text)
    final_by_min: Dict[int, List[ExtractedQuote]] = {}
    used_texts_global = set()

    for m in range(1440):
        cands = sorted(bucket[m], key=lambda q: q.score, reverse=True)
        picked: List[ExtractedQuote] = []
        seen_authors = set()
        for q in cands:
            norm_key = tr_lower((q.before + q.time_phrase + q.after)[:90])
            # Prefer not repeating identical quote across AM & PM unless minute is empty
            if norm_key in used_texts_global and len(picked) > 0:
                continue
            if q.author in seen_authors and len(cands) > max_quotes_per_minute:
                continue
            picked.append(q)
            seen_authors.add(q.author)
            used_texts_global.add(norm_key)
            if len(picked) >= max_quotes_per_minute:
                break

        # If every candidate was already used in the opposite 12h half, still allow the top 1!
        if not picked and cands:
            picked.append(cands[0])

        final_by_min[m] = picked

    # Write quotes.tsv and exact byte offsets into quotes.idx
    # Index format: 1440 records of <IH H> = (uint32 offset, uint16 count, uint16 flags)
    # flags bit 0 = 1 if exact match, 0 if no direct quote (firmware falls back to nearest)
    index_records: List[Tuple[int, int, int]] = []
    total_quotes = 0
    exact_minutes = 0
    tr_orig_quotes = 0
    missing_minutes: List[str] = []

    with open(tsv_path, "wb") as f_tsv:
        for m in range(1440):
            qs = final_by_min[m]
            offset = f_tsv.tell()
            count = len(qs)
            if count > 0:
                exact_minutes += 1
                flags = 1
                for q in qs:
                    if q.priority >= 3:
                        tr_orig_quotes += 1
                    line = "\t".join([
                        q.hhmm,
                        sanitize_field(q.before, keep_right_space=True),
                        sanitize_field(q.time_phrase),
                        sanitize_field(q.after, keep_left_space=True),
                        sanitize_field(q.title),
                        sanitize_field(q.author),
                    ]) + "\n"
                    f_tsv.write(line.encode("utf-8"))
                    total_quotes += 1
            else:
                flags = 0
                missing_minutes.append(f"{m // 60:02d}:{m % 60:02d}")
            index_records.append((offset, count, flags))

    with open(idx_path, "wb") as f_idx:
        for offset, count, flags in index_records:
            f_idx.write(struct.pack("<IHH", offset, count, flags))

    tsv_kb = tsv_path.stat().st_size / 1024.0
    idx_kb = idx_path.stat().st_size / 1024.0

    # Build summary report
    samples = []
    for sample_m in [0, 7 * 60 + 15, 9 * 60 + 30, 12 * 60, 14 * 60 + 45, 17 * 60 + 20, 21 * 60 + 45, 23 * 60 + 55]:
        if final_by_min[sample_m]:
            q = final_by_min[sample_m][0]
            samples.append(f"  [{q.hhmm}] {q.before}**{q.time_phrase}**{q.after}  — {q.title}, {q.author}")

    report_lines = [
        "=== YAZAR SAATİ — TÜRKÇE ALINTI VERİTABANI RAPORU ===",
        f"Kapsanan benzersiz dakika : {exact_minutes} / 1440 ({exact_minutes / 14.4:.1f}%)",
        f"Toplam seçilen alıntı     : {total_quotes}",
        f"Özgün Türk edebiyatı payı : {tr_orig_quotes} alıntı",
        f"Eksik dakika sayısı       : {len(missing_minutes)} (cihaz en yakın önceki alıntıyı gösterir)",
        f"quotes.tsv boyutu         : {tsv_kb:.1f} KB",
        f"quotes.idx boyutu         : {idx_kb:.1f} KB",
        "",
        "Örnek Alıntılar:",
        *samples,
        "",
    ]
    if missing_minutes:
        report_lines.append(f"Eksik dakikalar (ilk 40): {', '.join(missing_minutes[:40])}")

    report_text = "\n".join(report_lines) + "\n"
    report_path.write_text(report_text, encoding="utf-8")
    print("\n" + report_text)


def main():
    parser = argparse.ArgumentParser(description="Yazar Saati Türkçe kitap alıntı veritabanı oluşturucu")
    parser.add_argument("--shards", type=int, default=4, help="HuggingFace crudfab/kitaplar-tr shard sayısı (varsayılan: 4)")
    parser.add_argument("--max-per-minute", type=int, default=3, help="Dakika başına en fazla alıntı sayısı")
    parser.add_argument("--skip-hf", action="store_true", help="Sadece yerel kitaplar + Vikikaynak kullan")
    args = parser.parse_args()

    bucket: Dict[int, List[ExtractedQuote]] = defaultdict(list)

    local_n = mine_local_books(bucket)
    if local_n:
        print(f"[0/3] Yerel ./books klasöründen {local_n} aday alıntı çıkarıldı.")

    mine_turkish_wikisource(bucket)

    if not args.skip_hf:
        mine_hf_kitaplar_tr(bucket, max_shards=args.shards)

    print("[3/3] Veritabanı derleniyor ve ikili indeks oluşturuluyor...")
    finalize_and_write(bucket, max_quotes_per_minute=args.max_per_minute)


if __name__ == "__main__":
    main()
