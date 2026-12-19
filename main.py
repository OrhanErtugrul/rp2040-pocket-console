# =============================================================
#  Mini Konsol - GALAKSI SAVUNMASI (MicroPython / Thonny)
#  Kart  : Waveshare RP2040-Zero
#  Ekran : 1.3" 128x64 I2C OLED (SH1106) -> surucu bu dosyada
#  Tuslar: GP6 yukari, GP7 asagi, GP8 sol, GP10 sag (basinca GND)
#
#  Sol/Sag: hareket | Yukari: ates (basili tut) | Asagi: bomba
#  Karta "main.py" adiyla kaydet, guc verince kendiliginden baslar.
# =============================================================
from machine import Pin, I2C
import framebuf, time, random, math

SDA, SCL = 4, 5
COL_OFFSET = 2   # SH1106 icin 2. Goruntu 2 piksel kaymissa 0 yap.
BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT = 6, 7, 8, 10  # tus pinleri


# ---------- SH1106 surucusu ----------
class OLED(framebuf.FrameBuffer):
    def __init__(self, i2c, addr=0x3C):
        self.i2c, self.addr = i2c, addr
        self.buf = bytearray(128 * 64 // 8)
        self.page = bytearray(129)
        self.page[0] = 0x40
        super().__init__(self.buf, 128, 64, framebuf.MONO_VLSB)
        for c in (0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40, 0xAD, 0x8B,
                  0xA1, 0xC8, 0xDA, 0x12, 0x81, 0xCF, 0xD9, 0x22, 0xDB, 0x35,
                  0xA4, 0xA6, 0xAF):
            self.cmd(c)

    def cmd(self, c):
        self.i2c.writeto(self.addr, bytes((0x00, c)))

    def show(self):
        mv = memoryview(self.buf)
        for p in range(8):
            self.cmd(0xB0 + p)
            self.cmd(COL_OFFSET & 0x0F)
            self.cmd(0x10 | (COL_OFFSET >> 4))
            self.page[1:] = mv[p * 128:(p + 1) * 128]
            self.i2c.writeto(self.addr, self.page)


i2c = I2C(0, sda=Pin(SDA), scl=Pin(SCL), freq=400000)
oled = OLED(i2c)

# ---------- Tuslar ----------
UP, RIGHT, DOWN, LEFT = 0, 1, 2, 3
pins = [Pin(p, Pin.IN, Pin.PULL_UP) for p in (BTN_UP, BTN_RIGHT, BTN_DOWN, BTN_LEFT)]
btn_now = [False] * 4
btn_prev = [False] * 4


def read_buttons():
    for i in range(4):
        btn_prev[i] = btn_now[i]
        btn_now[i] = pins[i].value() == 0


def pressed(i):
    return btn_now[i] and not btn_prev[i]


def any_pressed():
    return any(pressed(i) for i in range(4))


def after(now, t):
    return time.ticks_diff(now, t) >= 0


# ---------- Sabitler ----------
OFF_Y = 9
SHIP_TOP, SHIP_BOT = 54, 61
FRAME_MS = 33
TITLE, PLAY, OVER = 0, 1, 2
METEOR, FIGHTER = 0, 1
# dusman listesi indeksleri
T, X, Y, VY, BX, PH, HP, NS = range(8)


# ---------- Rekor ----------
def load_hi():
    try:
        with open("hiscore.txt") as f:
            return int(f.read())
    except Exception:
        return 0


def save_hi(v):
    with open("hiscore.txt", "w") as f:
        f.write(str(v))


# ---------- Durum ----------
state = TITLE
px = 64.0
lives = bombs = score = 0
next_bomb = 25
new_rec = False
last_shot = next_spawn = invuln = flash = over_time = 0
pb, eb, en, booms = [], [], [], []
stars = [[random.randrange(128), random.randrange(OFF_Y, 64), 0.3 + random.randrange(10) / 10]
         for _ in range(16)]
hiscore = load_hi()


def update_stars():
    for s in stars:
        s[1] += s[2]
        if s[1] >= 64:
            s[1] = OFF_Y
            s[0] = random.randrange(128)


def new_game():
    global state, px, lives, bombs, score, next_bomb, new_rec
    global pb, eb, en, booms, last_shot, next_spawn, invuln, flash
    random.seed(time.ticks_us())
    px, lives, bombs, score, next_bomb, new_rec = 64.0, 3, 2, 0, 25, False
    pb, eb, en, booms = [], [], [], []
    now = time.ticks_ms()
    last_shot = time.ticks_add(now, -1000)
    next_spawn = time.ticks_add(now, 800)
    invuln = time.ticks_add(now, 1000)
    flash = now
    state = PLAY


def game_over():
    global state, hiscore, new_rec, over_time
    if score > hiscore:
        hiscore = score
        new_rec = True
        save_hi(hiscore)
    over_time = time.ticks_ms()
    state = OVER


def hit_player(now):
    global lives, invuln
    booms.append([int(px), 58, 1])
    invuln = time.ticks_add(now, 1500)
    lives -= 1
    if lives == 0:
        game_over()


def use_bomb(now):
    global bombs, score, en, eb, flash
    bombs -= 1
    for e in en:
        booms.append([int(e[X]), int(e[Y]), 1])
        score += 3 if e[T] == FIGHTER else 1
    en, eb = [], []
    flash = time.ticks_add(now, 80)


def spawn_enemy(now):
    if len(en) >= 10:
        return
    if score >= 5 and random.randrange(100) < 35:
        bx = random.randrange(16, 112)
        en.append([FIGHTER, bx, OFF_Y - 4, min(0.35 + score * 0.004, 2.2), bx,
                   random.randrange(628) / 100, 2,
                   time.ticks_add(now, random.randrange(600, 1500))])
    else:
        x = random.randrange(4, 124)
        en.append([METEOR, x, OFF_Y - 4,
                   min(0.6 + random.randrange(8) / 10 + score * 0.01, 2.2), x, 0, 1, 0])


def update_game(now):
    global px, last_shot, next_spawn, score, bombs, next_bomb, pb, eb, en, booms

    # Hareket
    if btn_now[LEFT]:
        px -= 2
    if btn_now[RIGHT]:
        px += 2
    px = max(5, min(122, px))

    # Ates
    if btn_now[UP] and time.ticks_diff(now, last_shot) >= 180 and len(pb) < 6:
        pb.append([px, SHIP_TOP - 1])
        last_shot = now

    # Bomba
    if pressed(DOWN) and bombs > 0:
        use_bomb(now)

    # Dusman uretimi
    if after(now, next_spawn):
        spawn_enemy(now)
        iv = max(350, 1100 - score * 12)
        next_spawn = time.ticks_add(now, iv + random.randrange(300))

    # Mermiler ve dusmanlar
    for b in pb:
        b[1] -= 3
    pb = [b for b in pb if b[1] >= OFF_Y]

    for e in en:
        e[Y] += e[VY]
        if e[T] == FIGHTER:
            e[X] = e[BX] + math.sin(e[PH] + e[Y] * 0.08) * 12
            if after(now, e[NS]) and OFF_Y < e[Y] < 44:
                if len(eb) < 8:
                    eb.append([e[X], e[Y] + 4])
                e[NS] = time.ticks_add(now, random.randrange(900, 1800))
    en = [e for e in en if e[Y] <= 68]

    for b in eb:
        b[1] += 1.6
    eb = [b for b in eb if b[1] <= 64]

    # Mermi - dusman carpismasi
    for b in pb:
        for e in en:
            if e[HP] > 0 and abs(b[0] - e[X]) <= 4 and abs(b[1] - e[Y]) <= 4:
                b[1] = -99
                e[HP] -= 1
                if e[HP] <= 0:
                    booms.append([int(e[X]), int(e[Y]), 1])
                    score += 3 if e[T] == FIGHTER else 1
                break
    pb = [b for b in pb if b[1] >= 0]
    en = [e for e in en if e[HP] > 0]

    # Her 25 puanda bir bomba (en fazla 3)
    if score >= next_bomb:
        if bombs < 3:
            bombs += 1
        next_bomb += 25

    # Oyuncuya carpma
    if after(now, invuln):
        for e in en:
            if abs(e[X] - px) <= 6 and e[Y] + 3 >= SHIP_TOP and e[Y] - 3 <= SHIP_BOT:
                e[HP] = 0
                booms.append([int(e[X]), int(e[Y]), 1])
                hit_player(now)
                break
        en = [e for e in en if e[HP] > 0]

    if state == PLAY and after(now, invuln):
        for b in eb:
            if abs(b[0] - px) <= 4 and SHIP_TOP <= b[1] <= SHIP_BOT:
                b[1] = 99
                hit_player(now)
                break
        eb = [b for b in eb if b[1] <= 64]

    # Patlamalar
    for bo in booms:
        bo[2] += 1
    booms = [bo for bo in booms if bo[2] <= 7]


# ---------- Cizim ----------
def center(s, y):
    oled.text(s, (128 - len(s) * 8) // 2, y, 1)


def draw_stars():
    for s in stars:
        oled.pixel(int(s[0]), int(s[1]), 1)


def draw_ship(x, y):
    for i in range(5):
        oled.hline(x - i, y + i, 2 * i + 1, 1)
    oled.fill_rect(x - 5, y + 5, 11, 2, 1)
    if (time.ticks_ms() // 60) % 2:
        oled.pixel(x, y + 7, 1)


def draw_game(now):
    if not after(now, flash):
        oled.fill(1)
        return
    oled.text("SKOR %d" % score, 0, 0, 1)
    oled.text("B%d" % bombs, 72, 0, 1)
    for k in range(lives):
        x = 124 - k * 8
        for i in range(4):
            oled.hline(x - i, i + 1, 2 * i + 1, 1)
    oled.hline(0, OFF_Y - 1, 128, 1)

    draw_stars()

    for e in en:
        x, y = int(e[X]), int(e[Y])
        if e[T] == METEOR:
            oled.ellipse(x, y, 3, 3, 1)
            oled.pixel(x - 1, y - 1, 1)
        elif e[HP] >= 2:
            for i in range(4):
                oled.hline(x - 3 + i, y - 2 + i, 7 - 2 * i, 1)
        else:  # hasarli savasci
            oled.line(x - 3, y - 2, x + 3, y - 2, 1)
            oled.line(x - 3, y - 2, x, y + 1, 1)
            oled.line(x + 3, y - 2, x, y + 1, 1)

    for b in pb:
        oled.vline(int(b[0]), int(b[1]), 3, 1)
    for b in eb:
        oled.fill_rect(int(b[0]), int(b[1]), 2, 2, 1)

    for bo in booms:
        oled.ellipse(bo[0], bo[1], bo[2], bo[2], 1)
        if bo[2] > 2:
            oled.ellipse(bo[0], bo[1], bo[2] - 2, bo[2] - 2, 1)

    if after(now, invuln) or (now // 100) % 2:
        draw_ship(int(px), SHIP_TOP)


def draw_title(now):
    draw_stars()
    center("GALAKSI", 2)
    center("SAVUNMASI", 12)
    center("<> hareket", 26)
    center("^ ates  v bomba", 35)
    if (now // 500) % 2:
        center("Bir tusa bas", 46)
    center("En iyi: %d" % hiscore, 56)


def draw_over(now):
    draw_stars()
    center("OYUN BITTI", 10)
    center("Skor: %d" % score, 24)
    if new_rec and (now // 300) % 2:
        center("YENI REKOR!", 36)
    if time.ticks_diff(now, over_time) > 800:
        center("Tekrar icin bas", 52)


# ---------- Ana dongu ----------
last = time.ticks_ms()
while True:
    now = time.ticks_ms()
    if time.ticks_diff(now, last) < FRAME_MS:
        continue
    last = now

    read_buttons()
    update_stars()

    if state == TITLE:
        if any_pressed():
            new_game()
    elif state == PLAY:
        update_game(now)
    elif time.ticks_diff(now, over_time) > 800 and any_pressed():
        state = TITLE

    oled.fill(0)
    if state == TITLE:
        draw_title(now)
    elif state == PLAY:
        draw_game(now)
    else:
        draw_over(now)
    oled.show()
