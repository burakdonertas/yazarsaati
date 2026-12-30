#pragma once
#include <Arduino.h>

struct QuoteEntry {
  int16_t requestedMinute = 0;  // 0..1439
  int16_t actualMinute    = 0;  // 0..1439 (may differ if fallback)
  uint8_t variantIndex    = 0;
  uint8_t variantCount    = 1;
  bool isFallback         = false;
  bool isCustom           = false;
  String hhmm;
  String before;
  String timePhrase;
  String after;
  String title;
  String author;
};

struct QuoteDbStats {
  bool mounted          = false;
  uint16_t coveredMins  = 0;
  uint32_t totalQuotes  = 0;
  uint32_t customQuotes = 0;
};

class QuoteDB {
public:
  bool begin();
  bool getQuote(int minuteOfDay, int variantIndex, QuoteEntry &out);
  int getNextExactMinute(int fromMinute, int direction);
  int getVariantCount(int minuteOfDay);

  // Pure Turkish-author Demo Mode catalog (/demo_tr.tsv + /custom_quotes.tsv)
  int getDemoCount() const { return _demoCount + (int)_stats.customQuotes; }
  bool getDemoQuote(int demoIndex, QuoteEntry &out);
  bool addCustomQuote(const String &hhmm,
                      const String &before,
                      const String &timePhrase,
                      const String &after,
                      const String &title,
                      const String &author);
  QuoteDbStats stats() const { return _stats; }

private:
  struct __attribute__((packed)) IndexRec {
    uint32_t offset;
    uint16_t count;
    uint16_t flags;
  };

  IndexRec *_index = nullptr;  // 1440 records (~11.5 KB in PSRAM/RAM)
  QuoteDbStats _stats;
  int _demoCount = 0;

  bool loadIndex();
  bool readCustomForMinute(int minuteOfDay, int targetIdx, QuoteEntry &out, int &customCount);
  bool readIndexedQuote(int minuteOfDay, int targetIdx, QuoteEntry &out);
  bool parseTsvLine(const String &line, QuoteEntry &out);
  void fillBuiltinFallback(int minuteOfDay, QuoteEntry &out);
};

extern QuoteDB g_quoteDb;
