#include "quote_db.h"
#include <LittleFS.h>

QuoteDB g_quoteDb;

static const char *PATH_IDX    = "/quotes.idx";
static const char *PATH_TSV    = "/quotes.tsv";
static const char *PATH_DEMO   = "/demo_tr.tsv";
static const char *PATH_CUSTOM = "/custom_quotes.tsv";

bool QuoteDB::begin() {
  if (!LittleFS.begin(true)) {
    Serial.println("[QuoteDB] ERROR: LittleFS mount failed!");
    return false;
  }
  _stats.mounted = true;

  if (!_index) {
    _index = (IndexRec *)heap_caps_calloc(1440, sizeof(IndexRec), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!_index) {
      _index = (IndexRec *)calloc(1440, sizeof(IndexRec));
    }
  }

  loadIndex();

  // Count custom quotes if present
  _stats.customQuotes = 0;
  if (LittleFS.exists(PATH_CUSTOM)) {
    File f = LittleFS.open(PATH_CUSTOM, "r");
    if (f) {
      while (f.available()) {
        String ln = f.readStringUntil('\n');
        ln.trim();
        if (ln.length() > 8) _stats.customQuotes++;
      }
      f.close();
    }
  }

  // Count pure Turkish-author demo quotes if present
  _demoCount = 0;
  if (LittleFS.exists(PATH_DEMO)) {
    File fd = LittleFS.open(PATH_DEMO, "r");
    if (fd) {
      while (fd.available()) {
        String ln = fd.readStringUntil('\n');
        if (ln.length() > 8 && ln.charAt(2) == ':') _demoCount++;
      }
      fd.close();
    }
  }

  Serial.printf("[QuoteDB] Ready: %u/1440 minutes, %u built-in quotes, %d TR demo quotes, %u custom quotes\n",
                _stats.coveredMins, (unsigned)_stats.totalQuotes, _demoCount, (unsigned)_stats.customQuotes);
  return true;
}

bool QuoteDB::loadIndex() {
  _stats.coveredMins = 0;
  _stats.totalQuotes = 0;

  if (!LittleFS.exists(PATH_IDX) || !LittleFS.exists(PATH_TSV)) {
    Serial.println("[QuoteDB] Warning: /quotes.idx or /quotes.tsv not found in LittleFS");
    return false;
  }

  File f = LittleFS.open(PATH_IDX, "r");
  if (!f) return false;

  size_t expected = 1440 * sizeof(IndexRec);
  size_t got = f.read((uint8_t *)_index, expected);
  f.close();

  if (got != expected) {
    Serial.printf("[QuoteDB] Index size mismatch (%u != %u)\n", (unsigned)got, (unsigned)expected);
    memset(_index, 0, expected);
    return false;
  }

  for (int m = 0; m < 1440; m++) {
    if (_index[m].count > 0) {
      _stats.coveredMins++;
      _stats.totalQuotes += _index[m].count;
    }
  }
  return true;
}

bool QuoteDB::parseTsvLine(const String &line, QuoteEntry &out) {
  int p[5];
  int start = 0;
  for (int i = 0; i < 5; i++) {
    p[i] = line.indexOf('\t', start);
    if (p[i] < 0) return false;
    start = p[i] + 1;
  }
  out.hhmm       = line.substring(0, p[0]);
  out.before     = line.substring(p[0] + 1, p[1]);
  out.timePhrase = line.substring(p[1] + 1, p[2]);
  out.after      = line.substring(p[2] + 1, p[3]);
  out.title      = line.substring(p[3] + 1, p[4]);
  out.author     = line.substring(p[4] + 1);
  out.author.trim();
  return out.timePhrase.length() > 0;
}

bool QuoteDB::readCustomForMinute(int minuteOfDay, int targetIdx, QuoteEntry &out, int &customCount) {
  customCount = 0;
  if (_stats.customQuotes == 0) return false;
  if (!LittleFS.exists(PATH_CUSTOM)) return false;

  char targetHhmm[8];
  snprintf(targetHhmm, sizeof(targetHhmm), "%02d:%02d", minuteOfDay / 60, minuteOfDay % 60);

  File f = LittleFS.open(PATH_CUSTOM, "r");
  if (!f) return false;

  bool found = false;
  while (f.available()) {
    String ln = f.readStringUntil('\n');
    if (ln.startsWith(targetHhmm) && ln.length() > 6 && ln.charAt(5) == '\t') {
      if (customCount == targetIdx) {
        if (parseTsvLine(ln, out)) {
          out.isCustom = true;
          found = true;
        }
      }
      customCount++;
    }
  }
  f.close();
  return found;
}

bool QuoteDB::readIndexedQuote(int minuteOfDay, int targetIdx, QuoteEntry &out) {
  if (!_index || minuteOfDay < 0 || minuteOfDay >= 1440) return false;
  const IndexRec &rec = _index[minuteOfDay];
  if (rec.count == 0) return false;

  int idx = targetIdx % rec.count;
  File f = LittleFS.open(PATH_TSV, "r");
  if (!f) return false;

  if (!f.seek(rec.offset)) {
    f.close();
    return false;
  }

  for (int i = 0; i <= idx; i++) {
    if (!f.available()) {
      f.close();
      return false;
    }
    String ln = f.readStringUntil('\n');
    if (i == idx) {
      f.close();
      out.isCustom = false;
      return parseTsvLine(ln, out);
    }
  }
  f.close();
  return false;
}

int QuoteDB::getVariantCount(int minuteOfDay) {
  minuteOfDay = ((minuteOfDay % 1440) + 1440) % 1440;
  int customCnt = 0;
  QuoteEntry dummy;
  readCustomForMinute(minuteOfDay, -1, dummy, customCnt);
  int builtIn = (_index) ? _index[minuteOfDay].count : 0;
  int total = customCnt + builtIn;
  return total > 0 ? total : 1;
}

int QuoteDB::getNextExactMinute(int fromMinute, int direction) {
  fromMinute = ((fromMinute % 1440) + 1440) % 1440;
  int step = (direction < 0) ? -1 : 1;
  if (!_index || _stats.coveredMins == 0) {
    return (fromMinute + step + 1440) % 1440;
  }
  for (int i = 1; i <= 1440; i++) {
    int cand = (fromMinute + step * i + 1440) % 1440;
    if (_index[cand].count > 0) {
      return cand;
    }
  }
  return (fromMinute + step + 1440) % 1440;
}

bool QuoteDB::getDemoQuote(int demoIndex, QuoteEntry &out) {
  int total = getDemoCount();
  if (total <= 0) {
    return getQuote(22 * 60, 0, out);
  }
  int idx = ((demoIndex % total) + total) % total;
  out = QuoteEntry();

  const char *path = (idx < _demoCount) ? PATH_DEMO : PATH_CUSTOM;
  int lineTarget = (idx < _demoCount) ? idx : (idx - _demoCount);

  File f = LittleFS.open(path, "r");
  if (!f) {
    return getQuote(22 * 60, 0, out);
  }

  int cur = 0;
  bool ok = false;
  while (f.available()) {
    String ln = f.readStringUntil('\n');
    if (ln.length() <= 8 || ln.charAt(2) != ':') continue;
    if (cur == lineTarget) {
      ok = parseTsvLine(ln, out);
      break;
    }
    cur++;
  }
  f.close();

  if (!ok) {
    return getQuote(22 * 60, 0, out);
  }

  int hh = out.hhmm.substring(0, 2).toInt();
  int mm = out.hhmm.substring(3, 5).toInt();
  int mod = constrain(hh, 0, 23) * 60 + constrain(mm, 0, 59);
  out.requestedMinute = mod;
  out.actualMinute    = mod;
  out.variantIndex    = (uint8_t)idx;
  out.variantCount    = (uint8_t)min(total, 255);
  out.isFallback      = false;
  out.isCustom        = (idx >= _demoCount);
  return true;
}

bool QuoteDB::getQuote(int minuteOfDay, int variantIndex, QuoteEntry &out) {
  minuteOfDay = ((minuteOfDay % 1440) + 1440) % 1440;
  out = QuoteEntry();
  out.requestedMinute = minuteOfDay;

  // 1. Check custom + indexed quotes for the exact minute
  int customCnt = 0;
  int builtIn = (_index) ? _index[minuteOfDay].count : 0;
  QuoteEntry probe;
  readCustomForMinute(minuteOfDay, -1, probe, customCnt);

  int totalExact = customCnt + builtIn;
  if (totalExact > 0) {
    int idx = ((variantIndex % totalExact) + totalExact) % totalExact;
    out.actualMinute = minuteOfDay;
    out.variantIndex = idx;
    out.variantCount = totalExact;
    out.isFallback = false;

    if (idx < customCnt) {
      int dummyCnt = 0;
      if (readCustomForMinute(minuteOfDay, idx, out, dummyCnt)) return true;
    } else {
      if (readIndexedQuote(minuteOfDay, idx - customCnt, out)) return true;
    }
  }

  // 2. Graceful fallback: walk backward to nearest available minute (like e-ink litclock)
  if (_index && _stats.coveredMins > 0) {
    for (int delta = 1; delta < 1440; delta++) {
      int cand = (minuteOfDay - delta + 1440) % 1440;
      if (_index[cand].count > 0) {
        int cnt = _index[cand].count;
        int idx = ((variantIndex % cnt) + cnt) % cnt;
        if (readIndexedQuote(cand, idx, out)) {
          out.requestedMinute = minuteOfDay;
          out.actualMinute = cand;
          out.variantIndex = idx;
          out.variantCount = cnt;
          out.isFallback = true;
          return true;
        }
      }
    }
  }

  // 3. Last resort if LittleFS image hasn't been uploaded yet
  fillBuiltinFallback(minuteOfDay, out);
  return true;
}

bool QuoteDB::addCustomQuote(const String &hhmm,
                             const String &before,
                             const String &timePhrase,
                             const String &after,
                             const String &title,
                             const String &author) {
  auto clean = [](String s, bool trimLeft, bool trimRight) {
    s.replace("\t", " ");
    s.replace("\r", " ");
    s.replace("\n", " ");
    if (trimLeft && trimRight) {
      s.trim();
    } else if (trimLeft) {
      while (s.length() > 0 && s.charAt(0) == ' ') s.remove(0, 1);
    } else if (trimRight) {
      while (s.length() > 0 && s.charAt(s.length() - 1) == ' ') s.remove(s.length() - 1, 1);
    }
    return s;
  };

  String cHhmm = clean(hhmm, true, true);
  String cTime = clean(timePhrase, true, true);
  if (cHhmm.length() != 5 || cHhmm.charAt(2) != ':' || cTime.length() == 0) {
    return false;
  }

  File f = LittleFS.open(PATH_CUSTOM, "a");
  if (!f) return false;
  f.printf("%s\t%s\t%s\t%s\t%s\t%s\n",
           cHhmm.c_str(),
           clean(before, true, false).c_str(),
           cTime.c_str(),
           clean(after, false, true).c_str(),
           clean(title, true, true).c_str(),
           clean(author, true, true).c_str());
  f.close();
  _stats.customQuotes++;
  return true;
}

void QuoteDB::fillBuiltinFallback(int minuteOfDay, QuoteEntry &out) {
  char buf[8];
  snprintf(buf, sizeof(buf), "%02d:%02d", minuteOfDay / 60, minuteOfDay % 60);
  out.hhmm = buf;
  out.actualMinute = minuteOfDay;
  out.isFallback = true;
  out.before = "Alıntı veritabanı henüz yüklenmedi. Saat şu an ";
  out.timePhrase = buf;
  out.after = " — LittleFS dosya sistemini yükleyin veya web arayüzünden alıntı ekleyin.";
  out.title = "Yazar Saati Kurulum";
  out.author = "ESP32-S3";
}
