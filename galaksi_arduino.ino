// =============================================================
//  Mini Konsol - GALAKSI SAVUNMASI
//  Kart   : Waveshare RP2040-Zero (earlephilhower arduino-pico core)
//  Ekran  : 1.3" 128x64 I2C OLED (SH1106)
//  Tuslar : 4 yon tusu (INPUT_PULLUP, basinca GND)
//  Kutuphane: U8g2
//
//  Kontroller:
//    Sol / Sag : gemiyi hareket ettir (basili tut)
//    Yukari    : ates (basili tutunca seri atis)
//    Asagi     : bomba (ekrandaki her seyi temizler)
// =============================================================
#include <Arduino.h>
#include <Wire.h>
#include <EEPROM.h>
#include <U8g2lib.h>
#include <math.h>

// Goruntu kayik/bozuksa SSD1306 satirini ac, SH1106'yi kapat.
U8G2_SH1106_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE);
// U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE);

// ---------- Pinler ----------
const uint8_t PIN_SDA = 4, PIN_SCL = 5;
const uint8_t BTN_UP = 6, BTN_DOWN = 7, BTN_LEFT = 8, BTN_RIGHT = 10;

enum { B_UP = 0, B_RIGHT = 1, B_DOWN = 2, B_LEFT = 3 };
const uint8_t BTN_PINS[4] = { BTN_UP, BTN_RIGHT, BTN_DOWN, BTN_LEFT };
bool btnNow[4], btnPrev[4];

void readButtons() {
  for (int i = 0; i < 4; i++) {
    btnPrev[i] = btnNow[i];
    btnNow[i]  = (digitalRead(BTN_PINS[i]) == LOW);
  }
}
bool pressed(int i) { return btnNow[i] && !btnPrev[i]; }
bool anyPressed() {
  for (int i = 0; i < 4; i++) if (pressed(i)) return true;
  return false;
}

// ---------- Sabitler ----------
const int OFF_Y    = 8;    // ustte skor satiri
const int SHIP_TOP = 54;   // geminin burnu
const int SHIP_BOT = 61;
const uint32_t FRAME_MS = 33;  // ~30 FPS

#define MAX_PB   6   // oyuncu mermisi
#define MAX_EB   8   // dusman mermisi
#define MAX_EN   10  // dusman
#define MAX_BOOM 8   // patlama
#define MAX_STAR 16  // arka plan yildizi

enum { METEOR = 0, FIGHTER = 1 };

struct Bullet { bool on; float x, y, vy; };
struct Enemy  { bool on; uint8_t type; float x, y, vy, baseX, phase; int8_t hp; uint32_t nextShot; };
struct Boom   { bool on; int16_t x, y; uint8_t t; };
struct Star   { float x, y, v; };

Bullet pb[MAX_PB], eb[MAX_EB];
Enemy  en[MAX_EN];
Boom   bm[MAX_BOOM];
Star   st[MAX_STAR];

float    px;
uint8_t  lives, bombs;
uint16_t score, hiscore, nextBombAt;
bool     newRecord;
uint32_t lastShot, nextSpawn, invulnUntil, flashUntil, overTime, lastFrame;

enum State { TITLE, PLAY, OVER };
State state = TITLE;

// ---------- Rekor ----------
void loadHi() {
  EEPROM.begin(256);
  if (EEPROM.read(4) == 0xB7) hiscore = EEPROM.read(5) | (EEPROM.read(6) << 8);
  else hiscore = 0;
}
void saveHi() {
  EEPROM.write(4, 0xB7);
  EEPROM.write(5, hiscore & 0xFF);
  EEPROM.write(6, hiscore >> 8);
  EEPROM.commit();
}

// ---------- Yardimcilar ----------
void addBoom(float x, float y) {
  for (int i = 0; i < MAX_BOOM; i++)
    if (!bm[i].on) { bm[i] = { true, (int16_t)x, (int16_t)y, 1 }; return; }
}

void initStars() {
  for (int i = 0; i < MAX_STAR; i++) {
    st[i].x = random(128);
    st[i].y = random(OFF_Y, 64);
    st[i].v = 0.3f + random(10) / 10.0f;
  }
}

void updateStars() {
  for (int i = 0; i < MAX_STAR; i++) {
    st[i].y += st[i].v;
    if (st[i].y >= 64) { st[i].y = OFF_Y; st[i].x = random(128); }
  }
}

void spawnEnemy() {
  for (int i = 0; i < MAX_EN; i++) {
    if (en[i].on) continue;
    Enemy &e = en[i];
    e.on = true;
    e.y  = OFF_Y - 4;
    if (score >= 5 && random(100) < 35) {
      e.type = FIGHTER; e.hp = 2;
      e.baseX = random(16, 112); e.x = e.baseX;
      e.phase = random(0, 628) / 100.0f;
      e.vy = 0.35f + score * 0.004f;
      e.nextShot = millis() + random(600, 1500);
    } else {
      e.type = METEOR; e.hp = 1;
      e.x = random(4, 124); e.baseX = e.x;
      e.vy = 0.6f + random(0, 8) / 10.0f + score * 0.01f;
    }
    if (e.vy > 2.2f) e.vy = 2.2f;
    return;
  }
}

void gameOver() {
  if (score > hiscore) { hiscore = score; newRecord = true; saveHi(); }
  overTime = millis();
  state = OVER;
}

void hitPlayer(uint32_t now) {
  addBoom(px, 58);
  invulnUntil = now + 1500;
  if (--lives == 0) gameOver();
}

void useBomb(uint32_t now) {
  bombs--;
  for (int i = 0; i < MAX_EN; i++) if (en[i].on) {
    addBoom(en[i].x, en[i].y);
    score += (en[i].type == FIGHTER) ? 3 : 1;
    en[i].on = false;
  }
  for (int i = 0; i < MAX_EB; i++) eb[i].on = false;
  flashUntil = now + 80;
}

void newGame() {
  randomSeed(micros());
  px = 64; lives = 3; bombs = 2; score = 0; nextBombAt = 25; newRecord = false;
  for (int i = 0; i < MAX_PB; i++)   pb[i].on = false;
  for (int i = 0; i < MAX_EB; i++)   eb[i].on = false;
  for (int i = 0; i < MAX_EN; i++)   en[i].on = false;
  for (int i = 0; i < MAX_BOOM; i++) bm[i].on = false;
  uint32_t now = millis();
  lastShot = 0; nextSpawn = now + 800; invulnUntil = now + 1000; flashUntil = 0;
  state = PLAY;
}

// ---------- Oyun guncelleme ----------
void updateGame(uint32_t now) {
  // Hareket
  if (btnNow[B_LEFT])  px -= 2;
  if (btnNow[B_RIGHT]) px += 2;
  if (px < 5) px = 5;
  if (px > 122) px = 122;

  // Ates
  if (btnNow[B_UP] && now - lastShot >= 180) {
    for (int i = 0; i < MAX_PB; i++)
      if (!pb[i].on) { pb[i] = { true, px, (float)SHIP_TOP - 1, -3.0f }; lastShot = now; break; }
  }

  // Bomba
  if (pressed(B_DOWN) && bombs > 0) useBomb(now);

  // Dusman uretimi (skor arttikca sikilasir)
  if (now >= nextSpawn) {
    spawnEnemy();
    int iv = 1100 - score * 12;
    if (iv < 350) iv = 350;
    nextSpawn = now + iv + random(0, 300);
  }

  // Oyuncu mermileri
  for (int i = 0; i < MAX_PB; i++) if (pb[i].on) {
    pb[i].y += pb[i].vy;
    if (pb[i].y < OFF_Y) pb[i].on = false;
  }

  // Dusmanlar
  for (int i = 0; i < MAX_EN; i++) if (en[i].on) {
    Enemy &e = en[i];
    e.y += e.vy;
    if (e.type == FIGHTER) {
      e.x = e.baseX + sinf(e.phase + e.y * 0.08f) * 12;
      if (now >= e.nextShot && e.y > OFF_Y && e.y < 44) {
        for (int j = 0; j < MAX_EB; j++)
          if (!eb[j].on) { eb[j] = { true, e.x, e.y + 4, 1.6f }; break; }
        e.nextShot = now + random(900, 1800);
      }
    }
    if (e.y > 68) e.on = false;
  }

  // Dusman mermileri
  for (int i = 0; i < MAX_EB; i++) if (eb[i].on) {
    eb[i].y += eb[i].vy;
    if (eb[i].y > 64) eb[i].on = false;
  }

  // Mermi - dusman carpismasi
  for (int i = 0; i < MAX_PB; i++) if (pb[i].on) {
    for (int j = 0; j < MAX_EN; j++) if (en[j].on) {
      if (fabsf(pb[i].x - en[j].x) <= 4 && fabsf(pb[i].y - en[j].y) <= 4) {
        pb[i].on = false;
        if (--en[j].hp <= 0) {
          en[j].on = false;
          addBoom(en[j].x, en[j].y);
          score += (en[j].type == FIGHTER) ? 3 : 1;
        }
        break;
      }
    }
  }

  // Her 25 puanda bir bomba (en fazla 3)
  if (score >= nextBombAt) { if (bombs < 3) bombs++; nextBombAt += 25; }

  // Oyuncuya carpma
  if (now >= invulnUntil) {
    for (int i = 0; i < MAX_EN; i++) if (en[i].on) {
      Enemy &e = en[i];
      if (fabsf(e.x - px) <= 6 && e.y + 3 >= SHIP_TOP && e.y - 3 <= SHIP_BOT) {
        e.on = false; addBoom(e.x, e.y); hitPlayer(now); break;
      }
    }
  }
  if (state == PLAY && now >= invulnUntil) {
    for (int i = 0; i < MAX_EB; i++) if (eb[i].on) {
      if (fabsf(eb[i].x - px) <= 4 && eb[i].y >= SHIP_TOP && eb[i].y <= SHIP_BOT) {
        eb[i].on = false; hitPlayer(now); break;
      }
    }
  }

  // Patlamalar
  for (int i = 0; i < MAX_BOOM; i++) if (bm[i].on && ++bm[i].t > 7) bm[i].on = false;
}

// ---------- Cizim ----------
void drawCentered(const char* s, int y) {
  oled.drawStr((128 - oled.getStrWidth(s)) / 2, y, s);
}

void drawStars() {
  for (int i = 0; i < MAX_STAR; i++) oled.drawPixel((int)st[i].x, (int)st[i].y);
}

void drawShip(int x, int y) {
  oled.drawTriangle(x, y, x - 4, y + 6, x + 4, y + 6);
  oled.drawBox(x - 5, y + 5, 11, 2);
  if ((millis() / 60) % 2) oled.drawPixel(x, y + 7);   // motor alevi
}

void drawGame(uint32_t now) {
  if (now < flashUntil) { oled.drawBox(0, 0, 128, 64); return; }

  char buf[16];
  oled.setFont(u8g2_font_5x7_tf);
  snprintf(buf, sizeof(buf), "SKOR %u", score);
  oled.drawStr(0, 6, buf);
  snprintf(buf, sizeof(buf), "B:%u", bombs);
  oled.drawStr(60, 6, buf);
  for (int i = 0; i < lives; i++) {
    int x = 124 - i * 7;
    oled.drawTriangle(x, 0, x - 3, 6, x + 3, 6);
  }
  oled.drawHLine(0, OFF_Y - 1, 128);

  drawStars();

  for (int i = 0; i < MAX_EN; i++) if (en[i].on) {
    int x = en[i].x, y = en[i].y;
    if (en[i].type == METEOR) {
      oled.drawCircle(x, y, 3);
      oled.drawPixel(x - 1, y - 1);
    } else if (en[i].hp >= 2) {
      oled.drawTriangle(x - 4, y - 3, x + 4, y - 3, x, y + 3);
    } else {  // hasarli savasci: sadece cerceve
      oled.drawLine(x - 4, y - 3, x + 4, y - 3);
      oled.drawLine(x - 4, y - 3, x, y + 3);
      oled.drawLine(x + 4, y - 3, x, y + 3);
    }
  }

  for (int i = 0; i < MAX_PB; i++) if (pb[i].on) oled.drawVLine((int)pb[i].x, (int)pb[i].y, 3);
  for (int i = 0; i < MAX_EB; i++) if (eb[i].on) oled.drawBox((int)eb[i].x, (int)eb[i].y, 2, 2);

  for (int i = 0; i < MAX_BOOM; i++) if (bm[i].on) {
    oled.drawCircle(bm[i].x, bm[i].y, bm[i].t);
    if (bm[i].t > 2) oled.drawCircle(bm[i].x, bm[i].y, bm[i].t - 2);
  }

  // Hasar sonrasi koruma suresinde gemi yanip soner
  if (now >= invulnUntil || (now / 100) % 2) drawShip((int)px, SHIP_TOP);
}

void drawTitle() {
  char buf[24];
  drawStars();
  oled.setFont(u8g2_font_ncenB14_tr);
  drawCentered("GALAKSI", 16);
  oled.setFont(u8g2_font_6x10_tf);
  drawCentered("SAVUNMASI", 27);
  oled.setFont(u8g2_font_5x7_tf);
  drawCentered("<  > hareket   ^ ates", 38);
  drawCentered("v bomba", 46);
  oled.setFont(u8g2_font_6x10_tf);
  if ((millis() / 500) % 2) drawCentered("Bir tusa bas", 56);
  oled.setFont(u8g2_font_5x7_tf);
  snprintf(buf, sizeof(buf), "En iyi: %u", hiscore);
  drawCentered(buf, 64);
}

void drawOver() {
  char buf[24];
  drawStars();
  oled.setFont(u8g2_font_ncenB10_tr);
  drawCentered("OYUN BITTI", 20);
  oled.setFont(u8g2_font_6x10_tf);
  snprintf(buf, sizeof(buf), "Skor: %u", score);
  drawCentered(buf, 36);
  if (newRecord && (millis() / 300) % 2) drawCentered("YENI REKOR!", 48);
  if (millis() - overTime > 800) drawCentered("Tekrar icin bas", 62);
}

// ---------- Ana dongu ----------
void setup() {
  for (int i = 0; i < 4; i++) pinMode(BTN_PINS[i], INPUT_PULLUP);
  Wire.setSDA(PIN_SDA);
  Wire.setSCL(PIN_SCL);
  oled.setBusClock(400000);
  oled.begin();
  loadHi();
  initStars();
}

void loop() {
  uint32_t now = millis();
  if (now - lastFrame < FRAME_MS) return;
  lastFrame = now;

  readButtons();
  updateStars();

  switch (state) {
    case TITLE: if (anyPressed()) newGame(); break;
    case PLAY:  updateGame(now); break;
    case OVER:  if (now - overTime > 800 && anyPressed()) state = TITLE; break;
  }

  oled.clearBuffer();
  if (state == TITLE)     drawTitle();
  else if (state == PLAY) drawGame(now);
  else                    drawOver();
  oled.sendBuffer();
}
