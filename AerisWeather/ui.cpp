#include "ui.h"
#include "config.h"
#include "fonts/FontHero.h"
#include "fonts/FontHero60.h"
#include "fonts/FontAqi.h"
#include "fonts/FontTitle.h"
#include "fonts/FontValue.h"
#include "fonts/FontBody.h"
#include "fonts/FontSmall.h"
#include <WiFi.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

extern TFT_eSPI tft;

namespace {

// ─────────────────────────────── palette ──────────────────────────────────
constexpr uint16_t rgb565(uint32_t h) {
  return (uint16_t)((((h >> 16) & 0xF8) << 8) | (((h >> 8) & 0xFC) << 3) | ((h & 0xF8) >> 3));
}
constexpr uint16_t col(uint32_t h) { return rgb565(h); }

constexpr uint16_t C_INK       = col(0xF2F7FC);
constexpr uint16_t C_INK_SOFT  = col(0xD4E3EF);
constexpr uint16_t C_MUTED     = col(0x91ACC2);
constexpr uint16_t C_MUTED_DIM = col(0x637F97);
constexpr uint16_t C_GOLD      = col(0xFFD166);
constexpr uint16_t C_AQUA      = col(0x6DE1FF);
constexpr uint16_t C_MINT      = col(0x67E8C0);
constexpr uint16_t C_CORAL     = col(0xFF8D72);
constexpr uint16_t C_AMBER     = col(0xFFC857);
constexpr uint16_t C_BLUE      = col(0x6AB6FF);
constexpr uint16_t C_NAV_DARK  = col(0x071522);
constexpr uint16_t C_CARD      = col(0x102438);
constexpr uint16_t C_CARD_BRD  = col(0x213D53);
constexpr uint16_t C_NAV_BASE  = col(0x071421);
constexpr uint16_t C_NAV_LINE  = col(0x132B3F);
constexpr uint16_t C_WHITE     = col(0xFFFFFF);
constexpr uint16_t C_BASE_TOP  = col(0x06111E);
constexpr uint16_t C_BASE_BOT  = col(0x0A1928);

struct UiTheme {
  uint16_t heroTop;
  uint16_t heroBottom;
  uint16_t accent;
  uint16_t orbFill;
  uint16_t badge;
};

UiTheme currentTheme;
uint16_t bgTopNow, bgBotNow;
uint16_t heroTopNow, heroBottomNow;

constexpr int NAV_BASE_Y = 196;
constexpr int NAV_X = 10;
constexpr int NAV_Y = 199;
constexpr int NAV_W = 300;
constexpr int NAV_H = 36;
constexpr int NAV_SLOT = 60;
constexpr int HERO_X = 10, HERO_Y = 34, HERO_W = 174, HERO_H = 156, HERO_R = 20;
constexpr int ORB_CX = 157, ORB_CY = 74, ORB_RO = 24, ORB_RI = 22;
constexpr int CARD_X = 188, CARD_W = 122, CARD_H = 48;
constexpr int CHART_X = 10, CHART_Y = 62, CHART_W = 300, CHART_H = 88;
constexpr int CHART_L = 27, CHART_R = 297, CHART_T = 88, CHART_B = 127, CHART_BAR_BASE = 144;
constexpr int ORB_W = ORB_RI * 2 + 1;

// Settings layout: two compact preference cards, one full-width lighting card
// (Auto-Dim toggle + Night Brightness slider), and three action buttons.
constexpr int SET_COL_X[2] = {10, 163};
constexpr int SET_TOP_Y = 62;
constexpr int SET_CARD_W = 147;
constexpr int SET_TOP_H = 32;
constexpr int LIGHT_X = 10, LIGHT_Y = 98, LIGHT_W = 300, LIGHT_H = 60;
constexpr int SWITCH_X = 262, SWITCH_Y = 102, SWITCH_W = 36, SWITCH_H = 18;
constexpr int SLIDER_XMIN = 30, SLIDER_XMAX = 290, SLIDER_Y = 147;
constexpr int ACTION_Y = 162, ACTION_H = 32;
constexpr int ACTION_X[3] = {10, 106, 223};
constexpr int ACTION_W[3] = {84, 105, 87};

// A tiny in-RAM drawing surface for the animated hero orb. It implements only
// the primitives the weather glyph needs; avoiding TFT_eSprite keeps this fix
// comfortably inside the default app partition.
class OrbCanvas {
 public:
  void clear(uint16_t color) {
    for (int i = 0; i < ORB_W * ORB_W; i++) px[i] = color;
  }
  void fillCircle(int cx, int cy, int r, uint16_t color) {
    if (r < 1) return;
    int rr = r * r + r; // TFT_eSPI's raster circle is one pixel generous at the rim
    for (int y = max(0, cy - r); y <= min(ORB_W - 1, cy + r); y++) {
      int dy = y - cy;
      for (int x = max(0, cx - r); x <= min(ORB_W - 1, cx + r); x++) {
        int dx = x - cx;
        if (dx * dx + dy * dy <= rr) px[y * ORB_W + x] = color;
      }
    }
  }
  void fillRoundRect(int x0, int y0, int w, int h, int r, uint16_t color) {
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    for (int py = max(0, y0); py < min(ORB_W, y0 + h); py++) {
      for (int pxl = max(0, x0); pxl < min(ORB_W, x0 + w); pxl++) {
        int dxl = pxl - x0, dxr = x0 + w - 1 - pxl;
        int dyt = py - y0, dyb = y0 + h - 1 - py;
        if (r > 0 && dxl < r && dyt < r) { float a = r - dxl - 0.5f, b = r - dyt - 0.5f; if (a * a + b * b > (float)r * r) continue; }
        if (r > 0 && dxr < r && dyt < r) { float a = r - dxr - 0.5f, b = r - dyt - 0.5f; if (a * a + b * b > (float)r * r) continue; }
        if (r > 0 && dxl < r && dyb < r) { float a = r - dxl - 0.5f, b = r - dyb - 0.5f; if (a * a + b * b > (float)r * r) continue; }
        if (r > 0 && dxr < r && dyb < r) { float a = r - dxr - 0.5f, b = r - dyb - 0.5f; if (a * a + b * b > (float)r * r) continue; }
        px[py * ORB_W + pxl] = color;
      }
    }
  }
  void drawFastHLine(int x, int y, int w, uint16_t color) {
    if (y < 0 || y >= ORB_W) return;
    for (int xx = max(0, x); xx < min(ORB_W, x + w); xx++) px[y * ORB_W + xx] = color;
  }
  void drawFastVLine(int x, int y, int h, uint16_t color) {
    if (x < 0 || x >= ORB_W) return;
    for (int yy = max(0, y); yy < min(ORB_W, y + h); yy++) px[yy * ORB_W + x] = color;
  }
  void drawLine(int x0, int y0, int x1, int y1, uint16_t color) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
      if (x0 >= 0 && x0 < ORB_W && y0 >= 0 && y0 < ORB_W) px[y0 * ORB_W + x0] = color;
      if (x0 == x1 && y0 == y1) break;
      int e2 = 2 * err;
      if (e2 >= dy) { err += dy; x0 += sx; }
      if (e2 <= dx) { err += dx; y0 += sy; }
    }
  }
  void drawWideLine(float ax, float ay, float bx, float by, float wd, uint16_t color, uint16_t = 0) {
    float vx = bx - ax, vy = by - ay;
    float len2 = vx * vx + vy * vy;
    if (len2 < 0.001f) len2 = 0.001f;
    float rad = max(0.5f, wd * 0.5f);
    int x0 = max(0, (int)floorf(min(ax, bx) - rad - 1)), x1 = min(ORB_W - 1, (int)ceilf(max(ax, bx) + rad + 1));
    int y0 = max(0, (int)floorf(min(ay, by) - rad - 1)), y1 = min(ORB_W - 1, (int)ceilf(max(ay, by) + rad + 1));
    for (int y = y0; y <= y1; y++) {
      for (int x = x0; x <= x1; x++) {
        float t = ((x - ax) * vx + (y - ay) * vy) / len2;
        t = constrain(t, 0.0f, 1.0f);
        float ex = x - (ax + t * vx), ey = y - (ay + t * vy);
        if (ex * ex + ey * ey <= rad * rad) px[y * ORB_W + x] = color;
      }
    }
  }
  void present(TFT_eSPI &dst, int cx, int cy) {
    uint16_t row[ORB_W];
    for (int dy = -ORB_RI; dy <= ORB_RI; dy++) {
      int half = (int)floorf(sqrtf(max(0.0f, (float)ORB_RI * ORB_RI - (float)dy * dy)));
      int width = half * 2 + 1;
      int srcX = ORB_RI - half;
      int srcY = ORB_RI + dy;
      for (int i = 0; i < width; i++) {
        uint16_t c = px[srcY * ORB_W + srcX + i];
        row[i] = (uint16_t)((c << 8) | (c >> 8)); // byte order expected by TFT_eSPI pushImage
      }
      dst.pushImage(cx - half, cy + dy, width, 1, row);
    }
  }
 private:
  uint16_t px[ORB_W * ORB_W];
};

OrbCanvas orbCanvas;

inline uint16_t mix565(uint16_t a, uint16_t b, int amount) {
  if (amount <= 0) return a;
  if (amount >= 255) return b;
  int ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31;
  int br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
  int r = ar + ((br - ar) * amount) / 255;
  int g = ag + ((bg - ag) * amount) / 255;
  int bl = ab + ((bb - ab) * amount) / 255;
  return (uint16_t)((r << 11) | (g << 5) | bl);
}
inline uint16_t lighten(uint16_t c, int amount) { return mix565(c, C_WHITE, amount); }
inline uint16_t fadeToBg(uint16_t c, int amount) { return mix565(c, bgBotNow, amount); }

// Mix two RGB565 colours using 4x4 ordered dithering. The extra apparent
// levels hide the banding that plain RGB565 interpolation shows in dark
// gradients (especially the near-black page background).
inline uint16_t mixDither(uint16_t a, uint16_t b, int t, int x, int y) {
  static const uint8_t bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  int ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31;
  int br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
  int rn = ar * 255 + (br - ar) * t;
  int gn = ag * 255 + (bg - ag) * t;
  int bn = ab * 255 + (bb - ab) * t;
  int r = rn / 255, g = gn / 255, bl = bn / 255;
  int threshold = bayer[y & 3][x & 3];
  // Dither positive fractional parts upward; negative deltas already floor
  // correctly through C integer division toward zero for our small ranges.
  if (rn > 0 && (rn % 255) * 32 > 255 * (threshold * 2 + 1)) r++;
  if (gn > 0 && (gn % 255) * 32 > 255 * (threshold * 2 + 1)) g++;
  if (bn > 0 && (bn % 255) * 32 > 255 * (threshold * 2 + 1)) bl++;
  return (uint16_t)((r << 11) | (g << 5) | bl);
}

uint16_t bgAt(int y) {
  if (y < 0) y = 0;
  if (y > SCREEN_H - 1) y = SCREEN_H - 1;
  return mix565(bgTopNow, bgBotNow, y * 255 / (SCREEN_H - 1));
}
uint16_t heroAt(int y) {
  int t = (y - HERO_Y) * 255 / (HERO_H - 1);
  if (t < 0) t = 0;
  if (t > 255) t = 255;
  return mix565(heroTopNow, heroBottomNow, t);
}

UiTheme pickTheme(const CurrentWeather &cw) {
  WeatherKind k = weatherKindFromCode(cw.weatherCode);
  if (k == WK_CLEAR) {
    if (cw.isDay) return {col(0x206FC8), col(0x0D3B82), col(0xFFD166), col(0x0A2D64), col(0x153B64)};
    return {col(0x24376E), col(0x0C173C), col(0xAECBFF), col(0x0A1A42), col(0x172850)};
  }
  if (k == WK_PARTLY) {
    if (cw.isDay) return {col(0x246CA9), col(0x123E6B), col(0xFFD27A), col(0x0C355D), col(0x183A58)};
    return {col(0x263B72), col(0x0D193F), col(0xB6CEFF), col(0x0A1B46), col(0x18284F)};
  }
  if (k == WK_CLOUDY) return {col(0x48657D), col(0x1D3448), col(0xBFD5E6), col(0x1A3145), col(0x21384C)};
  if (k == WK_FOG) return {col(0x546D7C), col(0x223749), col(0xC7D8E0), col(0x1D3345), col(0x22394A)};
  if (k == WK_DRIZZLE) return {col(0x235F88), col(0x113453), col(0x6ADFFF), col(0x0B2C49), col(0x17364F)};
  if (k == WK_SLEET) return {col(0x2A6E94), col(0x153756), col(0xA6ECFF), col(0x10304D), col(0x193952)};
  if (k == WK_SNOW) return {col(0x3E7DA6), col(0x1B4769), col(0xD5F2FF), col(0x143956), col(0x1C3F58)};
  if (k == WK_THUNDER) return {col(0x423B78), col(0x1B1C43), col(0xFFE066), col(0x151537), col(0x252550)};
  // Rain and anything unrecognised gets the deep blue-ocean treatment.
  return {col(0x1D5D8C), col(0x0F2D4C), col(0x63DBFF), col(0x0A2540), col(0x172F49)};
}

void applyTheme() {
  if (gAeris.wx.dailyCount > 0) {
    currentTheme = pickTheme(gAeris.wx.current);
  } else {
    currentTheme = {col(0x1D5D8C), col(0x0F2D4C), C_GOLD, col(0x0A2540), col(0x172F49)};
  }
  uint16_t top = mix565(C_BASE_TOP, currentTheme.heroTop, 20);
  uint16_t bot = mix565(C_BASE_BOT, currentTheme.heroBottom, 15);
  bgTopNow = top;
  bgBotNow = bot;
  heroTopNow = currentTheme.heroTop;
  heroBottomNow = currentTheme.heroBottom;
  currentTheme.badge = mix565(C_CARD, currentTheme.accent, 32);
}

// ─────────────────────────────── fonts / text ─────────────────────────────
enum FontId : uint8_t { F_NONE = 0, F_HERO, F_HERO60, F_AQI, F_TITLE, F_VALUE, F_BODY, F_SMALL };
FontId currentFont = F_NONE;

void setFont(FontId f) {
  if (currentFont == f) return;
  if (currentFont != F_NONE) tft.unloadFont();
  const uint8_t *ptr = nullptr;
  switch (f) {
    case F_HERO:   ptr = FontHero; break;
    case F_HERO60: ptr = FontHero60; break;
    case F_AQI:    ptr = FontAqi; break;
    case F_TITLE:  ptr = FontTitle; break;
    case F_VALUE:  ptr = FontValue; break;
    case F_BODY:   ptr = FontBody; break;
    case F_SMALL:  ptr = FontSmall; break;
    default: break;
  }
  currentFont = F_NONE;
  if (ptr) {
    tft.loadFont(ptr);
    currentFont = f;
  }
}

int textW(const char *s, FontId f) {
  setFont(f);
  return tft.textWidth(s);
}

void txt(int x, int y, const char *s, FontId f, uint16_t fg, uint16_t bg) {
  setFont(f);
  tft.setTextColor(fg, bg);
  tft.setCursor(x, y);
  tft.print(s);
}

void txtRight(int right, int y, const char *s, FontId f, uint16_t fg, uint16_t bg) {
  txt(right - textW(s, f), y, s, f, fg, bg);
}

void txtCenter(int cx, int y, const char *s, FontId f, uint16_t fg, uint16_t bg) {
  txt(cx - textW(s, f) / 2, y, s, f, fg, bg);
}

int tracked(int x, int y, const char *s, FontId f, uint16_t fg, uint16_t bg, int spacing) {
  setFont(f);
  tft.setTextColor(fg, bg);
  while (*s) {
    char ch[2] = {*s++, 0};
    tft.setCursor(x, y);
    tft.print(ch);
    x += tft.textWidth(ch) + spacing;
  }
  return x;
}

String fitText(const String &text, FontId f, int maxW) {
  setFont(f);
  if (tft.textWidth(text.c_str()) <= maxW) return text;
  String t = text;
  for (;;) {
    // Remove one UTF-8 code point from the end, never half of one.
    if (t.length() == 0) return String("...");
    int len = t.length() - 1;
    while (len > 0 && ((uint8_t)t[len] & 0xC0) == 0x80) len--;
    t.remove(len);
    if (t.length() == 0) return String("...");
    String probe = t + "...";
    if (tft.textWidth(probe.c_str()) <= maxW) return probe;
  }
}

// ───────────────────────────── drawing primitives ─────────────────────────
void drawBackgroundBand(int y0, int y1) {
  uint16_t row[SCREEN_W];
  for (int y = y0; y < y1; y++) {
    int t = y * 255 / (SCREEN_H - 1);
    for (int x = 0; x < SCREEN_W; x++) {
      uint16_t c = mixDither(bgTopNow, bgBotNow, t, x, y);
      // TFT_eSPI's pushImage expects the pre-swapped byte order on ESP32.
      row[x] = (uint16_t)((c << 8) | (c >> 8));
    }
    tft.pushImage(0, y, SCREEN_W, 1, row);
  }
}

void drawBackground() {
  drawBackgroundBand(0, SCREEN_H);
}

void drawGradientRoundRect(int x, int y, int w, int h, int r, uint16_t top, uint16_t bot) {
  for (int yy = 0; yy < h; yy++) {
    int inset = 0;
    // Circle centres sit r pixels in from each corner. For a scanline above
    // the top arc centre, inset grows from r at the tangent to zero at y=r.
    float dy = -1.0f;
    if (yy < r) dy = (float)r - (float)yy - 0.5f;
    else if (yy >= h - r) dy = (float)(yy - (h - r)) + 0.5f;
    if (dy >= 0.0f) inset = (int)ceilf((float)r - sqrtf(max(0.0f, (float)r * r - dy * dy)));
    int width = w - inset * 2;
    if (width <= 0) continue;
    uint16_t c = mix565(top, bot, yy * 255 / (h - 1));
    tft.drawFastHLine(x + inset, y + yy, width, c);
  }
}

void drawCard(int x, int y, int w, int h, int r, uint16_t fill, uint16_t border) {
  tft.fillRoundRect(x, y, w, h, r, fill);
  tft.drawRoundRect(x, y, w, h, r, border);
}

void drawLogoMark(int cx, int cy, float sc, uint16_t color, uint16_t bg) {
  // A tiny orrery: orbited dot inside a ring.
  int r = (int)roundf(6.0f * sc);
  if (r < 3) r = 3;
  tft.drawCircle(cx, cy, r, bg);
  tft.drawCircle(cx, cy, r - 1, color);
  tft.fillCircle(cx, cy, max(1, (int)roundf(2.0f * sc)), color);
  tft.fillCircle(cx + r - 1, cy - r + 1, max(1, (int)roundf(1.7f * sc)), lighten(color, 80));
}

void drawDrop(int cx, int cy, float s, uint16_t color) {
  int r = max(1, (int)roundf(4.0f * s));
  int topY = cy - (int)roundf(4.0f * s);
  tft.fillTriangle(cx, topY, cx - r, cy + (int)roundf(1.5f * s), cx + r, cy + (int)roundf(1.5f * s), color);
  tft.fillCircle(cx, cy + (int)roundf(1.2f * s), r, color);
}
template <typename G>
void drawCloudShape(G &g, int cx, int cy, float sc, uint16_t color) {
  auto sx = [&](float v) { return cx + (int)roundf(v * sc); };
  auto sy = [&](float v) { return cy + (int)roundf(v * sc); };
  auto rr = [&](float v) { int r = (int)roundf(v * sc); return r < 1 ? 1 : r; };
  g.fillCircle(sx(-10), sy(2), rr(8.5f), color);
  g.fillCircle(sx(1), sy(-4), rr(11.5f), color);
  g.fillCircle(sx(12), sy(1), rr(8.0f), color);
  int x = sx(-19), y = sy(-1);
  int w = max(2, sx(20) - x), h = max(2, sy(11) - y);
  int rad = max(1, (int)roundf(6.0f * sc));
  if (rad * 2 > h) rad = h / 2;
  g.fillRoundRect(x, y, w, h, rad, color);
}

template <typename G>
void drawCloud(G &g, int cx, int cy, float sc, uint16_t mainCol, uint16_t shadeCol) {
  drawCloudShape(g, cx, cy + max(1, (int)roundf(1.8f * sc)), sc, shadeCol);
  drawCloudShape(g, cx, cy, sc, mainCol);
}

template <typename G>
void drawStar(G &g, int cx, int cy, float r, uint16_t color) {
  if (r < 1.0f) return;
  int ri = max(1, (int)roundf(r));
  g.drawFastHLine(cx - ri, cy, ri * 2 + 1, color);
  g.drawFastVLine(cx, cy - ri, ri * 2 + 1, color);
  if (ri >= 2) {
    g.drawLine(cx - ri + 1, cy - ri + 1, cx + ri - 1, cy + ri - 1, color);
    g.drawLine(cx + ri - 1, cy - ri + 1, cx - ri + 1, cy + ri - 1, color);
  }
}

// ──────────────────────────── weather glyphs ──────────────────────────────
// Coordinates are normalised to a 54 px illustration and scaled by size.
template <typename G>
void drawWeatherGlyph(G &g, int cx, int cy, int size, WeatherKind kind, bool isDay,
                      uint16_t accent, uint16_t bg, uint32_t tick, bool animated) {
  const float s = (float)size / 54.0f;
  const uint16_t cloudMain = col(0xE8F3FF);
  const uint16_t cloudShade = col(0x9CBBD8);
  const uint16_t moonCol = col(0xFFE6A6);
  const uint16_t snowCol = col(0xF4FCFF);
  const float phase = animated ? (float)(tick % 720) * 0.03f : 0.0f;
  // A slower source wave drives the cloud parallax; the faster phase above is
  // reserved for sun rays and twinkles. This gives a continuous float rather
  // than a twitchy sub-pixel wobble.
  const float drift = animated ? sinf(phase * 2.5f) * 3.2f : 0.0f;
  auto px = [&](float v) { return cx + (int)roundf(v * s); };
  auto py = [&](float v) { return cy + (int)roundf(v * s); };
  auto disc = [&](float x, float y, float r, uint16_t color) {
    int rr = (int)roundf(r * s);
    if (rr >= 1) g.fillCircle(px(x), py(y), rr, color);
  };
  auto stroke = [&](float x1, float y1, float x2, float y2, float wd, uint16_t color) {
    float width = wd * s;
    if (width < 1.0f) width = 1.0f;
    g.drawWideLine((float)px(x1), (float)py(y1), (float)px(x2), (float)py(y2), width, color);
  };

  if (kind == WK_CLEAR) {
    if (!isDay) {
      // Moonlight halo + crescent + a few quiet stars.
      g.fillCircle(cx, cy - 1, max(1, (int)roundf(17.0f * s)), mix565(bg, moonCol, 30));
      g.fillCircle(cx, cy - 1, max(1, (int)roundf(13.5f * s)), mix565(bg, moonCol, 48));
      disc(-2.5f, -1.5f, 10.0f, moonCol);
      g.fillCircle(px(2.4f), py(-4.2f), max(1, (int)roundf(8.8f * s)), bg);
      uint16_t starCol = lighten(accent, 160);
      float tw = animated ? (0.55f + 0.35f * sinf(phase * 1.7f)) : 0.82f;
      uint16_t sc = mix565(bg, starCol, (int)(tw * 255));
      drawStar(g, px(13.0f), py(-12.0f), 2.4f * s, sc);
      drawStar(g, px(16.0f), py(6.5f), 1.8f * s, sc);
      drawStar(g, px(-13.5f), py(12.5f), 1.5f * s, lighten(accent, 100));
    } else {
      disc(0, 0, 21.0f, mix565(bg, accent, 38));
      disc(0, 0, 17.0f, mix565(bg, accent, 70));
      float rot = animated ? phase * 0.55f : 0.0f;
      for (int i = 0; i < 8; i++) {
        float a = rot + i * (PI / 4.0f);
        float inner = (i % 2 == 0) ? 12.4f : 12.8f;
        float outer = (i % 2 == 0) ? 19.4f : 16.8f;
        stroke(cosf(a) * inner, sinf(a) * inner, cosf(a) * outer, sinf(a) * outer, (i % 2 == 0) ? 2.5f : 2.1f, lighten(accent, 30));
      }
      disc(0, 0, 11.5f, accent);
      g.fillCircle(px(-3), py(-3), max(1, (int)roundf(5.2f * s)), lighten(accent, 100));
    }
    return;
  }

  if (kind == WK_PARTLY) {
    if (isDay) {
      // Sun peeks out from behind a travelling cloud.
      disc(-9.0f, -9.0f, 12.5f, mix565(bg, accent, 55));
      float rot = animated ? phase * 0.35f : 0.0f;
      for (int i = 0; i < 6; i++) {
        float a = rot + i * (TWO_PI / 6.0f);
        stroke(-9 + cosf(a) * 11.8f, -9 + sinf(a) * 11.8f, -9 + cosf(a) * 15.0f, -9 + sinf(a) * 15.0f, 1.9f, lighten(accent, 20));
      }
      disc(-9.0f, -9.0f, 8.3f, accent);
      g.fillCircle(px(-11), py(-11), max(1, (int)roundf(3.1f * s)), lighten(accent, 90));
    } else {
      disc(-6.5f, -8.0f, 16.0f, mix565(bg, moonCol, 38));
      disc(-7.5f, -9.0f, 9.0f, moonCol);
      g.fillCircle(px(-3.3f), py(-11.6f), max(1, (int)roundf(7.8f * s)), mix565(bg, moonCol, 38));
      drawStar(g, px(-16.0f), py(-14.0f), 1.9f * s, lighten(accent, 110));
    }
    drawCloud(g, px(1.0f + drift), cy + (int)roundf(5.0f * s), s * 0.82f, cloudMain, cloudShade);
    return;
  }

  if (kind == WK_FOG) {
    drawCloud(g, px(drift * 0.4f), cy - (int)roundf(5.0f * s), s * 0.78f, cloudMain, cloudShade);
    uint16_t mist = lighten(accent, 35);
    float off = animated ? sinf(phase) * 2.2f : 0.0f;
    for (int i = 0; i < 3; i++) {
      float y = 5.5f + i * 5.2f;
      float len = (i == 1) ? 11.5f : 15.0f;
      float xo = ((i % 2 == 0) ? off : -off);
      int yy = py(y);
      g.fillRoundRect(px(-len + xo), yy - max(1, (int)roundf(1.1f * s)), max(2, (int)roundf(len * 2 * s)), max(1, (int)roundf(2.2f * s)), max(1, (int)roundf(1.1f * s)), mist);
    }
    return;
  }

  if (kind == WK_CLOUDY) {
    // Two clearly separated layers read as "overcast" at 44 px: a small cool
    // cloud floats behind and above the bright foreground cloud.
    drawCloud(g, px(-10.5f + drift * 0.30f), cy - (int)roundf(7.2f * s), s * 0.56f, lighten(cloudShade, 38), cloudShade);
    drawCloud(g, px(2.0f + drift * 0.80f), cy + (int)roundf(4.4f * s), s * 0.84f, cloudMain, cloudShade);
    return;
  }

  if (kind == WK_THUNDER) {
    uint16_t stormMain = col(0xC4D2EE);
    uint16_t stormShade = col(0x7182AD);
    if (animated && (tick % 23) < 2) {
      uint16_t glow = lighten(accent, 150);
      g.fillCircle(cx, py(-3), max(1, (int)roundf(25.0f * s)), mix565(bg, glow, (tick % 23 == 0) ? 70 : 34));
    }
    float cloudDrift = drift * 0.6f;
    drawCloud(g, px(cloudDrift), cy - (int)roundf(5.0f * s), s * 0.88f, stormMain, stormShade);
    uint16_t bolt = accent;
    stroke(cloudDrift + 2.0f, 3.0f, cloudDrift - 5.5f, 11.0f, 3.1f, bolt);
    stroke(cloudDrift - 5.5f, 11.0f, cloudDrift + 1.0f, 11.0f, 3.1f, bolt);
    stroke(cloudDrift + 1.0f, 11.0f, cloudDrift - 3.5f, 20.0f, 3.1f, lighten(bolt, 35));
    return;
  }

  if (kind == WK_SNOW) {
    float cloudDrift = drift * 0.45f;
    drawCloud(g, px(cloudDrift), cy - (int)roundf(6.0f * s), s * 0.82f, cloudMain, cloudShade);
    for (int i = 0; i < 4; i++) {
      float bx = -13.0f + i * 8.3f;
      float cycle = animated ? fmodf((float)(tick % 720) * 0.13f + i * 2.1f, 12.0f) : (2.0f + i * 2.4f);
      float sway = animated ? sinf(phase + i * 1.6f) * 1.4f : 0.0f;
      drawStar(g, px(bx + sway + cloudDrift), py(6.5f + cycle), 2.25f * s, snowCol);
    }
    return;
  }

  // Rain, drizzle and sleet all share a cloud with lighter precipitation.
  uint16_t cloudBase = (kind == WK_DRIZZLE) ? lighten(cloudShade, 6) : cloudMain;
  float cloudDrift = drift * 0.45f;
  drawCloud(g, px(cloudDrift), cy - (int)roundf(6.4f * s), s * 0.82f, cloudBase, cloudShade);
  uint16_t drops = (kind == WK_DRIZZLE) ? lighten(accent, 45) : lighten(accent, 25);
  const int count = (kind == WK_DRIZZLE) ? 4 : 4;
  for (int i = 0; i < count; i++) {
    float bx = -13.0f + i * 8.2f;
    float speed = (kind == WK_DRIZZLE) ? 0.21f : 0.34f;
    float cycle = animated ? fmodf((float)(tick % 720) * speed + i * 3.4f, 11.0f) : (2.6f + (i % 3) * 3.0f);
    float by = 6.0f + cycle;
    if (kind == WK_SLEET && (i % 2 == 1)) {
      drawStar(g, px(bx + cloudDrift + (animated ? sinf(phase + i) * 1.2f : 0.0f)), py(by), 1.9f * s, snowCol);
    } else if (kind == WK_DRIZZLE) {
      g.fillCircle(px(bx + cloudDrift), py(by), max(1, (int)roundf(1.45f * s)), drops);
    } else {
      stroke(cloudDrift + bx + 1.4f, by, cloudDrift + bx - 1.1f, by + 4.5f, 1.9f, drops);
    }
  }
}

// ───────────────────────────────── icons ──────────────────────────────────
void drawNavIcon(PageId page, int cx, int cy, uint16_t color) {
  switch (page) {
    case PAGE_NOW:
      tft.drawCircle(cx, cy - 1, 4, color);
      tft.fillCircle(cx, cy - 1, 2, color);
      tft.drawLine(cx - 8, cy + 4, cx + 8, cy + 4, color);
      tft.drawLine(cx - 4, cy + 6, cx + 4, cy + 6, color);
      tft.drawLine(cx, cy - 8, cx, cy - 6, color);
      tft.drawLine(cx - 6, cy - 5, cx - 5, cy - 4, color);
      tft.drawLine(cx + 6, cy - 5, cx + 5, cy - 4, color);
      break;
    case PAGE_HOURLY:
      tft.drawCircle(cx, cy, 7, color);
      tft.drawLine(cx, cy - 4, cx, cy, color);
      tft.drawLine(cx, cy, cx + 3, cy + 2, color);
      tft.fillCircle(cx, cy, 1, color);
      break;
    case PAGE_WEEK:
      tft.drawFastHLine(cx - 7, cy + 5, 15, color);
      tft.fillRoundRect(cx - 6, cy + 1, 3, 4, 1, color);
      tft.fillRoundRect(cx - 1, cy - 3, 3, 8, 1, color);
      tft.fillRoundRect(cx + 4, cy - 7, 3, 12, 1, color);
      break;
    case PAGE_AIR:
      tft.drawFastHLine(cx - 7, cy - 3, 11, color);
      tft.drawCircle(cx + 4, cy - 3, 3, color);
      tft.drawFastHLine(cx - 7, cy + 2, 14, color);
      tft.drawLine(cx + 6, cy + 1, cx + 8, cy + 3, color);
      tft.drawLine(cx + 8, cy + 3, cx + 6, cy + 5, color);
      tft.fillCircle(cx - 5, cy + 6, 1, color);
      break;
    case PAGE_SETTINGS:
      for (int i = 0; i < 3; i++) {
        int y = cy - 6 + i * 6;
        tft.drawFastHLine(cx - 7, y, 15, color);
        int knob = (i == 0) ? cx + 3 : (i == 1 ? cx - 3 : cx + 1);
        tft.fillCircle(knob, y, 2, color);
      }
      break;
    default: break;
  }
}

void drawCardIcon(int which, int cx, int cy, uint16_t color) {
  // icon badge backdrop is drawn by caller; these are tiny 14-16 px glyphs
  if (which == 0) {
    drawDrop(cx, cy - 1, 1.28f, color);
    tft.fillCircle(cx - 1, cy, 1, lighten(color, 110));
  } else if (which == 1) {
    tft.drawFastHLine(cx - 6, cy - 4, 8, color);
    tft.drawCircle(cx + 2, cy - 4, 2, color);
    tft.drawFastHLine(cx - 7, cy + 1, 12, color);
    tft.drawCircle(cx + 5, cy + 1, 2, color);
    tft.fillCircle(cx - 5, cy + 5, 1, color);
    tft.drawLine(cx - 1, cy + 5, cx + 2, cy + 5, color);
  } else {
    drawCloudShape(tft, cx - 1, cy - 2, 0.34f, color);
    drawDrop(cx + 1, cy + 4, 0.60f, color);
  }
}

// ──────────────────────────────── top bar ─────────────────────────────────
void statusInfo(const char *&label, uint16_t &color) {
  bool hasData = gAeris.wx.dailyCount > 0;
  if (gAeris.rt.loading) { label = "UPDATING"; color = C_AMBER; return; }
  if (!gAeris.rt.wifiConnected && !gAeris.rt.demoMode) { label = hasData ? "OFFLINE" : "SETUP"; color = C_CORAL; return; }
  if (gAeris.rt.hadFetchError && hasData) { label = "CACHED"; color = C_AMBER; return; }
  label = "LIVE";
  color = C_MINT;
}

void drawTopbar() {
  int mid = (int)bgAt(12);
  drawLogoMark(21, 15, 1.0f, currentTheme.accent, mid);
  int brandEnd = tracked(33, 2, "AERIS", F_TITLE, C_INK, (uint16_t)bgAt(13), 1);
  const char *statusLabel;
  uint16_t statusColor;
  statusInfo(statusLabel, statusColor);
  setFont(F_SMALL);
  int tw = tft.textWidth(statusLabel);
  int pillX = brandEnd + 9;
  int pillW = tw + 19;
  uint16_t pillBg = mix565((uint16_t)bgAt(15), statusColor, 34);
  tft.fillSmoothRoundRect(pillX, 7, pillW, 17, 8, pillBg, (uint16_t)bgAt(15));
  tft.fillCircle(pillX + 8, 15, 2, statusColor);
  txt(pillX + 13, 8, statusLabel, F_SMALL, lighten(statusColor, 125), pillBg);

  uint32_t now = time(nullptr) > 1700000000 ? (uint32_t)time(nullptr) : (gAeris.wx.fetchedAt ? gAeris.wx.fetchedAt + (millis() - gAeris.rt.lastFetchAttemptMs) / 1000 : 0);
  char clock[16] = "--:--";
  if (now) formatClock(now, gAeris.wx.utcOffsetSeconds, gAeris.cfg.use24h, clock, sizeof(clock));
  setFont(F_VALUE);
  int clockW = tft.textWidth(clock);
  int clockX = 308 - clockW;
  txt(clockX, 2, clock, F_VALUE, C_INK, (uint16_t)bgAt(12));

  int barsX = clockX - 27;
  int levels = 0;
  if (gAeris.rt.wifiConnected) {
    int rssi = WiFi.RSSI();
    levels = rssi > -55 ? 4 : rssi > -67 ? 3 : rssi > -78 ? 2 : 1;
  }
  for (int i = 0; i < 4; i++) {
    int h = 4 + i * 3;
    uint16_t bc = (i < levels) ? currentTheme.accent : mix565((uint16_t)bgAt(18), C_MUTED_DIM, 150);
    tft.fillRoundRect(barsX + i * 4, 23 - h, 3, h, 1, bc);
  }
}

void drawBottomNav(PageId active) {
  tft.fillRect(0, NAV_BASE_Y, SCREEN_W, SCREEN_H - NAV_BASE_Y, C_NAV_BASE);
  tft.drawFastHLine(0, NAV_BASE_Y, SCREEN_W, C_NAV_LINE);
  static const char *labels[PAGE_COUNT] = {"Today", "Hourly", "7 Days", "Air", "Settings"};
  for (int i = 0; i < PAGE_COUNT; i++) {
    int sx = NAV_X + i * NAV_SLOT;
    bool on = (i == (int)active);
    uint16_t fg = on ? C_NAV_DARK : C_MUTED;
    int pillX = sx + 2, pillW = NAV_SLOT - 4;
    if (on) tft.fillSmoothRoundRect(pillX, NAV_Y, pillW, NAV_H, 12, currentTheme.accent, C_NAV_BASE);
    drawNavIcon((PageId)i, sx + NAV_SLOT / 2, 211, fg);
    txtCenter(sx + NAV_SLOT / 2, 216, labels[i], F_SMALL, fg, on ? currentTheme.accent : C_NAV_BASE);
  }
}

// ─────────────────────────────── Today page ───────────────────────────────
void drawMetricCard(int y, const char *label, const char *value, const char *unit,
                    int iconIndex, uint16_t iconColor) {
  drawCard(CARD_X, y, CARD_W, CARD_H, 12, C_CARD, C_CARD_BRD);
  tft.fillCircle(CARD_X + 17, y + 24, 13, currentTheme.badge);
  drawCardIcon(iconIndex, CARD_X + 17, y + 24, iconColor);
  txt(CARD_X + 35, y + 5, label, F_SMALL, C_MUTED, C_CARD);
  int vx = CARD_X + 35;
  txt(vx, y + 21, value, F_VALUE, C_INK, C_CARD);
  if (unit && unit[0]) {
    int tw = textW(value, F_VALUE);
    txt(vx + tw + 4, y + 27, unit, F_SMALL, C_MUTED, C_CARD);
  }
}

void drawHeroOrbBase() {
  uint16_t ring = currentTheme.accent;
  uint16_t outerGlow = mix565(heroAt(ORB_CY), ring, 90);
  tft.fillCircle(ORB_CX, ORB_CY, ORB_RO, outerGlow);
  tft.fillCircle(ORB_CX, ORB_CY, ORB_RO - 1, ring);
  tft.fillCircle(ORB_CX, ORB_CY, ORB_RI, currentTheme.orbFill);
}

// Build a complete 45x45 frame in RAM before copying it to the glass. Redrawing
// the orb directly on the panel exposes intermediate erase/draw stages to the
// eye (and to a camera): moving clouds appeared as flashes or half icons. A
// buffered copy replaces the previous illustration with a finished one, so the
// animation stays crisp at 10 fps.
bool drawHeroWeatherBuffered(uint32_t tick, bool animated) {
  CurrentWeather &cw = gAeris.wx.current;
  orbCanvas.clear(currentTheme.orbFill);
  drawWeatherGlyph(orbCanvas, ORB_RI, ORB_RI, 44, weatherKindFromCode(cw.weatherCode), cw.isDay != 0,
                   currentTheme.accent, currentTheme.orbFill, tick, animated);
  orbCanvas.present(tft, ORB_CX, ORB_CY);
  return true;
}

void drawNow() {
  CurrentWeather &cw = gAeris.wx.current;
  char buffer[128], num[24];
  const bool metric = gAeris.cfg.metric != 0;

  drawGradientRoundRect(HERO_X, HERO_Y, HERO_W, HERO_H, HERO_R, heroTopNow, heroBottomNow);
  tft.drawRoundRect(HERO_X, HERO_Y, HERO_W, HERO_H, HERO_R, mix565(heroTopNow, C_WHITE, 26));

  String city = gAeris.cfg.place[0] ? String(gAeris.cfg.place) : String("Local weather");
  city = fitText(city, F_BODY, 103);
  txt(22, 37, city.c_str(), F_BODY, C_INK, heroAt(48));

  uint32_t localNow = cw.time + (uint32_t)gAeris.wx.utcOffsetSeconds;
  formatShortDate(localNow, buffer, sizeof(buffer));
  txt(22, 55, buffer, F_SMALL, mix565(heroAt(63), C_WHITE, 108), heroAt(63));

  drawHeroOrbBase();
  drawHeroWeatherBuffered(gAeris.rt.animTick, true);

  formatTemp(num, sizeof(num), cw.temperatureC, metric, false);
  FontId heroFont = F_HERO;
  int tempTop = 140 - 76;
  bool handDegree = false;
  char heroDigits[24];
  strlcpy(heroDigits, num, sizeof(heroDigits));
  if (textW(num, F_HERO) <= 117) {
    heroFont = F_HERO; tempTop = 140 - 76;
  } else if (textW(num, F_HERO60) <= 117) {
    heroFont = F_HERO60; tempTop = 140 - 60;
  } else {
    // Rare extreme (three digits): drop the font's degree glyph and draw a
    // crisp ring by hand so the numeral still fits beside the weather orb.
    int len = strlen(heroDigits);
    if (len >= 2 && (uint8_t)heroDigits[len - 2] == 0xC2 && (uint8_t)heroDigits[len - 1] == 0xB0) heroDigits[len - 2] = 0;
    handDegree = true;
    heroFont = F_HERO60; tempTop = 140 - 60;
    if (textW(heroDigits, F_HERO60) > 117) { heroFont = F_TITLE; tempTop = 140 - 24; }
  }
  txt(16, tempTop, heroDigits, heroFont, C_WHITE, heroAt(tempTop + 35));
  if (handDegree) {
    int dx = 16 + textW(heroDigits, heroFont) + 7;
    int dy = tempTop + (heroFont == F_HERO60 ? 20 : 6);
    tft.drawCircle(dx, dy, 4, C_WHITE);
    tft.fillCircle(dx, dy, 1, heroAt(dy));
  }

  txt(22, 141, weatherLabel(cw.weatherCode), F_BODY, C_INK, heroAt(151));
  char feels[16], hi[16], lo[16];
  formatTemp(feels, sizeof(feels), cw.apparentC, metric, false);
  formatTemp(hi, sizeof(hi), gAeris.wx.daily[0].tempMaxC, metric, false);
  formatTemp(lo, sizeof(lo), gAeris.wx.daily[0].tempMinC, metric, false);
  snprintf(buffer, sizeof(buffer), "Feels %s   H %s  L %s", feels, hi, lo);
  txt(22, 163, buffer, F_SMALL, mix565(heroAt(171), C_WHITE, 140), heroAt(171));

  snprintf(buffer, sizeof(buffer), "%d", cw.humidity);
  drawMetricCard(34, "HUMIDITY", buffer, "%", 0, col(0x70DFFF));
  snprintf(buffer, sizeof(buffer), "%d", (int)lroundf(toDisplayWind(cw.windKph, metric)));
  drawMetricCard(88, "WIND", buffer, windUnit(metric), 1, col(0x7BEBC8));
  snprintf(buffer, sizeof(buffer), "%d", gAeris.wx.hourlyCount ? gAeris.wx.hourly[0].precipProbability : gAeris.wx.daily[0].precipProbability);
  drawMetricCard(142, "PRECIP", buffer, "%", 2, col(0x8DBBFF));

  if (gAeris.rt.noticeUntil && (int32_t)(millis() - gAeris.rt.noticeUntil) < 0) {
    setFont(F_SMALL);
    String msg = fitText(String(gAeris.rt.notice), F_SMALL, 286);
    int w = tft.textWidth(msg.c_str()) + 20;
    int x = (SCREEN_W - w) / 2;
    tft.fillSmoothRoundRect(x, 178, w, 17, 8, mix565(C_CARD, C_AMBER, 35), heroBottomNow);
    txt(x + 10, 180, msg.c_str(), F_SMALL, lighten(C_AMBER, 100), mix565(C_CARD, C_AMBER, 35));
  }
}

} // namespace

namespace {

// ─────────────────────── onboarding / transitional UI ─────────────────────
void drawBrandOnboarding(const char *pill, uint16_t pillCol) {
  int mid = (int)bgAt(12);
  drawLogoMark(21, 15, 1.0f, currentTheme.accent, mid);
  tracked(33, 2, "AERIS", F_TITLE, C_INK, (uint16_t)bgAt(13), 1);
  int tw = textW(pill, F_SMALL);
  int w = tw + 19;
  uint16_t bgc = mix565((uint16_t)bgAt(15), pillCol, 34);
  tft.fillSmoothRoundRect(308 - w, 7, w, 17, 8, bgc, (uint16_t)bgAt(15));
  tft.fillCircle(308 - w + 8, 15, 2, pillCol);
  txt(308 - w + 13, 8, pill, F_SMALL, lighten(pillCol, 125), bgc);
}

void drawOnboardingLogo(int cx, int cy, float s) {
  uint16_t a = currentTheme.accent;
  uint16_t bg = bgAt(cy);
  tft.fillCircle(cx, cy, (int)roundf(48 * s), mix565(bg, a, 26));
  tft.fillCircle(cx, cy, (int)roundf(38 * s), mix565(bg, a, 48));
  tft.fillCircle(cx, cy, (int)roundf(31 * s), mix565(bg, a, 90));
  tft.fillCircle(cx, cy, (int)roundf(29 * s), bgAt(cy + 20));
  tft.drawCircle(cx, cy, (int)roundf(25 * s), a);
  tft.drawCircle(cx, cy, (int)roundf(24 * s), lighten(a, 60));
  // An abstract rising sun inside our orbit mark.
  tft.fillCircle(cx, cy + (int)roundf(3 * s), (int)roundf(10 * s), a);
  tft.fillCircle(cx - (int)roundf(3 * s), cy - (int)roundf(2 * s), (int)roundf(5 * s), lighten(a, 100));
  tft.fillRoundRect(cx - (int)roundf(17 * s), cy + (int)roundf(6 * s), (int)roundf(34 * s), (int)roundf(4 * s), 2, bgAt(cy + 20));
  tft.fillCircle(cx + (int)roundf(25 * s), cy - (int)roundf(8 * s), max(2, (int)roundf(3.5f * s)), lighten(a, 55));
}

void drawCalibrationTargetInternal(uint8_t index) {
  static const int tx[4] = {32, 288, 288, 32};
  static const int ty[4] = {63, 63, 195, 195};
  char buf[40];
  applyTheme();
  drawBackground();
  txtCenter(160, 8, "Touch calibration", F_TITLE, C_INK, (uint16_t)bgAt(20));
  snprintf(buf, sizeof(buf), "Point %u of 4 - hold the cross centre", (unsigned)(index + 1));
  txtCenter(160, 31, buf, F_SMALL, C_MUTED, (uint16_t)bgAt(40));
  // Show the remaining points faintly so the path is predictable.
  for (int i = 0; i < 4; i++) {
    if (i == index) continue;
    tft.drawCircle(tx[i], ty[i], 8, mix565((uint16_t)bgAt(ty[i]), C_MUTED_DIM, 150));
    tft.fillCircle(tx[i], ty[i], 1, C_MUTED_DIM);
  }
  int x = tx[index], y = ty[index];
  uint16_t bgHere = bgAt(y);
  tft.drawCircle(x, y, 24, mix565(bgHere, currentTheme.accent, 95));
  tft.drawCircle(x, y, 16, currentTheme.accent);
  tft.drawCircle(x, y, 15, currentTheme.accent);
  tft.drawFastHLine(x - 22, y, 45, lighten(currentTheme.accent, 50));
  tft.drawFastVLine(x, y - 22, 45, lighten(currentTheme.accent, 50));
  tft.fillCircle(x, y, 5, currentTheme.accent);
  tft.fillCircle(x, y, 2, C_INK);
  txtCenter(160, 216, "Your calibration is saved on this device", F_SMALL, C_MUTED, (uint16_t)bgAt(226));
  // progress pips
  for (int i = 0; i < 4; i++) {
    int px = 160 - 27 + i * 18;
    if (i < index) tft.fillRoundRect(px - 5, 18, 10, 3, 1, currentTheme.accent);
    else if (i == index) tft.fillRoundRect(px - 7, 18, 14, 3, 1, lighten(currentTheme.accent, 80));
    else tft.fillRoundRect(px - 5, 18, 10, 3, 1, C_CARD_BRD);
  }
}

} // namespace

// ───────────────────────────── public UI API ──────────────────────────────
namespace {
void drawHourly();
void drawWeek();
void drawAir();
void drawSettings();
void drawLightingCard();
}

void UI::begin() {
  currentFont = F_NONE;
  tft.setTextWrap(false);
  applyTheme();
}

void UI::setBacklightPwm(uint8_t value) {
  static bool attached = false;
  if (!attached) {
    // ESP32 Arduino core 3.x LEDC API. GPIO 21 is TFT_BL on the CYD.
    // TFT_eSPI's init briefly drives it high for full illumination; attaching
    // LEDC immediately afterwards hands the pin to hardware PWM.
    static_assert(BACKLIGHT_GPIO == 21, "AERIS targets GPIO 21 backlight");
    attached = ledcAttach(21, 5000, 8);
    if (!attached) Serial.println("[light] ERROR: ledcAttach(21,5000,8) failed");
  }
  if (attached) ledcWrite(21, value);
}

void UI::drawBoot() {
  applyTheme();
  drawBackground();
  drawOnboardingLogo(160, 86, 1.0f);
  const char *brand = "AERIS";
  setFont(F_TITLE);
  int spacing = 4;
  int total = 0;
  for (const char *p = brand; *p; p++) {
    char one[2] = {*p, 0};
    total += tft.textWidth(one) + spacing;
  }
  total -= spacing;
  tracked((SCREEN_W - total) / 2, 137, brand, F_TITLE, C_INK, (uint16_t)bgAt(150), spacing);
  txtCenter(160, 168, "YOUR SKY, AT A GLANCE", F_SMALL, C_MUTED, (uint16_t)bgAt(178));
  int dots = (int)((millis() / 230) % 4);
  char line[32] = "Waking the station";
  for (int i = 0; i < dots; i++) strcat(line, ".");
  txtCenter(160, 199, line, F_SMALL, currentTheme.accent, (uint16_t)bgAt(208));
}

void UI::drawConnecting(const char *ssid, uint8_t percent) {
  applyTheme();
  drawBackground();
  drawBrandOnboarding("CONNECTING", C_AMBER);
  uint16_t bgc = bgAt(70);
  tft.fillCircle(160, 76, 38, mix565(bgc, currentTheme.accent, 28));
  tft.fillCircle(160, 76, 30, mix565(bgc, currentTheme.accent, 55));
  tft.fillCircle(160, 76, 26, bgAt(84));
  tft.drawCircle(160, 76, 22, currentTheme.accent);
  tft.drawCircle(160, 76, 21, lighten(currentTheme.accent, 55));
  // three little ascending signal arcs
  for (int i = 0; i < 3; i++) {
    int r = 6 + i * 6;
    uint16_t c = (i <= (percent / 35)) ? lighten(currentTheme.accent, 45) : C_MUTED_DIM;
    tft.drawArc(160, 81, r + 1, r, 225, 315, c, bgAt(84), true);
  }
  tft.fillCircle(160, 81, 2, currentTheme.accent);
  txtCenter(160, 122, "Joining your Wi-Fi", F_BODY, C_INK, (uint16_t)bgAt(132));
  String name = fitText(String(ssid), F_BODY, 272);
  txtCenter(160, 143, name.c_str(), F_BODY, currentTheme.accent, (uint16_t)bgAt(153));
  int x = 48, y = 181, w = 224, h = 6;
  tft.fillRoundRect(x, y, w, h, 3, mix565((uint16_t)bgAt(184), C_CARD_BRD, 190));
  if (percent > 0) {
    int fill = max(6, w * constrain((int)percent, 0, 100) / 100);
    tft.fillRoundRect(x, y, fill, h, 3, currentTheme.accent);
  }
  char msg[40];
  snprintf(msg, sizeof(msg), "Securing a connection%s", percent > 65 ? " - almost there" : "...");
  txtCenter(160, 199, msg, F_SMALL, C_MUTED, (uint16_t)bgAt(208));
}

void UI::drawLoading(const char *headline) {
  applyTheme();
  drawBackground();
  drawBrandOnboarding("SYNCING", C_AQUA);
  drawOnboardingLogo(160, 88, 0.82f);
  // Static orbital ticks around the mark; the main loop may repaint this screen.
  for (int i = 0; i < 10; i++) {
    float a = i * TWO_PI / 10.0f + ((float)(millis() % 2000) / 2000.0f) * 0.25f;
    int px = 160 + (int)lroundf(cosf(a) * 57.0f);
    int py = 88 + (int)lroundf(sinf(a) * 57.0f);
    tft.fillCircle(px, py, i == 0 ? 2 : 1, i < 3 ? currentTheme.accent : mix565((uint16_t)bgAt(py), C_MUTED_DIM, 150));
  }
  txtCenter(160, 145, headline ? headline : "Updating forecast", F_TITLE, C_INK, (uint16_t)bgAt(155));
  txtCenter(160, 177, "Listening to the atmosphere...", F_SMALL, C_MUTED, (uint16_t)bgAt(187));
  txtCenter(160, 207, "OPEN-METEO  /  LIVE CONDITIONS", F_SMALL, currentTheme.accent, (uint16_t)bgAt(216));
}

void UI::drawSetupPortal(const char *apSsid) {
  applyTheme();
  drawBackground();
  drawBrandOnboarding("SETUP MODE", C_GOLD);
  txt(16, 39, "Let's get you online", F_TITLE, C_INK, (uint16_t)bgAt(50));

  drawCard(10, 74, 300, 72, 16, C_CARD, C_CARD_BRD);
  tft.fillCircle(30, 92, 11, currentTheme.badge);
  txtCenter(30, 84, "1", F_SMALL, currentTheme.accent, currentTheme.badge);
  txt(48, 81, "JOIN THIS WI-FI NETWORK", F_SMALL, C_MUTED, C_CARD);
  String ssidFit = fitText(String(apSsid), F_BODY, 247);
  txt(48, 96, ssidFit.c_str(), F_BODY, lighten(currentTheme.accent, 45), C_CARD);
  txt(48, 122, "Password:  " PORTAL_PASSWORD, F_SMALL, C_INK_SOFT, C_CARD);

  drawCard(10, 152, 300, 58, 16, C_CARD, C_CARD_BRD);
  tft.fillCircle(30, 170, 11, currentTheme.badge);
  txtCenter(30, 162, "2", F_SMALL, currentTheme.accent, currentTheme.badge);
  txt(48, 158, "THEN OPEN THIS ADDRESS", F_SMALL, C_MUTED, C_CARD);
  txt(48, 173, PORTAL_IP, F_VALUE, lighten(currentTheme.accent, 45), C_CARD);
  txt(48, 190, "The page usually opens by itself.", F_SMALL, C_MUTED, C_CARD);

  txtCenter(160, 219, "Tap Save when ready. AERIS does the rest.", F_SMALL, C_MUTED, (uint16_t)bgAt(229));
}

void UI::drawEmptyError(const char *message) {
  applyTheme();
  drawBackground();
  drawBrandOnboarding("STANDBY", C_AMBER);
  drawOnboardingLogo(160, 82, 0.74f);
  txtCenter(160, 137, "No forecast yet", F_TITLE, C_INK, (uint16_t)bgAt(146));
  String msg = fitText(String(message ? message : "Connect to Wi-Fi to fetch weather."), F_SMALL, 274);
  txtCenter(160, 167, msg.c_str(), F_SMALL, C_MUTED, (uint16_t)bgAt(177));
  txtCenter(160, 183, "Check Wi-Fi and tap below to retry.", F_SMALL, C_MUTED, (uint16_t)bgAt(193));
  drawCard(70, 202, 180, 30, 12, C_CARD, C_CARD_BRD);
  txtCenter(160, 206, "Tap to open setup", F_BODY, currentTheme.accent, C_CARD);
}

void UI::drawPage(PageId page) {
  applyTheme();
  drawBackground();
  drawTopbar();
  switch (page) {
    case PAGE_NOW: drawNow(); break;
    case PAGE_HOURLY: drawHourly(); break;
    case PAGE_WEEK: drawWeek(); break;
    case PAGE_AIR: drawAir(); break;
    case PAGE_SETTINGS: drawSettings(); break;
    default: break;
  }
  drawBottomNav(page);
  gAeris.rt.lastRenderMs = millis();
}

void UI::refreshTopbar() {
  applyTheme();
  drawBackgroundBand(0, 32);
  drawTopbar();
}

void UI::refreshLightingControl() {
  applyTheme();
  drawLightingCard();
}

void UI::animateNow() {
  if (gAeris.wx.dailyCount == 0) return;
  gAeris.rt.animTick++;
  drawHeroWeatherBuffered(gAeris.rt.animTick, true);
}

int UI::navHit(int x, int y) {
  if (y < 196 || x < NAV_X || x >= NAV_X + NAV_W) return -1;
  int idx = (x - NAV_X) / NAV_SLOT;
  if (idx < 0 || idx >= PAGE_COUNT) return -1;
  return idx;
}

int UI::hourIndexAt(int x, int y) {
  int n = gAeris.wx.hourlyCount;
  if (n < 2) return -1;
  if (x < CHART_X || x > CHART_X + CHART_W || y < CHART_Y || y > CHART_Y + CHART_H) return -1;
  float fi = (float)(constrain(x, CHART_L, CHART_R) - CHART_L) * (n - 1) / (float)(CHART_R - CHART_L);
  int idx = (int)lroundf(fi);
  return constrain(idx, 0, n - 1);
}

SettingsAction UI::settingsActionAt(int x, int y) {
  auto inside = [&](int rx, int ry, int rw, int rh) { return x >= rx && x < rx + rw && y >= ry && y < ry + rh; };
  if (inside(SET_COL_X[0], SET_TOP_Y, SET_CARD_W, SET_TOP_H)) return SA_UNITS;
  if (inside(SET_COL_X[1], SET_TOP_Y, SET_CARD_W, SET_TOP_H)) return SA_CLOCK;
  // Whole Auto-Dim row is touchable, not just the small switch graphic.
  if (inside(LIGHT_X, LIGHT_Y, LIGHT_W, 25)) return SA_AUTO_DIM;
  // Slider hit area includes the knob and generous vertical padding.
  if (inside(LIGHT_X, LIGHT_Y + 26, LIGHT_W, LIGHT_H - 26)) return SA_NIGHT_SLIDER;
  for (int i = 0; i < 3; i++) {
    if (inside(ACTION_X[i], ACTION_Y, ACTION_W[i], ACTION_H)) return (SettingsAction)(SA_REFRESH + i);
  }
  return SA_NONE;
}

uint8_t UI::nightBrightnessAt(int x) {
  float t = (float)(constrain(x, SLIDER_XMIN, SLIDER_XMAX) - SLIDER_XMIN) / (float)(SLIDER_XMAX - SLIDER_XMIN);
  return (uint8_t)constrain((int)lroundf(NIGHT_PCT_MIN + t * (NIGHT_PCT_MAX - NIGHT_PCT_MIN)), NIGHT_PCT_MIN, NIGHT_PCT_MAX);
}

void UI::drawCalibrationTarget(uint8_t index, uint16_t rawX, uint16_t rawY) {
  (void)rawX; (void)rawY;
  drawCalibrationTargetInternal(index);
}

void UI::drawCalibrationDone(bool success) {
  applyTheme();
  drawBackground();
  uint16_t accent = success ? C_MINT : C_CORAL;
  uint16_t bgc = bgAt(80);
  tft.fillCircle(160, 80, 43, mix565(bgc, accent, 40));
  tft.fillCircle(160, 80, 32, mix565(bgc, accent, 70));
  tft.fillCircle(160, 80, 27, bgc);
  tft.drawCircle(160, 80, 23, accent);
  if (success) {
    tft.drawLine(149, 80, 157, 88, accent);
    tft.drawLine(150, 80, 157, 87, accent);
    tft.drawLine(157, 88, 172, 72, accent);
    tft.drawLine(157, 89, 173, 73, accent);
    txtCenter(160, 134, "Touch calibrated", F_TITLE, C_INK, (uint16_t)bgAt(146));
    txtCenter(160, 169, "Your taps are now tuned to this display.", F_SMALL, C_MUTED, (uint16_t)bgAt(180));
  } else {
    tft.drawLine(152, 72, 168, 88, accent);
    tft.drawLine(168, 72, 152, 88, accent);
    txtCenter(160, 134, "Calibration needs another go", F_BODY, C_INK, (uint16_t)bgAt(146));
    txtCenter(160, 169, "Try again from Settings and hold each cross.", F_SMALL, C_MUTED, (uint16_t)bgAt(180));
  }
}
namespace {

// ─────────────────────────────── Hourly page ──────────────────────────────
struct ChartScale {
  float lo, hi;
};

ChartScale hourlyScale() {
  int n = gAeris.wx.hourlyCount;
  float lo = gAeris.wx.hourly[0].temperatureC, hi = lo;
  for (int i = 1; i < n; i++) {
    lo = min(lo, gAeris.wx.hourly[i].temperatureC);
    hi = max(hi, gAeris.wx.hourly[i].temperatureC);
  }
  float span = hi - lo;
  if (span < 1.0f) span = 1.0f;
  float pad = span * 0.16f;
  return {lo - pad, hi + pad};
}

int hourlyX(int i) {
  int n = gAeris.wx.hourlyCount;
  if (n <= 1) return CHART_L;
  return CHART_L + (int)lroundf((float)i * (CHART_R - CHART_L) / (float)(n - 1));
}

int hourlyY(float tempC, ChartScale sc) {
  float t = (tempC - sc.lo) / (sc.hi - sc.lo);
  if (t < 0) t = 0;
  if (t > 1) t = 1;
  return CHART_B - (int)lroundf(t * (CHART_B - CHART_T));
}

void drawHourly() {
  int n = gAeris.wx.hourlyCount;
  const bool metric = gAeris.cfg.metric != 0;
  char buffer[128], timeText[24];
  txt(14, 33, "Next 24 hours", F_TITLE, C_INK, (uint16_t)bgAt(45));
  txtRight(307, 40, "Tap to explore", F_SMALL, C_MUTED, (uint16_t)bgAt(46));

  drawCard(CHART_X, CHART_Y, CHART_W, CHART_H, 16, C_CARD, C_CARD_BRD);
  txt(CHART_X + 12, 67, "TEMPERATURE", F_SMALL, C_MUTED, C_CARD);
  txtRight(CHART_X + CHART_W - 12, 67, "RAIN CHANCE", F_SMALL, C_MUTED, C_CARD);

  ChartScale sc = hourlyScale();
  uint16_t grid = mix565(C_CARD, C_CARD_BRD, 140);
  tft.drawFastHLine(CHART_L, CHART_T, CHART_R - CHART_L + 1, grid);
  tft.drawFastHLine(CHART_L, (CHART_T + CHART_B) / 2, CHART_R - CHART_L + 1, mix565(C_CARD, C_CARD_BRD, 70));
  tft.drawFastHLine(CHART_L, CHART_B, CHART_R - CHART_L + 1, grid);
  if (n < 2) return;

  // Soft area gradient beneath the temperature polyline.
  uint16_t areaTop = mix565(C_CARD, currentTheme.accent, 100);
  for (int x = CHART_L; x <= CHART_R; x++) {
    float fi = (float)(x - CHART_L) * (n - 1) / (float)(CHART_R - CHART_L);
    int i0 = (int)fi;
    if (i0 >= n - 1) i0 = n - 2;
    float fr = fi - i0;
    float temp = gAeris.wx.hourly[i0].temperatureC + (gAeris.wx.hourly[i0 + 1].temperatureC - gAeris.wx.hourly[i0].temperatureC) * fr;
    int yTop = hourlyY(temp, sc);
    int span = CHART_B - yTop + 1;
    for (int y = yTop; y <= CHART_B; y++) {
      int f = (y - yTop) * 225 / max(1, span);
      uint16_t c = mix565(areaTop, C_CARD, f);
      tft.drawPixel(x, y, c);
    }
  }

  // Hourly precipitation probability as a little bar chart underneath the curve.
  for (int i = 0; i < n; i++) {
    int prob = constrain((int)gAeris.wx.hourly[i].precipProbability, 0, 100);
    if (prob <= 0) continue;
    int h = max(1, (int)lroundf(prob * 12.0f / 100.0f));
    int x = hourlyX(i);
    uint16_t bc = mix565(mix565(C_CARD, C_BLUE, 120), C_AQUA, prob * 135 / 100);
    tft.fillRoundRect(x - 2, CHART_BAR_BASE - h + 1, 5, h, 2, bc);
  }

  // Selected-hour hairline, temperature line, then the focus point.
  int sel = constrain((int)gAeris.rt.selectedHour, 0, n - 1);
  int sx = hourlyX(sel);
  int sy = hourlyY(gAeris.wx.hourly[sel].temperatureC, sc);
  tft.drawFastVLine(sx, sy, CHART_B - sy, mix565(C_CARD, currentTheme.accent, 115));
  uint16_t lineColor = mix565(currentTheme.accent, C_WHITE, 90);
  for (int i = 0; i < n - 1; i++) {
    int x1 = hourlyX(i), x2 = hourlyX(i + 1);
    int y1 = hourlyY(gAeris.wx.hourly[i].temperatureC, sc);
    int y2 = hourlyY(gAeris.wx.hourly[i + 1].temperatureC, sc);
    tft.drawWideLine(x1, y1, x2, y2, 2.1f, lineColor);
  }
  tft.fillCircle(sx, sy, 5, C_CARD);
  tft.fillCircle(sx, sy, 4, currentTheme.accent);
  tft.fillCircle(sx, sy, 1, C_CARD);

  // Selection details.
  HourForecast &h = gAeris.wx.hourly[sel];
  drawCard(10, 154, 300, 40, 14, C_CARD, mix565(C_CARD_BRD, currentTheme.accent, 42));
  if (sel == 0) snprintf(timeText, sizeof(timeText), "NOW");
  else formatShortTime(h.time, gAeris.wx.utcOffsetSeconds, gAeris.cfg.use24h, timeText, sizeof(timeText));
  int tw = textW(timeText, F_SMALL);
  int pillW = max(32, tw + 16);
  tft.fillRoundRect(16, 160, pillW, 28, 9, currentTheme.accent);
  txtCenter(16 + pillW / 2, 165, timeText, F_SMALL, C_NAV_DARK, currentTheme.accent);

  int x = 16 + pillW + 9;
  formatTemp(buffer, sizeof(buffer), h.temperatureC, metric, false);
  txt(x, 154, buffer, F_VALUE, C_INK, C_CARD);
  x += textW(buffer, F_VALUE) + 8;
  String condition = fitText(String(weatherLabel(h.weatherCode)), F_BODY, 302 - x);
  txt(x, 156, condition.c_str(), F_BODY, C_INK, C_CARD);

  char hum[16], wind[24], rain[16];
  snprintf(hum, sizeof(hum), "%d%%", h.humidity);
  formatWind(wind, sizeof(wind), h.windKph, metric);
  snprintf(rain, sizeof(rain), "%d%%", h.precipProbability);
  snprintf(buffer, sizeof(buffer), "Hum %s  Wind %s  Rain %s", hum, wind, rain);
  x = 16 + pillW + 9;
  String details = fitText(String(buffer), F_SMALL, 302 - x);
  txt(x, 175, details.c_str(), F_SMALL, C_MUTED, C_CARD);
}

// ─────────────────────────────── 7-day page ───────────────────────────────
constexpr int WEEK_TOP = 61;
constexpr int WEEK_ROW = 19;
constexpr int WEEK_BAR_X = 155;
constexpr int WEEK_BAR_W = 98;

uint16_t tempScaleColor(float t) {
  // t: 0 very cold .. 1 very warm. Ice blue -> aqua -> gold -> coral.
  if (t < 0.34f) return mix565(col(0x5AB9FF), col(0x63E6C1), (int)(t / 0.34f * 255));
  if (t < 0.67f) return mix565(col(0x63E6C1), col(0xFFD166), (int)((t - 0.34f) / 0.33f * 255));
  return mix565(col(0xFFD166), col(0xFF836C), (int)((t - 0.67f) / 0.33f * 255));
}

void drawWeek() {
  const bool metric = gAeris.cfg.metric != 0;
  int n = gAeris.wx.dailyCount;
  char buffer[64];
  txt(14, 33, "7-day outlook", F_TITLE, C_INK, (uint16_t)bgAt(45));
  float weekHi = gAeris.wx.daily[0].tempMaxC, weekLo = gAeris.wx.daily[0].tempMinC;
  for (int i = 1; i < n; i++) {
    weekHi = max(weekHi, gAeris.wx.daily[i].tempMaxC);
    weekLo = min(weekLo, gAeris.wx.daily[i].tempMinC);
  }
  snprintf(buffer, sizeof(buffer), "High %d°  Low %d°", (int)lroundf(toDisplayTemp(weekHi, metric)), (int)lroundf(toDisplayTemp(weekLo, metric)));
  txtRight(307, 40, buffer, F_SMALL, C_MUTED, (uint16_t)bgAt(46));

  for (int i = 0; i < n; i++) {
    DayForecast &d = gAeris.wx.daily[i];
    int y = WEEK_TOP + i * WEEK_ROW;
    bool today = i == 0;
    int cy = y + 9;
    if (today) {
      uint16_t rowBg = mix565((uint16_t)bgAt(cy), currentTheme.accent, 26);
      tft.fillSmoothRoundRect(10, y, 300, WEEK_ROW - 1, 8, rowBg, (uint16_t)bgAt(cy));
    }
    uint16_t rowBg = today ? mix565((uint16_t)bgAt(cy), currentTheme.accent, 26) : (uint16_t)bgAt(cy);
    uint16_t primary = today ? C_INK : lighten(C_INK_SOFT, 6);
    // Open-Meteo's unix timestamps are true UTC instants; shift to local wall
    // time before deriving the weekday (matters for positive UTC offsets).
    formatDayLabel(d.date + (uint32_t)gAeris.wx.utcOffsetSeconds, today, buffer, sizeof(buffer));
    txt(18, y + 1, buffer, F_SMALL, primary, rowBg);
    bool iconDay = true;
    if (today && gAeris.wx.hourlyCount) iconDay = gAeris.wx.hourly[0].isDay != 0;
    drawWeatherGlyph(tft, 81, cy, 18, weatherKindFromCode(d.weatherCode), iconDay, currentTheme.accent, rowBg, 0, false);
    snprintf(buffer, sizeof(buffer), "%d%%", d.precipProbability);
    txt(104, y + 1, buffer, F_SMALL, C_BLUE, rowBg);
    snprintf(buffer, sizeof(buffer), "%d°", (int)lroundf(toDisplayTemp(d.tempMinC, metric)));
    txtRight(151, y + 1, buffer, F_SMALL, C_MUTED, rowBg);
    snprintf(buffer, sizeof(buffer), "%d°", (int)lroundf(toDisplayTemp(d.tempMaxC, metric)));
    txt(260, y + 1, buffer, F_SMALL, primary, rowBg);

    float wholeLo = weekLo - 1.0f, wholeHi = weekHi + 1.0f;
    if (wholeHi - wholeLo < 1.0f) wholeHi = wholeLo + 1.0f;
    int x0 = WEEK_BAR_X + (int)lroundf((d.tempMinC - wholeLo) / (wholeHi - wholeLo) * (WEEK_BAR_W - 1));
    int x1 = WEEK_BAR_X + (int)lroundf((d.tempMaxC - wholeLo) / (wholeHi - wholeLo) * (WEEK_BAR_W - 1));
    if (x1 < x0 + 4) x1 = x0 + 4;
    if (x1 > WEEK_BAR_X + WEEK_BAR_W - 1) x1 = WEEK_BAR_X + WEEK_BAR_W - 1;
    if (x0 > x1 - 4) x0 = x1 - 4;
    // Empty track.
    tft.fillRoundRect(WEEK_BAR_X, cy - 2, WEEK_BAR_W, 4, 2, mix565(rowBg, C_CARD_BRD, 165));
    for (int xx = x0; xx <= x1; xx++) {
      float ft = (float)(xx - WEEK_BAR_X) / (float)(WEEK_BAR_W - 1);
      uint16_t c = tempScaleColor(ft);
      tft.drawFastVLine(xx, cy - 2, 4, c);
    }
    tft.fillCircle(x0, cy, 2, tempScaleColor((float)(x0 - WEEK_BAR_X) / (WEEK_BAR_W - 1)));
    tft.fillCircle(x1, cy, 2, tempScaleColor((float)(x1 - WEEK_BAR_X) / (WEEK_BAR_W - 1)));
  }
}

} // namespace

// Public UI methods are defined below.

namespace {

// ──────────────────────────────── Air page ────────────────────────────────
uint16_t pollutionColor(float ratio) {
  if (ratio < 0.0f) ratio = 0.0f;
  if (ratio > 1.0f) ratio = 1.0f;
  if (ratio < 0.5f) return mix565(col(0x63EAC1), col(0xFFD166), (int)(ratio * 2.0f * 255));
  return mix565(col(0xFFD166), col(0xFF796E), (int)((ratio - 0.5f) * 2.0f * 255));
}

void drawPollutantRow(int rowY, const char *label, float value, float scale) {
  char vbuf[20];
  if (value >= 100.0f) snprintf(vbuf, sizeof(vbuf), "%.0f", value);
  else if (value >= 10.0f) snprintf(vbuf, sizeof(vbuf), "%.0f", value);
  else snprintf(vbuf, sizeof(vbuf), "%.1f", value);
  txt(174, rowY, label, F_SMALL, C_MUTED, C_CARD);
  txtRight(298, rowY - 4, vbuf, F_VALUE, C_INK, C_CARD);
  float ratio = constrain(value / scale, 0.0f, 1.0f);
  uint16_t track = mix565(C_CARD, C_CARD_BRD, 185);
  tft.fillRoundRect(174, rowY + 17, 125, 3, 1, track);
  int w = (int)lroundf(ratio * 125.0f);
  if (w >= 1) tft.fillRoundRect(174, rowY + 17, max(2, w), 3, 1, pollutionColor(ratio));
  // soft tiny threshold ticks at 25 / 50 / 75 % keep the scale readable
  tft.drawPixel(174 + 31, rowY + 21, mix565(C_CARD, C_MUTED_DIM, 110));
  tft.drawPixel(174 + 62, rowY + 21, mix565(C_CARD, C_MUTED_DIM, 110));
  tft.drawPixel(174 + 94, rowY + 21, mix565(C_CARD, C_MUTED_DIM, 110));
}

void drawAir() {
  AirQuality &a = gAeris.wx.air;
  txt(14, 33, "Air quality", F_TITLE, C_INK, (uint16_t)bgAt(45));
  txtRight(307, 40, "EUROPEAN AQI", F_SMALL, C_MUTED, (uint16_t)bgAt(46));

  drawCard(10, 62, 146, 132, 16, C_CARD, C_CARD_BRD);
  drawCard(162, 62, 148, 132, 16, C_CARD, C_CARD_BRD);

  int cx = 83, cy = 116;
  int outer = 46, inner = 38;
  uint16_t colAqi = a.valid ? aqiColor(a.europeanAqi) : C_MUTED_DIM;
  tft.drawSmoothArc(cx, cy, outer, inner, 45, 315, mix565(C_CARD, C_CARD_BRD, 205), C_CARD, true);
  // Decorative scale pips, following the same 270 degree sweep as the gauge.
  for (int i = 0; i <= 10; i++) {
    float ang = (45.0f + i * 27.0f) * PI / 180.0f;
    int px = cx + (int)lroundf(cosf(ang) * 51.0f);
    int py = cy + (int)lroundf(sinf(ang) * 51.0f);
    if (py < 66 || py > 190 || px < 14 || px > 152) continue;
    tft.fillCircle(px, py, 1, mix565(C_CARD, i <= (int)lroundf((a.valid ? constrain(a.europeanAqi, 0.0f, 100.0f) : 0.0f) / 10.0f) ? colAqi : C_MUTED_DIM, 185));
  }
  if (a.valid) {
    float fraction = constrain(a.europeanAqi / 100.0f, 0.0f, 1.0f);
    int endAngle = 45 + (int)lroundf(fraction * 270.0f);
    if (endAngle > 48) tft.drawSmoothArc(cx, cy, outer, inner, 45, endAngle, colAqi, C_CARD, true);
  }

  char value[16];
  if (a.valid) snprintf(value, sizeof(value), "%d", (int)lroundf(a.europeanAqi));
  else snprintf(value, sizeof(value), "--");
  // Keep the reading optically centred well inside the 76 px interior of the
  // gauge. Outfit at 40 px gives two-digit values ~44 px of width (about
  // 16 px of air either side); three-digit readings step down to the title
  // face so they can never brush the arcs even on a very polluted day.
  int vw = textW(value, F_AQI);
  if (vw <= 52) {
    txtCenter(cx, 90, value, F_AQI, C_INK, C_CARD);
  } else {
    txtCenter(cx, 101, value, F_TITLE, C_INK, C_CARD);
  }
  txtCenter(cx, 150, a.valid ? aqiBand(a.europeanAqi) : "UNAVAILABLE", F_BODY, a.valid ? lighten(colAqi, 65) : C_MUTED, C_CARD);
  txtCenter(cx, 171, a.valid ? "EUROPEAN AQI" : "TRY AGAIN LATER", F_SMALL, C_MUTED, C_CARD);

  txt(174, 70, "POLLUTANTS", F_SMALL, C_MUTED, C_CARD);
  if (a.valid) {
    drawPollutantRow(91, "PM2.5", a.pm25, 35.0f);
    drawPollutantRow(115, "PM10", a.pm10, 80.0f);
    drawPollutantRow(139, "OZONE", a.ozone, 140.0f);
    drawPollutantRow(163, "NO2", a.nitrogenDioxide, 100.0f);
  } else {
    tft.fillCircle(236, 123, 17, mix565(C_CARD, C_MUTED_DIM, 100));
    txtCenter(236, 128, "?", F_VALUE, C_MUTED_DIM, C_CARD);
    txtCenter(236, 152, "No readings yet", F_SMALL, C_MUTED, C_CARD);
  }
}

// ─────────────────────────────── Settings page ────────────────────────────
void drawSettingCard(int col, const char *label, const char *value) {
  int x = SET_COL_X[col], y = SET_TOP_Y;
  drawCard(x, y, SET_CARD_W, SET_TOP_H, 10, C_CARD, C_CARD_BRD);
  txt(x + 12, y + 2, label, F_SMALL, C_MUTED, C_CARD);
  String val = fitText(String(value), F_BODY, SET_CARD_W - 20);
  txt(x + 12, y + 13, val.c_str(), F_BODY, C_INK, C_CARD);
}

void drawLightingCard() {
  const bool on = gAeris.cfg.autoDimEnabled != 0;
  const uint8_t night = gAeris.cfg.nightBrightness;
  char pct[8];
  drawCard(LIGHT_X, LIGHT_Y, LIGHT_W, LIGHT_H, 14, C_CARD, C_CARD_BRD);

  // Auto-Dim header row + tactile pill switch (the entire row is touchable).
  txt(LIGHT_X + 12, LIGHT_Y + 3, "AUTO-DIM", F_SMALL, C_MUTED, C_CARD);
  txtRight(SWITCH_X - 8, LIGHT_Y + 3, on ? "ON" : "OFF", F_SMALL, on ? lighten(currentTheme.accent, 55) : C_MUTED, C_CARD);
  uint16_t track = on ? currentTheme.accent : mix565(C_CARD, C_MUTED_DIM, 170);
  tft.fillSmoothRoundRect(SWITCH_X, SWITCH_Y, SWITCH_W, SWITCH_H, 9, track, C_CARD);
  int knobX = on ? SWITCH_X + SWITCH_W - 10 : SWITCH_X + 10;
  tft.fillCircle(knobX, SWITCH_Y + SWITCH_H / 2, 7, on ? C_NAV_DARK : C_MUTED);
  tft.drawFastHLine(LIGHT_X + 12, LIGHT_Y + 25, LIGHT_W - 24, mix565(C_CARD, C_CARD_BRD, 150));

  // Night Brightness live readout.
  txt(LIGHT_X + 12, LIGHT_Y + 26, "NIGHT BRIGHTNESS", F_SMALL, C_MUTED, C_CARD);
  snprintf(pct, sizeof(pct), "%u%%", (unsigned)night);
  txtRight(LIGHT_X + LIGHT_W - 12, LIGHT_Y + 22, pct, F_BODY, lighten(currentTheme.accent, 55), C_CARD);

  // Slider: rounded track, filled accent portion and a 16 px knob.
  int knob = SLIDER_XMIN + (int)lroundf((float)(night - NIGHT_PCT_MIN) * (SLIDER_XMAX - SLIDER_XMIN) / (float)(NIGHT_PCT_MAX - NIGHT_PCT_MIN));
  tft.fillRoundRect(SLIDER_XMIN, SLIDER_Y - 2, SLIDER_XMAX - SLIDER_XMIN + 1, 5, 2, mix565(C_CARD, C_CARD_BRD, 205));
  tft.fillRoundRect(SLIDER_XMIN, SLIDER_Y - 2, max(6, knob - SLIDER_XMIN + 1), 5, 2, currentTheme.accent);
  tft.fillCircle(knob, SLIDER_Y, 8, currentTheme.accent);
  tft.fillCircle(knob, SLIDER_Y, 2, C_CARD);
}

void drawSettings() {
  char val[48];
  txt(14, 33, "Settings", F_TITLE, C_INK, (uint16_t)bgAt(45));
  String netLabel = gAeris.rt.wifiConnected ? String(gAeris.cfg.ssid) : String("Offline");
  netLabel = fitText(netLabel, F_SMALL, 112);
  txtRight(307, 40, netLabel.c_str(), F_SMALL, gAeris.rt.wifiConnected ? C_MUTED : C_CORAL, (uint16_t)bgAt(46));

  snprintf(val, sizeof(val), "\xC2\xB0%c / %s", gAeris.cfg.metric ? 'C' : 'F', gAeris.cfg.metric ? "km/h" : "mph");
  drawSettingCard(0, "UNITS", val);
  drawSettingCard(1, "CLOCK", gAeris.cfg.use24h ? "24-hour" : "12-hour AM/PM");
  drawLightingCard();

  static const char *actions[3] = {"Refresh", "Wi-Fi & city", "Calibrate"};
  for (int i = 0; i < 3; i++) {
    int x = ACTION_X[i], w = ACTION_W[i];
    drawCard(x, ACTION_Y, w, ACTION_H, 11, C_CARD, C_CARD_BRD);
    String label = fitText(String(actions[i]), F_BODY, w - 8);
    txtCenter(x + w / 2, ACTION_Y + 4, label.c_str(), F_BODY, C_INK, C_CARD);
  }
}

} // namespace
