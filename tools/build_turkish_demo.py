#!/usr/bin/env python3
"""
Yazar Saati — Saf Türk Yazarlar Demo Veritabanı Oluşturucu (data/demo_tr.tsv)

Kaynaklar (%100 gerçek Türkçe metinler — uydurma alıntı yok):
  1. ./books/ içindeki kullanıcının kendi Türkçe kitapları (.epub / .txt)
  2. Türkçe Vikikaynak (tr.wikisource.org): Sabahattin Ali, Ömer Seyfettin,
     Halit Ziya Uşaklıgil, Hüseyin Rahmi Gürpınar, Ahmet Mithat Efendi vb.
  3. Türkçe Vikisöz (tr.wikiquote.org): Ahmet Hamdi Tanpınar, Oğuz Atay,
     Yusuf Atılgan, Sait Faik Abasıyanık, Yaşar Kemal, Peyami Safa,
     Reşat Nuri Güntekin, Orhan Kemal, Orhan Pamuk, Tezer Özlü vb.
"""

import html
import re
import sys
import time
import unicodedata
from pathlib import Path
from typing import Dict, List, Tuple

import requests

sys.path.insert(0, str(Path(__file__).resolve().parent))
from turkish_time_extractor import (
    ExtractedQuote,
    HOUR_BASE,
    extract_excerpt,
    extract_quotes_from_text,
    resolve_hours_24,
    score_quote,
    tr_lower,
)
from polish_quotes import polish_spacing

ROOT = Path(__file__).resolve().parent.parent
DATA_DIR = ROOT / "data"
DEMO_OUT = DATA_DIR / "demo_tr.tsv"

WS_API = "https://tr.wikisource.org/w/api.php"
WQ_API = "https://tr.wikiquote.org/w/api.php"

# Extra natural Turkish literary clock expressions WITHOUT the word "saat":
# e.g., "sabahın beşinde", "gecenin ikisinde", "akşam sekizde", "sabah altıda"
_H_LOC = {
    "birde": 1, "birden": 1, "bire": 1, "biri": 1, "1'de": 1, "1’de": 1,
    "ikide": 2, "ikiden": 2, "ikiye": 2, "ikiyi": 2, "2'de": 2, "2’de": 2,
    "üçte": 3, "üçten": 3, "üçe": 3, "üçü": 3, "3'te": 3, "3’te": 3,
    "dörtte": 4, "dörtten": 4, "dörde": 4, "dördü": 4, "4'te": 4, "4’te": 4,
    "beşte": 5, "beşten": 5, "beşe": 5, "beşi": 5, "5'te": 5, "5’te": 5,
    "altıda": 6, "altıdan": 6, "altıya": 6, "altıyı": 6, "6'da": 6, "6’da": 6,
    "yedide": 7, "yediden": 7, "yediye": 7, "yediyi": 7, "7'de": 7, "7’de": 7,
    "sekizde": 8, "sekizden": 8, "sekize": 8, "sekizi": 8, "8'de": 8, "8’de": 8,
    "dokuzda": 9, "dokuzdan": 9, "dokuza": 9, "dokuzu": 9, "9'da": 9, "9’da": 9,
    "onda": 10, "ondan": 10, "ona": 10, "onu": 10, "10'da": 10, "10’da": 10,
    "on birde": 11, "on birden": 11, "on bire": 11, "on biri": 11, "11'de": 11, "11’de": 11,
    "on ikide": 12, "on ikiden": 12, "on ikiye": 12, "on ikiyi": 12, "12'de": 12, "12’de": 12,
}
_H_LOC_PAT = "|".join(re.escape(k) for k in sorted(_H_LOC.keys(), key=len, reverse=True))

# "sabahın beşinde" / "gecenin ikisinde" / "akşamın yedisinde"
_H_GEN = {
    "birinde": 1, "ikisinde": 2, "üçünde": 3, "dördünde": 4, "beşinde": 5,
    "altısında": 6, "yedisinde": 7, "sekizinde": 8, "dokuzunda": 9,
    "onunda": 10, "on birinde": 11, "on ikisinde": 12,
}
_H_GEN_PAT = "|".join(re.escape(k) for k in sorted(_H_GEN.keys(), key=len, reverse=True))

RE_TR_LITERARY_TOD = re.compile(
    rf"(?P<tod>sabah|sabahleyin|akşam|akşamleyin|gece|öğlen|öğle|öğleden\s+sonra)\s+"
    rf"(?P<h>{_H_LOC_PAT})"
    rf"(?!\s*(?:saat|gün|yıl|ay|hafta|dakika|kişi|lira|buçuk|çeyrek|geçe|kala))",
    re.IGNORECASE,
)

RE_TR_LITERARY_GEN = re.compile(
    rf"(?P<tod>sabahın|gecenin|akşamın)\s+(?:saat\s+)?(?P<h>{_H_GEN_PAT})",
    re.IGNORECASE,
)


def extract_turkish_extra(text: str, title: str, author: str) -> List[ExtractedQuote]:
    """Run core extractor PLUS Turkish-idiomatic time-of-day expressions."""
    out = list(extract_quotes_from_text(text, title=title, author=author, priority=4))
    text = unicodedata.normalize("NFC", text).replace("\u00ad", "").replace("\u200b", "")
    paragraphs = re.split(r"\n\s*\n", text)

    for para in paragraphs:
        para = para.strip()
        if len(para) < 30 or len(para) > 3500:
            continue

        for rx, lookup in ((RE_TR_LITERARY_GEN, _H_GEN), (RE_TR_LITERARY_TOD, _H_LOC)):
            for m in rx.finditer(para):
                if m.end() < len(para) and para[m.end()].isalpha():
                    continue
                h_tok = tr_lower(m.group("h"))
                h12 = lookup.get(h_tok)
                if not h12:
                    continue
                # Guard "akşam ona" / "gece biri" pronouns
                if h_tok in ("ona", "onu", "ondan", "biri", "bire", "birden"):
                    continue
                ex = extract_excerpt(para, m.start(), m.end())
                if not ex:
                    continue
                before, matched, after = ex
                full_ex = before + matched + after
                cands = resolve_hours_24(h12, 0, full_ex, explicit_24h=False)
                for h24, amb in cands:
                    if amb:
                        continue  # Already has explicit sabah/akşam/gece
                    mod = h24 * 60
                    out.append(ExtractedQuote(
                        minute_of_day=mod,
                        hhmm=f"{h24:02d}:00",
                        before=before,
                        time_phrase=matched,
                        after=after,
                        title=title,
                        author=author,
                        priority=4,
                        score=score_quote(before, matched, after, 4, False),
                        ambiguous_ampm=False,
                    ))
    return out


def fetch_parse_html(sess: requests.Session, api: str, page_title: str) -> str:
    for attempt in range(3):
        try:
            r = sess.get(api, params={
                "action": "parse",
                "page": page_title,
                "prop": "text",
                "disableeditsection": "1",
                "format": "json",
            }, timeout=20)
            if r.status_code == 429:
                time.sleep(1.2 * (attempt + 1))
                continue
            if r.status_code != 200:
                return ""
            raw = r.json().get("parse", {}).get("text", {}).get("*", "")
            if not raw:
                return ""
            cleaned = re.sub(r"<(style|script|table)[^>]*>.*?</\1>", " ", raw, flags=re.I | re.S)
            cleaned = re.sub(r'<div[^>]+class="[^"]*(?:headertemplate|ws-noexport|footertemplate|navbox|license|sister|toc)[^"]*"[^>]*>.*?</div>', " ", cleaned, flags=re.I | re.S)
            cleaned = re.sub(r"<sup[^>]*>.*?</sup>", "", cleaned, flags=re.I | re.S)
            cleaned = re.sub(r"</?(?:p|div|br|h[1-6]|li|dd|dt)[^>]*>", "\n\n", cleaned, flags=re.I)
            plain = html.unescape(re.sub(r"<[^>]+>", "", cleaned))
            plain = re.sub(r"[ \t]+", " ", plain)
            plain = re.sub(r"\n{3,}", "\n\n", plain).strip()
            return plain
        except Exception:
            time.sleep(0.5)
    return ""


def mine_wikisource_turkish(sess: requests.Session) -> List[ExtractedQuote]:
    print("[1/2] Türkçe Vikikaynak eserleri taranıyor...", flush=True)
    works: List[Tuple[str, str, str]] = []

    # Ömer Seyfettin stories
    r = sess.get(WS_API, params={
        "action": "query", "list": "categorymembers",
        "cmtitle": "Kategori:Ömer Seyfettin hikayeleri", "cmlimit": "200", "format": "json"
    }, timeout=20)
    for m in r.json().get("query", {}).get("categorymembers", []):
        t = m["title"]
        if not t.startswith("Kategori:"):
            works.append((t, re.sub(r"\s*\([^)]+\)$", "", t), "Ömer Seyfettin"))

    # Kuyucaklı Yusuf chapters
    r2 = sess.get(WS_API, params={
        "action": "query", "list": "categorymembers",
        "cmtitle": "Kategori:Kuyucaklı Yusuf", "cmlimit": "100", "format": "json"
    }, timeout=20)
    for m in r2.json().get("query", {}).get("categorymembers", []):
        t = m["title"]
        if not t.startswith("Kategori:"):
            works.append((t, "Kuyucaklı Yusuf", "Sabahattin Ali"))

    # Named Turkish classics
    works.extend([
        ("Kürk Mantolu Madonna", "Kürk Mantolu Madonna", "Sabahattin Ali"),
        ("Birdenbire Sönen Kandilin Hikayesi", "Birdenbire Sönen Kandilin Hikâyesi", "Sabahattin Ali"),
        ("Aşk-ı Memnu/Bölüm 1", "Aşk-ı Memnu", "Halit Ziya Uşaklıgil"),
        ("Aşk-ı Memnu/Bölüm 2", "Aşk-ı Memnu", "Halit Ziya Uşaklıgil"),
        ("Aşk-ı Memnu/Bölüm 3", "Aşk-ı Memnu", "Halit Ziya Uşaklıgil"),
        ("Kesik Bıyık", "Kesik Bıyık", "Hüseyin Rahmi Gürpınar"),
        ("Tuğra", "Tuğra", "Hüseyin Rahmi Gürpınar"),
        ("Yazısız Mektup", "Yazısız Mektup", "Ömer Seyfettin"),
    ])

    all_q: List[ExtractedQuote] = []
    scanned = 0
    for page_t, book_t, author in works:
        txt = fetch_parse_html(sess, WS_API, page_t)
        if len(txt) > 200:
            scanned += 1
            all_q.extend(extract_turkish_extra(txt, book_t, author))
        time.sleep(0.08)

    print(f"  -> Vikikaynak: {scanned} sayfa, {len(all_q)} aday Türk yazar alıntısı.", flush=True)
    return all_q


def mine_wikiquote_turkish(sess: requests.Session) -> List[ExtractedQuote]:
    print("[2/2] Türkçe Vikisöz Türk yazar sayfaları taranıyor...", flush=True)
    pages: List[Tuple[str, str, str]] = [
        ("Saatleri Ayarlama Enstitüsü", "Saatleri Ayarlama Enstitüsü", "Ahmet Hamdi Tanpınar"),
        ("Huzur", "Huzur", "Ahmet Hamdi Tanpınar"),
        ("Ahmet Hamdi Tanpınar", "Eserlerinden Seçmeler", "Ahmet Hamdi Tanpınar"),
        ("Tutunamayanlar", "Tutunamayanlar", "Oğuz Atay"),
        ("Oğuz Atay", "Eserlerinden Seçmeler", "Oğuz Atay"),
        ("Aylak Adam", "Aylak Adam", "Yusuf Atılgan"),
        ("Anayurt Oteli", "Anayurt Oteli", "Yusuf Atılgan"),
        ("Yusuf Atılgan", "Eserlerinden Seçmeler", "Yusuf Atılgan"),
        ("Kürk Mantolu Madonna", "Kürk Mantolu Madonna", "Sabahattin Ali"),
        ("Kuyucaklı Yusuf", "Kuyucaklı Yusuf", "Sabahattin Ali"),
        ("Sabahattin Ali", "Eserlerinden Seçmeler", "Sabahattin Ali"),
        ("Sait Faik Abasıyanık", "Eserlerinden Seçmeler", "Sait Faik Abasıyanık"),
        ("İnce Memed", "İnce Memed", "Yaşar Kemal"),
        ("Yaşar Kemal", "Eserlerinden Seçmeler", "Yaşar Kemal"),
        ("Peyami Safa", "Eserlerinden Seçmeler", "Peyami Safa"),
        ("Reşat Nuri Güntekin", "Eserlerinden Seçmeler", "Reşat Nuri Güntekin"),
        ("Orhan Kemal", "Eserlerinden Seçmeler", "Orhan Kemal"),
        ("Orhan Pamuk", "Eserlerinden Seçmeler", "Orhan Pamuk"),
        ("Puslu Kıtalar Atlası", "Puslu Kıtalar Atlası", "İhsan Oktay Anar"),
        ("Tezer Özlü", "Eserlerinden Seçmeler", "Tezer Özlü"),
        ("Hakan Günday", "Eserlerinden Seçmeler", "Hakan Günday"),
        ("Attilâ İlhan", "Eserlerinden Seçmeler", "Attilâ İlhan"),
        ("Cemal Süreya", "Eserlerinden Seçmeler", "Cemal Süreya"),
        ("Turgut Uyar", "Eserlerinden Seçmeler", "Turgut Uyar"),
        ("Orhan Veli Kanık", "Eserlerinden Seçmeler", "Orhan Veli Kanık"),
        ("Halit Ziya Uşaklıgil", "Eserlerinden Seçmeler", "Halit Ziya Uşaklıgil"),
    ]

    all_q: List[ExtractedQuote] = []
    scanned = 0
    for page_t, book_t, author in pages:
        txt = fetch_parse_html(sess, WQ_API, page_t)
        if len(txt) > 150:
            scanned += 1
            all_q.extend(extract_turkish_extra(txt, book_t, author))
        time.sleep(0.1)

    print(f"  -> Vikisöz: {scanned} sayfa, {len(all_q)} aday Türk yazar alıntısı.", flush=True)
    return all_q


def main():
    sess = requests.Session()
    sess.headers["User-Agent"] = "YazarSaati/1.0 (https://github.com/local; ESP32 Turkish hobby clock)"

    cands: List[ExtractedQuote] = []
    cands.extend(mine_wikisource_turkish(sess))
    cands.extend(mine_wikiquote_turkish(sess))

    # Deduplicate strictly by normalized quote text (keep single best AM/PM slot, NEVER duplicate!)
    # Prefer unambiguous AM/PM matches first, then higher score
    cands.sort(key=lambda q: (not q.ambiguous_ampm, q.score), reverse=True)

    selected: List[ExtractedQuote] = []
    seen_texts = set()
    for q in cands:
        before, time_p, after = polish_spacing(q.before, q.time_phrase, q.after)
        full = (before + time_p + after).strip()
        # Reject OCR typos or fragment glitches
        if len(full) < 28 or len(full) > 200:
            continue
        # Fix common Wikisource OCR glitch "mıvdı" -> "mıydı"
        before = before.replace("mıvdı", "mıydı")
        after = after.replace("mıvdı", "mıydı")
        key = tr_lower(re.sub(r"\W+", "", full)[:75])
        if key in seen_texts:
            continue
        # Reject Wiki editorial boilerplate
        if any(w in tr_lower(full) for w in ("vikisöz", "vikikaynak", "vikipedi", "kaynakça", "baskı", "yayınları", "sayfa")):
            continue
        seen_texts.add(key)
        q.before, q.time_phrase, q.after = before, time_p, after
        selected.append(q)

    # Sort chronologically by time of day (00:00 -> 23:59)
    selected.sort(key=lambda q: (q.minute_of_day, -q.score))

    DATA_DIR.mkdir(parents=True, exist_ok=True)
    with open(DEMO_OUT, "wb") as f:
        for q in selected:
            line = f"{q.hhmm}\t{q.before}\t{q.time_phrase}\t{q.after}\t{q.title}\t{q.author}\n"
            f.write(line.encode("utf-8"))

    print(f"\n=== SAF TÜRK YAZARLAR DEMO LİSTESİ: {len(selected)} ALINTI ===")
    for i, q in enumerate(selected, 1):
        print(f"  {i:2d}. [{q.hhmm}] {q.before}**{q.time_phrase}**{q.after} — {q.title}, {q.author}")


if __name__ == "__main__":
    main()
