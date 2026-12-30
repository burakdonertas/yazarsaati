# Yazar Saati — Türkçe Edebiyat Saati (ESP32-S3 + Açık Türkçe Alıntı Veri Seti)

[Author Clock](https://www.authorandco.com/products/author-clock) projesinden esinlenerek hazırlanmış, günün her dakikasını o dakikanın geçtiği **gerçek Türkçe kitap alıntılarıyla** gösteren açık kaynaklı **Türkçe Edebiyat Saati** veri seti ve **ESP32-S3** masa saati yazılımı.

Bu depo iki bileşenden oluşur:
1. **Herkesin kullanabileceği paketlenmiş Türkçe edebiyat saati veri seti** (`dataset/` — JSON, CSV, TSV ve gömülü O(1) ikili indeks formatlarında)
2. **Waveshare ESP32-S3-Touch-LCD-2** (2.0" `240×320` IPS kapasitif dokunmatik ekran) için tam donanımlı kitap-sayfası masa saati firmware'i (`src/`)

---

## Veri Seti Durumu (Kaç Dakika Dolu, Kaçı Eksik?)

Tüm alıntılar gerçek kitaplardan çıkarılmıştır; uydurma alıntı içermez.

| Metrik | Değer |
|---|---|
| **Gündeki toplam dakika** | `1.440` (`00:00` – `23:59`) |
| **Kapsanan benzersiz dakika** | **`707 / 1.440`** (**`%49.1`**) |
| **Eksik dakika** | **`733 / 1.440`** (`%50.9`) |
| **Toplam alıntı sayısı** | **`1.264`** (`698` farklı kitap, `405` farklı yazar) |
| **Saf Türk yazarlar seçkisi** | **`22`** seçilmiş Türk edebiyatı alıntısı (Oğuz Atay, Sabahattin Ali, Ömer Seyfettin, Orhan Kemal, Mehmet Rauf, Cemal Süreya, Ümit Yaşar Oğuzcan) |

### 24×60 Dakika Kapsama Haritası
`█` = en az 1 gerçek kitap alıntısı var &nbsp;|&nbsp; `·` = eksik dakika  
Detaylı saatlik eksik dakika listesi için: **[dataset/COVERAGE.md](dataset/COVERAGE.md)** ve **[dataset/missing_minutes.txt](dataset/missing_minutes.txt)**

```text
Saat   0         1         2         3         4         5        Dolu
       012345678901234567890123456789012345678901234567890123456789
00:xx  ████·█·██·█·████·█··█·█··█·█·██··█·██··██··█·█··█·█·█··█··█·  31/60
01:xx  █····█····█····█····██·█·█····█····█·██·█····█····█··████·█·  20/60
02:xx  █····█·█··██···█···██···██····█··█·███·██···██··█·█····███·█  25/60
03:xx  █····██··██·█··█·█████···█·█··█····█····█···██·██·█····██·██  26/60
04:xx  █·········██·████···█····█····█·█··██···█··█·██···█····█████  23/60
05:xx  █·█·█··█··█·████·█··██·███·█··█··█·█····█····█·██·█·██·██·██  30/60
06:xx  █·████····█·██·█····█··█·██··██·██·█·█··█···███████····████·  31/60
07:xx  █·█··███··█··█·█····█·█··█····█·█··█··█·█·████··███·████████  31/60
08:xx  █·████···██···██·█··██·█·████·███··██···█····█···███·█·█████  33/60
09:xx  █··████··█████·█·████··███·█··█·█··████·█·██·████·█·█··█···█  36/60
10:xx  █·█··█····█··█·████·█·██·█··██████·█·█·██··█·█··█·█·█··█·██·  31/60
11:xx  █··█·█·██·██·█·█·█··█·█·██····█·██·█·█··██···█····█··█·█████  29/60
12:xx  ██████·██·█·████·█··█·██·█·█·██····███·██··█·█··█·█·█··█··█·  33/60
13:xx  █····█····█···████··██···██···█···██·██·█···██·█··█··███··█·  25/60
14:xx  █····█·██·█··█·█···██··█·█····█··█·███·██···██·██·█····███·█  27/60
15:xx  █····██·███·█··█·██·██···███·███··██····█···███████·█··██·██  33/60
16:xx  █········████████···█·█··█·█·██····██···█··███··█·█·█··█████  29/60
17:xx  █·█·██·█··█·█··█··█·██████·██·█··█·█····█····██████··█·██·██  32/60
18:xx  █·████····████·█···██····██··█████·█·█··██···██████····████·  33/60
19:xx  █·█··██·█·█···██····█·█··█····█····█··█·█·█·██··███·█·██████  28/60
20:xx  █··█·█···██··███·█··████·█··█·███··█····█····█·█··█····█████  28/60
21:xx  █··█·██··████··█·██·█···██·█··█··██████·█····████·███··█···█  32/60
22:xx  █····█··█·█····█·██·█·██·██·██████·█·█·███·█·█····█····█··█·  28/60
23:xx  █·█·█·██·██·█·█·██·█·█·███···█·██·█·█··██··██·█··█··█·█████  33/60
```

---

## Paketlenen Veri Dosyaları (`dataset/`)

Kendi web uygulamanızda, mobil uygulamanızda, Kindle/E-Ink veya Raspberry Pi/ESP32 projenizde doğrudan kullanabileceğiniz hazır dosyalar:

| Dosya | Format | Açıklama |
|---|---|---|
| [`dataset/quotes.json`](dataset/quotes.json) | JSON (UTF-8) | Dakika anahtarlı (`"HH:MM"`) ana veri seti + üst veri (`metadata`) |
| [`dataset/quotes.csv`](dataset/quotes.csv) | CSV (UTF-8) | Excel, Google Sheets, pandas ve SQL için tablo formatı |
| [`dataset/quotes.tsv`](dataset/quotes.tsv) + [`dataset/quotes.idx`](dataset/quotes.idx) | TSV + İkili İndeks | Mikrodenetleyiciler (ESP32/RP2040) için <1 ms O(1) arama formatı |
| [`dataset/turkish_authors.json`](dataset/turkish_authors.json) / [`.csv`](dataset/turkish_authors.csv) | JSON / CSV | Yalnızca Türk yazarların eserlerinden oluşan küratörlü seçki (`22` alıntı) |
| [`dataset/missing_minutes.json`](dataset/missing_minutes.json) / [`.txt`](dataset/missing_minutes.txt) | JSON / TXT | Henüz alıntısı olmayan `733` dakikanın tam listesi |
| [`dataset/COVERAGE.md`](dataset/COVERAGE.md) | Markdown | 24 saatlik görsel kapsama haritası ve saat saat eksik dakikalar |

### Alan Şeması
Her alıntı, saat ifadesini kalın (**bold**) veya farklı renkte vurgulayabilmeniz için üç parçaya ayrılmıştır:
- `time`: `"22:00"` (`00:00`–`23:59`)
- `before`: Vurgulanacak saat ifadesinden önceki metin (iç boşluklar korunur)
- `time_phrase`: Vurgulanacak saat ifadesi (ör. `"saat onda"`)
- `after`: Saat ifadesinden sonraki metin
- `quote`: Tam alıntı metni (`before + time_phrase + after`)
- `title`: Kitap / eser adı
- `author`: Yazar adı
- `turkish_author`: Özgün Türk edebiyatı yazarı ise `true`

---

## Veri Seti Nasıl Kullanılır?

### 1. Python ile Kullanım
```python
import datetime, json, random

data = json.load(open("dataset/quotes.json", encoding="utf-8"))
minutes = data["minutes"]

now = datetime.datetime.now()
key = now.strftime("%H:%M")

# Tam dakika yoksa en yakın önceki dakikayı bul
if key not in minutes:
    cur = now.hour * 60 + now.minute
    for d in range(1, 1440):
        cand = f"{((cur - d) % 1440) // 60:02d}:{((cur - d) % 1440) % 60:02d}"
        if cand in minutes:
            key = cand
            break

q = random.choice(minutes[key])
print(f"[{q['time']}] {q['before']}**{q['time_phrase']}**{q['after']}")
print(f"  — {q['title']}, {q['author']}")
```

### 2. JavaScript / Web Uygulamasında Kullanım
```js
const res = await fetch("https://raw.githubusercontent.com/burakdonertas/yazarsaati/main/dataset/quotes.json");
const { minutes } = await res.json();

function getQuoteForNow() {
  const now = new Date();
  let m = now.getHours() * 60 + now.getMinutes();
  for (let i = 0; i < 1440; i++) {
    const cur = (m - i + 1440) % 1440;
    const key = `${String(Math.floor(cur / 60)).padStart(2, "0")}:${String(cur % 60).padStart(2, "0")}`;
    if (minutes[key]?.length) {
      const list = minutes[key];
      return list[Math.floor(Math.random() * list.length)];
    }
  }
}

const q = getQuoteForNow();
// HTML içinde saat ifadesini kalın vurgula:
// `${q.before}<strong>${q.time_phrase}</strong>${q.after}`
```

### 3. ESP32 / Gömülü Sistemlerde O(1) İkili İndeks (`quotes.idx` + `quotes.tsv`)
`quotes.idx` dosyası `1440` adet sabit 8 baytlık kayıttan (`11.520` bayt) oluşur (`<IHH` little-endian):
- `uint32_t offset`: `quotes.tsv` içindeki başlangıç bayt adresi
- `uint16_t count`: O dakikadaki alıntı sayısı (`0` ise eksik dakika)
- `uint16_t flags`: `1` = birebir eşleşme, `0` = boş

Dakika `m = hour * 60 + minute` için `quotes.idx[m]` kaydından `offset` okunup `quotes.tsv` içinde doğrudan `seek(offset)` yapılarak **1 ms altında ve ~2 KB RAM** ile alıntı okunabilir.

---

## Kendi Türkçe Kitaplarınızla Veri Setini Zenginleştirme & Katkı

Eksik `733` dakikayı (veya Türk yazarların payını) artırmak çok kolay:

1. Kendi Türkçe `.epub` veya `.txt` kitaplarınızı (`Yazar Adı - Kitap Adı.txt` formatında) `books/` klasörüne bırakın (`.gitignore` kişisel kitap dosyalarını yanlışlıkla commit etmenizi engeller).
2. Alıntı çıkarıcıyı ve paketleyiciyi çalıştırın:
   ```bash
   # Kendi books/ klasörünüzdeki kitapları + Vikikaynak'ı tara (en yüksek öncelik)
   uv run --with pyarrow --with requests python3 tools/build_quotes_db.py --shards 4

   # Kalite filtresi uygula ve dataset/ altındaki JSON/CSV/COVERAGE dosyalarını güncelle
   python3 tools/polish_quotes.py
   python3 tools/package_dataset.py
   ```
3. Eksik bir dakikaya ([`dataset/missing_minutes.txt`](dataset/missing_minutes.txt)) gerçek bir Türkçe kitaptan alıntı eklemek isterseniz `data/quotes.tsv` (ve Türk yazarlar için `data/demo_tr.tsv`) dosyasına `SS:DD<TAB>önceki<TAB>saat ifadesi<TAB>sonraki<TAB>Kitap Adı<TAB>Yazar` formatında ekleyip `python3 tools/package_dataset.py` çalıştırarak Pull Request açabilirsiniz.

---

## ESP32-S3 Masa Saati Firmware'i

**Waveshare ESP32-S3-Touch-LCD-2** (ESP32-S3R8, 16 MB Flash, 8 MB OPI PSRAM, 2.0" `240×320` IPS ST7789T3, CST816D kapasitif dokunmatik, QMI8658 6 eksenli IMU) için geliştirilmiş tam donanımlı uygulama:

- **Kitap Sayfası Tipografisi:** Google Fonts **Literata** (Regular, Bold, Italic, Medium) ile eksiksiz Türkçe karakter desteği (`ÇçĞğİıÖöŞşÜüÂâÎîÛû`) ve 4 kademeli (`22px → 18px → 15px → 13px`) otomatik punto boyutlandırma.
- **Üstten Çekmeli Kontrol Paneli:** Ekranın üstünden aşağı çekerek açılan panelde canlı parlaklık çubuğu (`%10–%100`), tema seçimi (`Kâğıt / Sepya / Gece`), ekran yönü (`Dikey / Yatay / Oto`), ekran üstünden saat/dakika ayarı (`-1 sa / +1 sa / -1 dk / +1 dk`), **Demo Modu (Saf Türk Yazarlar)**, dijital saat ve gece modu (`23:00–07:00`).
- **4 Yönlü Otomatik Ekran Döndürme:** Dahili QMI8658 ivmeölçer ile dikey (`240×320`) ve yatay (`320×240`) arasında otomatik geçiş + fiziksel `BOOT` tuşuyla tek dokunuşta yön çevirme.
- **Wi-Fi Kurulum Portalı & Web Arayüzü:** İlk açılışta **`YazarSaati-Kurulum`** ağı (`http://192.168.4.1`) açılır; ev Wi-Fi'sine bağlandığında `tr.pool.ntp.org` (UTC+3 Türkiye) ile otomatik saat eşitler ve `http://yazarsaati.local` üzerinden kontrol paneli sunar.

### Donanım Pinleri (Waveshare ESP32-S3-Touch-LCD-2)
| Çevrebirim | GPIO Pinleri |
|---|---|
| ST7789T3 IPS LCD (SPI, 40 MHz) | `SCLK=39`, `MOSI=38`, `MISO=40`, `DC=42`, `CS=45`, `BL=1 (PWM)` |
| CST816D Dokunmatik (I2C) | `SDA=48`, `SCL=47`, `INT=46`, Adres `0x15` |
| QMI8658 6-Eksen IMU (I2C) | `SDA=48`, `SCL=47`, Adres `0x6B` |
| MicroSD Kart (Paylaşımlı SPI) | `CS=41`, `SCLK=39`, `MOSI=38`, `MISO=40` |
| Batarya ADC / BOOT Tuşu | `BAT_ADC=5`, `BOOT=0` |

### Derleme ve Yükleme (PlatformIO)
```bash
# 1. Firmware'i derle ve ESP32-S3'e yükle
pio run -t upload

# 2. Alıntı veritabanını (data/quotes.tsv, quotes.idx, demo_tr.tsv) LittleFS'e yükle
pio run -t uploadfs

# 3. Seri port monitörünü aç (isteğe bağlı: "TIME 14:30:00" veya "WIFI AgAdi|Sifre" destekler)
pio device monitor -b 115200
```

---

## Lisans ve Kaynaklar
- Yazılım ve araçlar: **MIT Lisansı** ([LICENSE](LICENSE))
- Yazı tipi: **Literata** (SIL OFL 1.1)
- Alıntı veri seti: Türkçe Vikikaynak (`tr.wikisource.org`), Türkçe Vikisöz (`tr.wikiquote.org`, CC BY-SA 4.0) ve `crudfab/kitaplar-tr` (CC0-1.0 kamu malı klasikler).
