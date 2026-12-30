#!/usr/bin/env python3
"""
Türkçe Edebiyat Zaman İfadesi Çıkarıcı (Turkish Literary Time-Quote Extractor)
Gerçek Türkçe kitap metinlerinden (EPUB, TXT, Vikikaynak, derlemler) dakika bazlı
saat ifadelerini (00:00–23:59) tespit eder ve Yazar Saati formatında çıkarır.
"""

import re
import unicodedata
from dataclasses import dataclass
from typing import Iterator, List, Optional, Tuple


@dataclass
class ExtractedQuote:
    minute_of_day: int        # 0..1439
    hhmm: str                 # "HH:MM"
    before: str               # Text before highlighted time phrase
    time_phrase: str          # Exact time phrase to bold
    after: str                # Text after highlighted time phrase
    title: str                # Book title
    author: str               # Author name
    priority: int             # Higher = better (original TR > classic > fallback)
    score: float              # Quality score (conciseness, context clarity, punctuation)
    ambiguous_ampm: bool      # True if 12-hour time without explicit AM/PM context


# ---------------------------------------------------------------------------
# Turkish number tables (hours 1..12, minutes 1..59)
# ---------------------------------------------------------------------------

HOUR_BASE = {
    "bir": 1, "iki": 2, "üç": 3, "dört": 4, "beş": 5, "altı": 6,
    "yedi": 7, "sekiz": 8, "dokuz": 9, "on": 10, "on bir": 11, "on iki": 12,
    "onbir": 11, "oniki": 12,
}

# Accusative forms for "geçe / geçiyor" (saat üçü beş geçe)
HOUR_ACC = {
    "biri": 1, "bir'i": 1, "1'i": 1, "1’i": 1, "1i": 1,
    "ikiyi": 2, "iki'yi": 2, "2'yi": 2, "2’yi": 2, "2yi": 2,
    "üçü": 3, "üç'ü": 3, "3'ü": 3, "3’ü": 3, "3ü": 3,
    "dördü": 4, "dört'ü": 4, "4'ü": 4, "4’ü": 4, "4ü": 4,
    "beşi": 5, "beş'i": 5, "5'i": 5, "5’i": 5, "5i": 5,
    "altıyı": 6, "altı'yı": 6, "6'yı": 6, "6’yı": 6, "6yı": 6,
    "yediyi": 7, "yedi'yi": 7, "7'yi": 7, "7’yi": 7, "7yi": 7,
    "sekizi": 8, "sekiz'i": 8, "8'i": 8, "8’i": 8, "8i": 8,
    "dokuzu": 9, "dokuz'u": 9, "9'u": 9, "9’u": 9, "9u": 9,
    "onu": 10, "on'u": 10, "10'u": 10, "10’u": 10, "10u": 10,
    "on biri": 11, "onbiri": 11, "11'i": 11, "11’i": 11, "11i": 11,
    "on ikiyi": 12, "onikiyi": 12, "12'yi": 12, "12’yi": 12, "12yi": 12,
    "gece yarısını": 0,
    "öğleyi": 12,
    "öğleni": 12,
}

# Dative forms for "kala / var" (saat beşe on kala)
HOUR_DAT = {
    "bire": 1, "bir'e": 1, "1'e": 1, "1’e": 1, "1e": 1,
    "ikiye": 2, "iki'ye": 2, "2'ye": 2, "2’ye": 2, "2ye": 2,
    "üçe": 3, "üç'e": 3, "3'e": 3, "3’e": 3, "3e": 3,
    "dörde": 4, "dört'e": 4, "4'e": 4, "4’e": 4, "4e": 4,
    "beşe": 5, "beş'e": 5, "5'e": 5, "5’e": 5, "5e": 5,
    "altıya": 6, "altı'ya": 6, "6'ya": 6, "6’ya": 6, "6ya": 6,
    "yediye": 7, "yedi'ye": 7, "7'ye": 7, "7’ye": 7, "7ye": 7,
    "sekize": 8, "sekiz'e": 8, "8'e": 8, "8’e": 8, "8e": 8,
    "dokuza": 9, "dokuz'a": 9, "9'a": 9, "9’a": 9, "9a": 9,
    "ona": 10, "on'a": 10, "10'a": 10, "10’a": 10, "10a": 10,
    "on bire": 11, "onbire": 11, "11'e": 11, "11’e": 11, "11e": 11,
    "on ikiye": 12, "onikiye": 12, "12'ye": 12, "12’ye": 12, "12ye": 12,
    "gece yarısına": 0,
    "öğleye": 12,
    "öğlene": 12,
}

# Ablative forms for "[H]'den [M] dakika sonra / önce" (e.g., "saat üçten yedi dakika sonra")
HOUR_ABL = {
    "birden": 1, "1'den": 1, "1’den": 1,
    "ikiden": 2, "2'den": 2, "2’den": 2,
    "üçten": 3, "3'ten": 3, "3’ten": 3,
    "dörtten": 4, "4'ten": 4, "4’ten": 4,
    "beşten": 5, "5'ten": 5, "5’ten": 5,
    "altıdan": 6, "6'dan": 6, "6’dan": 6,
    "yediden": 7, "7'den": 7, "7’den": 7,
    "sekizden": 8, "8'den": 8, "8’den": 8,
    "dokuzdan": 9, "9'dan": 9, "9’dan": 9,
    "ondan": 10, "10'dan": 10, "10’dan": 10,
    "on birden": 11, "11'den": 11, "11’den": 11,
    "on ikiden": 12, "12'den": 12, "12’den": 12,
    "gece yarısından": 0,
    "öğleden": 12,
    "öğlenden": 12,
}

# Build Turkish minute words 1..59
_ONES = {
    1: "bir", 2: "iki", 3: "üç", 4: "dört", 5: "beş",
    6: "altı", 7: "yedi", 8: "sekiz", 9: "dokuz",
}
_TENS = {
    10: "on", 20: "yirmi", 30: "otuz", 40: "kırk", 50: "elli",
}

MINUTE_WORDS = {"çeyrek": 15}
for k, v in _ONES.items():
    MINUTE_WORDS[v] = k
for tk, tv in _TENS.items():
    MINUTE_WORDS[tv] = tk
    for ok, ov in _ONES.items():
        MINUTE_WORDS[f"{tv} {ov}"] = tk + ok
        MINUTE_WORDS[f"{tv}{ov}"] = tk + ok
for m in range(1, 60):
    MINUTE_WORDS[str(m)] = m
    if m < 10:
        MINUTE_WORDS[f"0{m}"] = m


def tr_lower(s: str) -> str:
    """Proper Turkish case-folding."""
    return s.replace("İ", "i").replace("I", "ı").lower()


def _sorted_alt(keys) -> str:
    return "|".join(re.escape(k) for k in sorted(keys, key=len, reverse=True))


_HOUR_ACC_PAT = _sorted_alt(HOUR_ACC.keys())
_HOUR_DAT_PAT = _sorted_alt(HOUR_DAT.keys())
_HOUR_ABL_PAT = _sorted_alt(HOUR_ABL.keys())
_HOUR_BASE_PAT = _sorted_alt(list(HOUR_BASE.keys()) + [str(i) for i in range(1, 24)] + ["00", "01", "02", "03", "04", "05", "06", "07", "08", "09"])
_MIN_PAT = _sorted_alt(MINUTE_WORDS.keys())
_MIN_SPOKEN_PAT = _sorted_alt([k for k, v in MINUTE_WORDS.items() if k != "çeyrek" and not k.isdigit()])

# Regex 1: Digital HH:MM or HH.MM with a nearby clock cue (avoid Bible verses/chapters)
RE_DIGITAL = re.compile(
    r"(?<!\d)(?P<prefix>(?:saat|saati|saatler|saatte)\s+)?"
    r"(?P<h>[01]?\d|2[0-3])[:\.](?P<m>[0-5]\d)"
    r"(?P<sfx>(?:['’](?:te|ta|de|da|ten|tan|den|dan|e|a|ye|ya|i|ı|u|ü|yi|yı|yu|yü))?)"
    r"(?!\d)",
    re.IGNORECASE,
)

# Regex 2: "saat üçü yirmi beş geçiyordu" / "dördü çeyrek geçe" / "10'u 7 dakika geçe"
RE_PAST = re.compile(
    rf"(?P<prefix>(?:saat|saati|saatler)\s+)?"
    rf"(?P<h>{_HOUR_ACC_PAT})\s+"
    rf"(?P<m>{_MIN_PAT})\s+"
    rf"(?:dakika\s+)?"
    rf"(?P<verb>geçe|geçiyor(?:du|muş)?|geçmişti|geçerken|geçiyormuş)",
    re.IGNORECASE,
)

# Regex 3: "saat beşe on kala" / "yediye çeyrek vardı" / "gece yarısına üç dakika kala"
RE_TO = re.compile(
    rf"(?P<prefix>(?:saat|saati|saatler)\s+)?"
    rf"(?P<h>{_HOUR_DAT_PAT})\s+"
    rf"(?P<m>{_MIN_PAT})\s+"
    rf"(?:dakika\s+)?"
    rf"(?P<verb>kala|var(?:dı|mış)?|kalmıştı|kaldı|kalırken)",
    re.IGNORECASE,
)

# Regex 4: "saat üç buçuk" / "yedi buçukta" / "saat 9 buçuk" (NOT "bir buçuk saat" duration!)
RE_HALF = re.compile(
    rf"(?P<prefix>(?:saat|saati|saatler)\s+)?"
    rf"(?P<h>{_sorted_alt(list(HOUR_BASE.keys()) + [str(i) for i in range(1, 13)])})\s+"
    rf"(?P<half>buçuk(?:ta|tan|tu|tur|a|u|la|lar)?|buçuğa|buçuğu|buçuğunda)"
    rf"(?!\s*(?:saat|gün|yıl|ay|hafta|dakika|saniye|metre|kilometre|lira|kilo|ton|kat))",
    re.IGNORECASE,
)

# Regex 5: "saat yarım" / "saat yarımda"
RE_YARIM = re.compile(
    r"(?P<prefix>(?:saat|saati)\s+)(?P<half>yarım(?:da|dan|a|ı|dı|dır)?)(?!\s*(?:saat|gün|dakika))",
    re.IGNORECASE,
)

# Regex 6: Exact whole hour "saat tam üçte", "saat sekiz", "saat 11'de"
# Negative lookbehind-style guard handled in code so "yarım saat ona / bir saat bir şey" never matches
RE_WHOLE = re.compile(
    rf"(?P<prefix>(?:saat|saati|saatler)\s+(?:tam\s+)?)"
    rf"(?P<h>{_HOUR_BASE_PAT})"
    rf"(?P<sfx>(?:['’]?(?:ten|tan|den|dan|te|ta|de|da|ye|ya|e|a|yi|yı|yu|yü|i|ı|u|ü|ydi|ydı|ydu|ydü|di|dı|du|dü|ti|tı|tu|tü|miş|mış|muş|müş))?)"
    rf"(?!\s*(?:buçuk|buçuğ|çeyrek|dakika|geçe|geçiyor|geçmiş|geçti|kala|var|kalmış|kaldı|saat|gün|yıl|ay|hafta|metre|kilometre|lira|kuruş|kilo|kişi|yüz|bin|milyon|şey|kere|defa|kez|tane|kadar|süre|boyunca|\d))",
    re.IGNORECASE,
)

# Regex 7: "gece yarısı" (00:00) and "tam öğle" (12:00)
RE_MIDNIGHT_NOON = re.compile(
    r"(?P<expr>(?:tam\s+)?gece\s+yarısı(?:ndan|nda|nın|na|nı|ydı|dır)?|tam\s+öğle(?:n|nden|nde|ye|yi|vakti)?|öğle\s+vakti(?:nde|nden)?)",
    re.IGNORECASE,
)

# Regex 8: "[saat] üçten yedi dakika sonra" / "gece yarısından dört dakika önce"
RE_REL_MIN = re.compile(
    rf"(?P<prefix>(?:saat|saati)\s+)?"
    rf"(?P<h>{_HOUR_ABL_PAT})\s+"
    rf"(?P<m>{_MIN_PAT})\s+dakika\s+"
    rf"(?P<dir>sonra|önce)",
    re.IGNORECASE,
)

# Regex 9: Direct spoken Turkish "saat dokuz yirmi yedi", "saat altı kırk iki", "saat yedi sıfır beş"
RE_SPOKEN_HM = re.compile(
    rf"(?P<prefix>(?:saat|saati|saatler)\s+)"
    rf"(?P<h>{_sorted_alt(list(HOUR_BASE.keys()))})\s+"
    rf"(?:sıfır\s+)?(?P<m>{_MIN_SPOKEN_PAT})"
    rf"(?P<sfx>(?:['’]?(?:te|ta|de|da|ten|tan|den|dan|e|a|ye|ya|i|ı|u|ü|ti|tı|di|dı))?)"
    rf"(?!\s*(?:geçe|geçiyor|geçmiş|kala|var|kalmış|kaldı|saat|dakika|gün|yıl|ay|kişi|lira|kuruş|metre|yüz|bin))",
    re.IGNORECASE,
)

# Clock cues required when digital HH:MM has no "saat" prefix
RE_CLOCK_CUE = re.compile(
    r"\b(saat|saati|saatler|saatte|dakika|sabah|akşam|gece|öğle|öğlen|şafak|"
    r"tren|vapur|otobüs|uçak|zil|çan|çaldı|vurdu|gösteriyor|gösterdi|kalkacak|"
    r"buluş|randevu|uyandı|yattı|geldi|gitti|sularında|sıralarında|vakti|tam)\b",
    re.IGNORECASE,
)

# Fast pre-filter: skip 98% of paragraphs that cannot possibly contain a clock time
RE_FAST_PREFILTER = re.compile(
    r"(?:saat|geçe|geçiyor|geçmiş|kala|buçuk|buçuğ|çeyrek|yarısı|yarım|öğle|dakika|:\d\d)",
    re.IGNORECASE,
)

# Disqualifiers for false positives (Bible refs, coordinates, ratios, measurements)
RE_BAD_CONTEXT = re.compile(
    r"\b(bölüm|fasıl|sayfa|madde|fıkra|ayet|incil|matta|markos|luka|yuhanna|"
    r"tekvin|mezmir|mezmur|kitap|cilt|şekil|tablo|figür|oran|ölçek|derece|"
    r"enlem|boylam|km|kilometre|santim|milimetre|gram|litre|http|www|isbn|gutenberg)\b",
    re.IGNORECASE,
)

# Context clues for AM vs PM disambiguation
RE_MORNING = re.compile(
    r"\b(sabah|sabahın|sabaha|sabahları|sabahleyin|şafak|fecir|gün\s+doğ|"
    r"tan\s+yeri|kahvaltı|öğleden\s+önce|kuşluk|güneş\s+doğ|seher)\b",
    re.IGNORECASE,
)
RE_AFTERNOON = re.compile(
    r"\b(öğleden\s+sonra|ikindi|öğle\s+yemeğ|öğle\s+üzeri|öğleden)\b",
    re.IGNORECASE,
)
RE_EVENING = re.compile(
    r"\b(akşam|akşamın|akşama|akşamleyin|akşamüstü|akşamüzeri|alacakaranlık|"
    r"güneş\s+bat|akşam\s+yemeğ|gurup)\b",
    re.IGNORECASE,
)
RE_NIGHT = re.compile(
    r"\b(gece|gecenin|geceleyin|gece\s+yarıs|karanlık|yıldız|mehtap|uyku|yatak)\b",
    re.IGNORECASE,
)
RE_NOON = re.compile(r"\b(öğle|öğlen|öğleyin)\b", re.IGNORECASE)


def parse_hour_token(tok: str) -> Optional[int]:
    t = tr_lower(tok.strip())
    if t in HOUR_BASE:
        return HOUR_BASE[t]
    if t.isdigit():
        val = int(t)
        if 0 <= val <= 23:
            return val
    return None


def resolve_hours_24(hour12: int, minute: int, context: str, explicit_24h: bool = False) -> List[Tuple[int, bool]]:
    """
    Resolve a 12-hour (or 24-hour) hour into candidate 24-hour values.
    Returns list of (hour_24, is_ambiguous).
    """
    if explicit_24h or hour12 >= 13 or hour12 == 0:
        return [(hour12 % 24, False)]

    ctx = tr_lower(context)
    has_morning = bool(RE_MORNING.search(ctx))
    has_afternoon = bool(RE_AFTERNOON.search(ctx))
    has_evening = bool(RE_EVENING.search(ctx))
    has_night = bool(RE_NIGHT.search(ctx))
    has_noon = bool(RE_NOON.search(ctx))

    # Specific Turkish time-of-day conventions:
    if hour12 == 12:
        if has_night or "gece" in ctx:
            return [(0, False)]
        if has_noon or has_morning or has_afternoon:
            return [(12, False)]
        return [(12, True), (0, True)]

    if has_morning and not (has_evening or has_afternoon):
        return [(hour12 % 12, False)]

    if has_afternoon and not has_morning:
        if 1 <= hour12 <= 7:
            return [(hour12 + 12, False)]
        return [(hour12, True)]

    if has_evening and not has_morning:
        if 4 <= hour12 <= 11:
            return [(hour12 + 12, False)]
        if 1 <= hour12 <= 3:
            return [(hour12 + 12, True)]

    if has_night and not has_morning:
        # In Turkish: "gece saat bir/iki/üç/dört/beş" = 01:00..05:00 AM!
        # "gece saat sekiz/dokuz/on/on bir" = 20:00..23:00 PM!
        if 1 <= hour12 <= 5:
            return [(hour12, False)]
        if 7 <= hour12 <= 11:
            return [(hour12 + 12, False)]
        return [(hour12 + 12, True), (hour12, True)]

    # Ambiguous 12-hour mention: offer both AM and PM as ambiguous candidates
    return [(hour12, True), (hour12 + 12, True)]


# Sentence splitter preserving clean boundaries
RE_SENT_END = re.compile(r'(?<=[.!?…»”"])\s+')


def clean_text_whitespace(s: str) -> str:
    s = s.replace("\r\n", "\n").replace("\r", "\n")
    s = re.sub(r"[ \t]+", " ", s)
    s = re.sub(r"\n{2,}", "\n\n", s)
    return s.strip()


def extract_excerpt(paragraph: str, m_start: int, m_end: int, max_len: int = 185) -> Optional[Tuple[str, str, str]]:
    """
    Extract a crisp, complete 1-2 sentence literary excerpt around [m_start, m_end)
    suitable for a 240x320 screen. Returns (before, time_phrase, after).
    """
    time_phrase = paragraph[m_start:m_end]
    # Clean single newlines inside paragraph into spaces
    para = re.sub(r"\s+", " ", paragraph)

    # Re-find match cleanly in normalized paragraph
    raw_before = re.sub(r"\s+", " ", paragraph[:m_start])
    norm_time = re.sub(r"\s+", " ", time_phrase).strip()
    if not norm_time:
        return None

    idx = len(raw_before)
    # Adjust if leading space was stripped
    pos = para.find(norm_time, max(0, idx - 3), min(len(para), idx + len(norm_time) + 5))
    if pos < 0:
        return None
    end_pos = pos + len(norm_time)

    # Find sentence boundaries around [pos, end_pos)
    sent_breaks = [0]
    for sm in re.finditer(r'[.!?…]+(?:[»”"\'])?\s+', para):
        sent_breaks.append(sm.end())
    sent_breaks.append(len(para))

    # Locate the sentence containing [pos, end_pos)
    s_idx = 0
    for i in range(len(sent_breaks) - 1):
        if sent_breaks[i] <= pos < sent_breaks[i + 1]:
            s_idx = i
            break

    seg_start = sent_breaks[s_idx]
    seg_end = sent_breaks[s_idx + 1]

    # If the single sentence is very short (< 55 chars), try expanding by 1 neighboring sentence
    if (seg_end - seg_start) < 55:
        if s_idx + 2 < len(sent_breaks) and (sent_breaks[s_idx + 2] - seg_start) <= max_len:
            seg_end = sent_breaks[s_idx + 2]
        elif s_idx > 0 and (seg_end - sent_breaks[s_idx - 1]) <= max_len:
            seg_start = sent_breaks[s_idx - 1]

    excerpt = para[seg_start:seg_end].strip()
    rel_start = pos - seg_start - (len(para[seg_start:seg_end]) - len(para[seg_start:seg_end].lstrip()))
    rel_end = rel_start + len(norm_time)

    # If still too long, trim cleanly at clause/punctuation boundary with ellipsis
    if len(excerpt) > max_len:
        # Try cutting at comma/semicolon/dash outside time phrase
        target_left = max(0, rel_start - (max_len - len(norm_time)) // 2)
        target_right = min(len(excerpt), target_left + max_len - 4)
        if target_right < rel_end + 10:
            target_right = min(len(excerpt), rel_end + 40)
            target_left = max(0, target_right - (max_len - 4))

        left_cut = target_left
        if left_cut > 0:
            # Move forward to next space
            sp = excerpt.find(" ", left_cut)
            if sp != -1 and sp < rel_start:
                left_cut = sp + 1
            else:
                left_cut = 0

        right_cut = target_right
        if right_cut < len(excerpt):
            sp = excerpt.rfind(" ", rel_end, right_cut)
            if sp != -1 and sp >= rel_end:
                right_cut = sp
            else:
                right_cut = len(excerpt)

        prefix_ell = "… " if left_cut > 0 else ""
        suffix_ell = "…" if right_cut < len(excerpt) else ""
        sub = excerpt[left_cut:right_cut].rstrip(",;:-— ")
        new_rel_start = len(prefix_ell) + (rel_start - left_cut)
        new_rel_end = new_rel_start + len(norm_time)
        excerpt = prefix_ell + sub + suffix_ell
        rel_start, rel_end = new_rel_start, new_rel_end

    if len(excerpt) < 28 or len(excerpt) > max_len + 12:
        return None
    if rel_start < 0 or rel_end > len(excerpt):
        return None

    before = excerpt[:rel_start]
    matched = excerpt[rel_start:rel_end]
    after = excerpt[rel_end:]

    # Sanity check: must not contain control chars, excessive digits, or markdown/brackets noise
    if any(ch in excerpt for ch in ("\t", "\n", "\r", "|", "[", "]", "{", "}", "<", ">", "*", "_")):
        return None
    digit_ratio = sum(c.isdigit() for c in excerpt) / max(1, len(excerpt))
    if digit_ratio > 0.16:
        return None
    # Reject ALL CAPS screaming headers
    alpha_chars = [c for c in excerpt if c.isalpha()]
    if len(alpha_chars) < 20:
        return None
    if sum(c.isupper() for c in alpha_chars) / len(alpha_chars) > 0.45:
        return None

    return before, matched, after


def score_quote(before: str, time_phrase: str, after: str, priority: int, ambiguous: bool) -> float:
    full = before + time_phrase + after
    n = len(full)
    # Sweet spot for a 240x320 book page is 65..145 chars
    if 65 <= n <= 145:
        len_score = 30.0
    elif 45 <= n <= 175:
        len_score = 20.0
    else:
        len_score = 10.0

    score = priority * 100.0 + len_score
    if not ambiguous:
        score += 35.0
    # Prefer complete sentences without ellipsis truncation
    if not full.startswith("…"):
        score += 12.0
    if not full.endswith("…") and full[-1] in ".!?»”\"":
        score += 10.0
    # Prefer word-based time phrases over raw digits (more literary!)
    if not any(c.isdigit() for c in time_phrase):
        score += 15.0
    # Slight bonus for rich Turkish characters (guarantees natural Turkish prose)
    if any(c in full for c in "ğüşöçıİĞÜŞÖÇ"):
        score += 5.0
    return score


def extract_quotes_from_text(
    text: str,
    title: str,
    author: str,
    priority: int = 1,
) -> Iterator[ExtractedQuote]:
    """
    Scan a full Turkish book/story text and yield ExtractedQuote records.
    """
    if not text or len(text) < 200:
        return

    # Normalize unicode to NFC and strip soft hyphens / zero-width chars so LVGL renders cleanly
    text = unicodedata.normalize("NFC", text).replace("\u00ad", "").replace("\u200b", "")
    title = unicodedata.normalize("NFC", title.strip()).replace("\u00ad", "")
    author = unicodedata.normalize("NFC", author.strip()).replace("\u00ad", "")

    # Split into paragraphs
    paragraphs = re.split(r"\n\s*\n", text)

    for para in paragraphs:
        para = para.strip()
        if len(para) < 30 or len(para) > 3500:
            continue
        if not RE_FAST_PREFILTER.search(para):
            continue
        if RE_BAD_CONTEXT.search(para):
            continue

        # Track matched spans in this paragraph to avoid overlapping duplicate matches
        used_spans: List[Tuple[int, int]] = []

        def span_overlaps(s: int, e: int) -> bool:
            return any(not (e <= us or s >= ue) for us, ue in used_spans)

        def emit(h12: int, m: int, s: int, e: int, explicit_24h: bool = False):
            if not (0 <= m <= 59):
                return
            if span_overlaps(s, e):
                return
            excerpt = extract_excerpt(para, s, e)
            if not excerpt:
                return
            before, matched, after = excerpt
            full_excerpt = before + matched + after
            if RE_BAD_CONTEXT.search(full_excerpt):
                return
            used_spans.append((s, e))
            candidates = resolve_hours_24(h12, m, full_excerpt, explicit_24h=explicit_24h)
            for h24, amb in candidates:
                mod = h24 * 60 + m
                hhmm = f"{h24:02d}:{m:02d}"
                sc = score_quote(before, matched, after, priority, amb)
                yield ExtractedQuote(
                    minute_of_day=mod,
                    hhmm=hhmm,
                    before=before,
                    time_phrase=matched,
                    after=after,
                    title=title,
                    author=author,
                    priority=priority,
                    score=sc,
                    ambiguous_ampm=amb,
                )

        para_low = tr_lower(para)

        # 1. "saat üçü yirmi geçiyordu" (PAST)
        if "geçe" in para_low or "geçiyor" in para_low or "geçmiş" in para_low:
          for match in RE_PAST.finditer(para):
            h_tok = tr_lower(match.group("h"))
            m_tok = tr_lower(match.group("m"))
            h_val = HOUR_ACC.get(h_tok)
            m_val = MINUTE_WORDS.get(m_tok)
            if h_val is None or m_val is None or not (1 <= m_val <= 59):
                continue
            # Guard Turkish pronouns "biri" (someone) / "onu" (him/her/it)
            if h_tok in ("biri", "onu") and not match.group("prefix") and m_tok != "çeyrek":
                continue
            # If no "saat" prefix and minute is numeric/short, ensure clock context
            if not match.group("prefix") and m_tok != "çeyrek" and "dakika" not in tr_lower(match.group(0)):
                win = para[max(0, match.start() - 50):min(len(para), match.end() + 50)]
                if not RE_CLOCK_CUE.search(win):
                    continue
            explicit_24 = (h_val == 0)
            yield from emit(h_val, m_val, match.start(), match.end(), explicit_24h=explicit_24)

        # 2. "saat beşe on kala" (TO)
        if "kala" in para_low or "kalm" in para_low or "kald" in para_low or "çeyrek" in para_low or ("var" in para_low and ("saat" in para_low or "dakika" in para_low)):
          for match in RE_TO.finditer(para):
            h_tok = tr_lower(match.group("h"))
            m_tok = tr_lower(match.group("m"))
            v_tok = tr_lower(match.group("verb"))
            h_val = HOUR_DAT.get(h_tok)
            m_val = MINUTE_WORDS.get(m_tok)
            if h_val is None or m_val is None or not (1 <= m_val <= 59):
                continue
            # Guard pronoun "ona" / "bire" unless "saat" prefix or "kala" / "çeyrek"
            if h_tok in ("bire", "ona") and not match.group("prefix") and m_tok != "çeyrek" and v_tok != "kala":
                continue
            if not match.group("prefix") and m_tok != "çeyrek" and "dakika" not in tr_lower(match.group(0)):
                win = para[max(0, match.start() - 50):min(len(para), match.end() + 50)]
                if not RE_CLOCK_CUE.search(win):
                    continue
            # Convert "M to H" -> (H - 1):(60 - M)
            real_m = 60 - m_val
            if h_val == 0:
                yield from emit(23, real_m, match.start(), match.end(), explicit_24h=True)
            else:
                prev_h = 12 if h_val == 1 else (h_val - 1)
                yield from emit(prev_h, real_m, match.start(), match.end(), explicit_24h=False)

        # 2b. "[saat] üçten yedi dakika sonra/önce", "gece yarısından 4 dakika sonra"
        if "dakika" in para_low and ("sonra" in para_low or "önce" in para_low):
          for match in RE_REL_MIN.finditer(para):
            h_tok = tr_lower(match.group("h"))
            m_tok = tr_lower(match.group("m"))
            d_tok = tr_lower(match.group("dir"))
            h_val = HOUR_ABL.get(h_tok)
            m_val = MINUTE_WORDS.get(m_tok)
            if h_val is None or m_val is None or not (1 <= m_val <= 59):
                continue
            # Avoid "birden" ("suddenly") or "ondan" ("from him") without "saat"
            if h_tok in ("birden", "ondan") and not match.group("prefix"):
                continue
            if d_tok == "sonra":
                explicit_24 = (h_val == 0)
                yield from emit(h_val, m_val, match.start(), match.end(), explicit_24h=explicit_24)
            else:
                real_m = 60 - m_val
                if h_val == 0:
                    yield from emit(23, real_m, match.start(), match.end(), explicit_24h=True)
                else:
                    prev_h = 12 if h_val == 1 else (h_val - 1)
                    yield from emit(prev_h, real_m, match.start(), match.end(), explicit_24h=False)

        # 2c. Direct spoken Turkish "saat dokuz yirmi yedi" / "saat yedi sıfır beş"
        if "saat" in para_low:
          for match in RE_SPOKEN_HM.finditer(para):
            h_val = parse_hour_token(match.group("h"))
            m_tok = tr_lower(match.group("m"))
            m_val = MINUTE_WORDS.get(m_tok)
            if h_val is None or m_val is None or not (1 <= m_val <= 59):
                continue
            # Guard "saat on bir" / "saat on iki" (those are whole hours 11:00/12:00, not 10:01/10:02!)
            if h_val == 10 and m_val in (1, 2):
                continue
            # Require m >= 10 unless explicit "sıfır" precedes single-digit minute ("saat yedi sıfır beş")
            if m_val < 10 and "sıfır" not in tr_lower(match.group(0)):
                continue
            yield from emit(h_val, m_val, match.start(), match.end(), explicit_24h=False)

        # 3. Digital HH:MM / HH.MM
        if ":" in para or ("." in para and ("saat" in para_low or "sabah" in para_low or "akşam" in para_low or "gece" in para_low or "tren" in para_low)):
          for match in RE_DIGITAL.finditer(para):
            h_val = int(match.group("h"))
            m_val = int(match.group("m"))
            # Avoid matching dates (12.05) or decimals (14.50) unless explicit "saat" or time-of-day cue immediately nearby
            is_dot = "." in match.group(0)
            if is_dot and not match.group("prefix"):
                win = para[max(0, match.start() - 25):min(len(para), match.end() + 25)]
                if not re.search(r"\b(saat|saati|saatte|sabah|akşam|gece|öğleden\s+sonra|tren|vapur)\b", win, re.I):
                    continue
            if not match.group("prefix"):
                win = para[max(0, match.start() - 45):min(len(para), match.end() + 45)]
                if not RE_CLOCK_CUE.search(win):
                    continue
            explicit_24 = (h_val == 0 or h_val >= 13 or match.group("h").startswith("0"))
            yield from emit(h_val, m_val, match.start(), match.end(), explicit_24h=explicit_24)

        # 4. Half hours: "saat üç buçuk"
        if "buçu" in para_low:
          for match in RE_HALF.finditer(para):
            h_val = parse_hour_token(match.group("h"))
            if h_val is None or not (1 <= h_val <= 12):
                continue
            if not match.group("prefix"):
                win = para[max(0, match.start() - 45):min(len(para), match.end() + 45)]
                if not RE_CLOCK_CUE.search(win):
                    continue
            yield from emit(h_val, 30, match.start(), match.end(), explicit_24h=False)

        # 5. "saat yarım"
        if "yarım" in para_low and "saat" in para_low:
          for match in RE_YARIM.finditer(para):
            yield from emit(12, 30, match.start(), match.end(), explicit_24h=False)

        # 6. Midnight / Noon
        if "yarısı" in para_low or "öğle" in para_low:
          for match in RE_MIDNIGHT_NOON.finditer(para):
            t = tr_lower(match.group("expr"))
            if "gece" in t:
                yield from emit(0, 0, match.start(), match.end(), explicit_24h=True)
            else:
                yield from emit(12, 0, match.start(), match.end(), explicit_24h=True)

        # 7. Exact whole hours: "saat sekizde"
        if "saat" in para_low:
          for match in RE_WHOLE.finditer(para):
            # Reject duration phrases before "saat" like "yarım saat ona", "iki saat bir şey"
            pre_ctx = tr_lower(para[max(0, match.start() - 18):match.start()])
            if re.search(r"\b(?:yarım|çeyrek|bir|iki|üç|dört|beş|altı|yedi|sekiz|dokuz|on|birkaç|kaç|her|son|ilk|aynı|uzun|kısa|bütün|tüm|\d+)\s+$", pre_ctx):
                continue
            # Ensure whole match ends at a word boundary (never split "birden" into "birde" + "n")
            if match.end() < len(para) and para[match.end()].isalpha():
                continue
            h_val = parse_hour_token(match.group("h"))
            if h_val is None or not (0 <= h_val <= 23):
                continue
            # Guard "saat bir ..." where "bir" is the indefinite article ("bir saat bir gün" or "o saat bir ses")
            if tr_lower(match.group("h")) == "bir" and not match.group("sfx"):
                after_w = tr_lower(para[match.end():match.end() + 20]).lstrip()
                if not re.match(r"^(?:oldu|olmuş|idi|falan|gibi|sular|sıra|civar|[.,!?;:—])", after_w):
                    continue
            explicit_24 = (h_val == 0 or h_val >= 13 or match.group("h").startswith("0"))
            yield from emit(h_val, 0, match.start(), match.end(), explicit_24h=explicit_24)
