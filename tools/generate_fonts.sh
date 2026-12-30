#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
FONTS_IN="$ROOT_DIR/assets/fonts"
FONTS_OUT="$ROOT_DIR/src/fonts"
mkdir -p "$FONTS_OUT"

# Complete ASCII + Turkish letters (ÇçĞğİıÖöŞşÜüÂâÎîÛû) + literary punctuation («»“”‘’—–…•°)
RANGES="0x20-0x7E,0xA0,0xAB,0xB0,0xBB,0xC2,0xC7,0xCE,0xD6,0xDB,0xDC,0xE2,0xE7,0xEE,0xF6,0xFB,0xFC,0x11E,0x11F,0x130,0x131,0x15E,0x15F,0x2013,0x2014,0x2018,0x2019,0x201C,0x201D,0x2022,0x2026"

gen_font() {
  local ttf="$1"
  local size="$2"
  local name="$3"
  echo "Generating ${name} (${size}px)..."
  npx -y lv_font_conv \
    --no-compress \
    --bpp 4 \
    --size "$size" \
    --font "$FONTS_IN/$ttf" \
    --range "$RANGES" \
    --format lvgl \
    --lv-include "lvgl.h" \
    -o "$FONTS_OUT/${name}.c"
}

# Dynamic quote body fonts (Regular + Bold in 4 sizes for Author Clock auto-fit)
gen_font "Literata-Regular.ttf" 22 "font_literata_reg_22"
gen_font "Literata-Bold.ttf"    22 "font_literata_bold_22"
gen_font "Literata-Regular.ttf" 18 "font_literata_reg_18"
gen_font "Literata-Bold.ttf"    18 "font_literata_bold_18"
gen_font "Literata-Regular.ttf" 15 "font_literata_reg_15"
gen_font "Literata-Bold.ttf"    15 "font_literata_bold_15"
gen_font "Literata-Regular.ttf" 13 "font_literata_reg_13"
gen_font "Literata-Bold.ttf"    13 "font_literata_bold_13"

# Attribution & UI metadata fonts
gen_font "Literata-Italic.ttf"  13 "font_literata_italic_13"
gen_font "Literata-Medium.ttf"  12 "font_literata_med_12"

echo "Done! Generated font files:"
ls -lh "$FONTS_OUT"/*.c
