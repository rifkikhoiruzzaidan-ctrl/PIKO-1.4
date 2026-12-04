#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <WiFi.h>
#include <time.h>
#include <math.h>

// =====================================
// WI-FI DAN JAM DIGITAL
// =====================================

const char* WIFI_SSID = "Opo";
const char* WIFI_PASSWORD = "123456788";

// WIB = UTC+7
const long GMT_OFFSET_SEC = 7 * 3600;
const int DAYLIGHT_OFFSET_SEC = 0;

bool clockMode = false;
bool wifiStarted = false;

unsigned long lastWiFiCheck = 0;
unsigned long lastClockDraw = 0;

// =====================================
// HARDWARE
// =====================================

#define OLED_SDA 8
#define OLED_SCL 9
#define TOUCH_PIN 5
#define BUZZER_PIN 6

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_ADDR 0x3C

Adafruit_SSD1306 display(
  SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1
);

// =====================================
// MOOD MOCHI
// =====================================

enum Mood {
  NORMAL, MARAH, KAGUM, CINTA, TIDUR, PUSING
};

Mood mood = NORMAL;
Mood savedMood = NORMAL;

unsigned long lastFrame = 0;
unsigned long nextBlink = 0;
unsigned long blinkStart = 0;
unsigned long nextLook = 0;
unsigned long dizzyStart = 0;

bool blinking = false;
bool dizzyActive = false;

int lookX = 0;
int lookY = 0;

const unsigned long FRAME_MS = 25;
const unsigned long DEBOUNCE_MS = 45;
const unsigned long TAP_WINDOW_MS = 450;
const unsigned long CLOCK_HOLD_MS = 8000;

// =====================================
// SENSOR SENTUH
// =====================================

int lastTouch = LOW;
int touchReading = LOW;

unsigned long debounceStart = 0;
unsigned long pressStart = 0;
unsigned long lastTapTime = 0;

bool pressActive = false;
bool holdTriggered = false;

int tapCount = 0;

// =====================================
// SUARA
// =====================================

struct ToneStep {
  int frequency;
  unsigned long duration;
};

ToneStep normalSound[] = {
  {480,75}, {620,90}, {760,110},
  {0,45}, {850,160}
};

ToneStep angrySound[] = {
  {260,130}, {0,35}, {220,160},
  {0,35}, {190,220}
};

ToneStep amazedSound[] = {
  {420,80}, {620,80}, {900,100}, {1250,220}
};

ToneStep loveSound[] = {
  {520,120}, {660,160}, {780,200},
  {700,140}, {880,260}
};

ToneStep sleepSound[] = {
  {650,180}, {0,100}, {560,220},
  {0,130}, {440,280}
};

ToneStep dizzySound[] = {
  {850,70}, {540,70}, {1000,60},
  {430,100}, {920,70}, {620,60}, {380,180}
};

ToneStep jumpSound[] = {
  {700,70}, {1000,90}
};

ToneStep crashSound[] = {
  {300,120}, {220,180}, {150,250}
};

ToneStep pointSound[] = {
  {880,60}, {1100,80}
};

ToneStep *currentSound = nullptr;
int soundLength = 0;
int soundIndex = 0;

bool soundPlaying = false;
unsigned long soundStepStart = 0;

// =====================================
// GAME DINO
// =====================================

bool gameActive = false;
bool gameOver = false;
bool dinoJumping = false;

int dinoX = 18;
int dinoY = 43;
int dinoVelocity = 0;

int cactusX = 128;
int cactusWidth = 8;

unsigned long lastGameUpdate = 0;

int gameScore = 0;
int gameSpeed = 3;
int groundOffset = 0;

const int GROUND_Y = 55;
const int DINO_GROUND_Y = 43;
const int DINO_WIDTH = 13;
const int DINO_HEIGHT = 12;

// =====================================
// FUNGSI MOOD
// =====================================

bool fixedEyes() {
  return mood == KAGUM ||
         mood == CINTA ||
         mood == PUSING;
}

void scheduleBlink() {
  nextBlink = millis() + random(1800, 4200);
}

void setMood(Mood newMood) {
  bool wasFixed = fixedEyes();
  mood = newMood;

  if (wasFixed && !fixedEyes()) {
    blinking = false;
    scheduleBlink();
  }
}

// =====================================
// SISTEM SUARA
// =====================================

void playCurrentTone() {
  if (currentSound == nullptr) return;

  if (currentSound[soundIndex].frequency > 0) {
    tone(
      BUZZER_PIN,
      currentSound[soundIndex].frequency
    );
  } else {
    noTone(BUZZER_PIN);
  }
}

void startSound(ToneStep *sequence, int length) {
  noTone(BUZZER_PIN);

  currentSound = sequence;
  soundLength = length;
  soundIndex = 0;
  soundPlaying = true;
  soundStepStart = millis();

  playCurrentTone();
}

void startMoodSound(Mood selectedMood) {
  switch (selectedMood) {
    case NORMAL:
      startSound(normalSound,
        sizeof(normalSound) / sizeof(normalSound[0]));
      break;

    case MARAH:
      startSound(angrySound,
        sizeof(angrySound) / sizeof(angrySound[0]));
      break;

    case KAGUM:
      startSound(amazedSound,
        sizeof(amazedSound) / sizeof(amazedSound[0]));
      break;

    case CINTA:
      startSound(loveSound,
        sizeof(loveSound) / sizeof(loveSound[0]));
      break;

    case TIDUR:
      startSound(sleepSound,
        sizeof(sleepSound) / sizeof(sleepSound[0]));
      break;

    case PUSING:
      startSound(dizzySound,
        sizeof(dizzySound) / sizeof(dizzySound[0]));
      break;
  }
}

void updateSound() {
  if (!soundPlaying || currentSound == nullptr) return;

  unsigned long now = millis();

  if (now - soundStepStart >=
      currentSound[soundIndex].duration) {

    soundIndex++;
    soundStepStart = now;

    if (soundIndex >= soundLength) {
      noTone(BUZZER_PIN);
      soundPlaying = false;
      currentSound = nullptr;
      return;
    }

    playCurrentTone();
  }
}

// =====================================
// WI-FI DAN NTP
// =====================================

void startWiFiClock() {
  if (wifiStarted) return;

  wifiStarted = true;

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  // Pengaturan waktu Indonesia Barat
  configTime(
    GMT_OFFSET_SEC,
    DAYLIGHT_OFFSET_SEC,
    "pool.ntp.org",
    "time.google.com"
  );
}

void checkWiFi() {
  unsigned long now = millis();

  if (now - lastWiFiCheck < 10000) return;
  lastWiFiCheck = now;

  if (WiFi.status() != WL_CONNECTED) {
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  }
}

void enterClockMode() {
  clockMode = true;
  gameActive = false;
  gameOver = false;
  dinoJumping = false;

  tapCount = 0;
  pressActive = false;
  holdTriggered = true;

  noTone(BUZZER_PIN);
  soundPlaying = false;
  currentSound = nullptr;

  startWiFiClock();
}

void exitClockMode() {
  clockMode = false;
  gameActive = false;
  gameOver = false;

  tapCount = 0;
  pressActive = false;

  noTone(BUZZER_PIN);
  soundPlaying = false;
  currentSound = nullptr;

  scheduleBlink();
}

// =====================================
// GAMBAR JAM DIGITAL
// =====================================

void drawDigitalClock() {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);

  // Judul
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.print("MOCHI CLOCK");

  display.setCursor(91, 0);
  if (WiFi.status() == WL_CONNECTED) {
    display.print("WiFi OK");
  } else {
    display.print("Offline");
  }

  display.drawFastHLine(0, 11, 128, SSD1306_WHITE);

  struct tm timeInfo;

  if (getLocalTime(&timeInfo, 20)) {
    // Jam dan menit besar
    char timeString[9];

    strftime(
      timeString,
      sizeof(timeString),
      "%H:%M:%S",
      &timeInfo
    );

    display.setTextSize(2);
    display.setCursor(15, 20);
    display.print(timeString);

    // Tanggal
    char dateString[24];

    strftime(
      dateString,
      sizeof(dateString),
      "%d/%m/%Y",
      &timeInfo
    );

    display.setTextSize(1);
    display.setCursor(31, 44);
    display.print(dateString);

    display.setCursor(43, 55);
    display.print("WIB  UTC+7");
  } else {
    display.setTextSize(1);
    display.setCursor(8, 23);
    display.print("Menunggu waktu NTP...");

    display.setCursor(8, 38);
    if (WiFi.status() == WL_CONNECTED) {
      display.print("WiFi tersambung");
    } else {
      display.print("Periksa WiFi");
    }
  }

  display.display();
}

// =====================================
// GAME DINO
// =====================================

void startDinoGame() {
  gameActive = true;
  gameOver = false;
  dinoJumping = false;

  dinoX = 18;
  dinoY = DINO_GROUND_Y;
  dinoVelocity = 0;

  cactusX = 128;
  gameScore = 0;
  gameSpeed = 3;
  groundOffset = 0;

  tapCount = 0;
  pressActive = false;

  lastGameUpdate = millis();

  noTone(BUZZER_PIN);
  soundPlaying = false;
  currentSound = nullptr;

  startSound(
    jumpSound,
    sizeof(jumpSound) / sizeof(jumpSound[0])
  );
}

void dinoJump() {
  if (!gameActive || gameOver) return;

  if (!dinoJumping) {
    dinoJumping = true;
    dinoVelocity = -8;

    startSound(
      jumpSound,
      sizeof(jumpSound) / sizeof(jumpSound[0])
    );
  }
}

void endDinoGame() {
  gameOver = true;
  dinoJumping = false;

  startSound(
    crashSound,
    sizeof(crashSound) / sizeof(crashSound[0])
  );
}

void updateDinoGame() {
  if (!gameActive || gameOver) return;

  unsigned long now = millis();

  if (now - lastGameUpdate < 35) return;
  lastGameUpdate = now;

  // Lompatan dan gravitasi
  if (dinoJumping) {
    dinoY += dinoVelocity;
    dinoVelocity += 1;

    if (dinoY >= DINO_GROUND_Y) {
      dinoY = DINO_GROUND_Y;
      dinoVelocity = 0;
      dinoJumping = false;
    }
  }

  cactusX -= gameSpeed;
  groundOffset = (groundOffset + gameSpeed) % 8;

  // Skor saat melewati kaktus
  if (cactusX + cactusWidth < dinoX &&
      cactusX + cactusWidth >= dinoX - gameSpeed) {

    gameScore++;

    if (gameScore % 5 == 0 && gameSpeed < 7) {
      gameSpeed++;
    }

    startSound(
      pointSound,
      sizeof(pointSound) / sizeof(pointSound[0])
    );
  }

  if (cactusX < -cactusWidth) {
    cactusX = 128 + random(0, 25);
  }

  bool overlapX =
    dinoX + DINO_WIDTH - 2 > cactusX &&
    dinoX + 3 < cactusX + cactusWidth;

  bool overlapY =
    dinoY + DINO_HEIGHT > GROUND_Y - 13;

  if (overlapX && overlapY) {
    endDinoGame();
  }
}

// =====================================
// KONTROL KETUKAN
// =====================================

void handleTap(int count) {
  if (clockMode || gameActive) return;

  if (count == 1) {
    if (!fixedEyes()) {
      blinking = true;
      blinkStart = millis();
    }

    startMoodSound(mood);
  }
  else if (count == 2) {
    switch (mood) {
      case NORMAL:
      case PUSING:
        setMood(MARAH);
        break;

      case MARAH:
        setMood(KAGUM);
        break;

      case KAGUM:
        setMood(CINTA);
        break;

      case CINTA:
        setMood(TIDUR);
        break;

      case TIDUR:
        setMood(NORMAL);
        break;
    }

    dizzyActive = false;
    startMoodSound(mood);
  }
  else if (count == 3) {
    dizzyActive = false;
    startDinoGame();
  }
  else if (count >= 4 && !dizzyActive) {
    savedMood = mood;
    setMood(PUSING);

    dizzyActive = true;
    dizzyStart = millis();

    startMoodSound(PUSING);
  }
}

// =====================================
// SENSOR SENTUH
// Tahan 8 detik: masuk jam
// Jam: 3 ketukan untuk kembali ke Mochi
// =====================================

void updateTouch() {
  unsigned long now = millis();
  int reading = digitalRead(TOUCH_PIN);

  // Debounce
  if (reading != touchReading) {
    touchReading = reading;
    debounceStart = now;
  }

  if (now - debounceStart < DEBOUNCE_MS) {
    return;
  }

  // Sensor baru ditekan
  if (reading == HIGH && lastTouch == LOW) {
    lastTouch = HIGH;

    pressActive = true;
    pressStart = now;
    holdTriggered = false;

    // Dino langsung lompat saat sentuhan
    if (gameActive && !gameOver) {
      dinoJump();
    }
  }

  // Jika masih ditahan selama 8 detik
  if (reading == HIGH &&
      pressActive &&
      !holdTriggered &&
      now - pressStart >= CLOCK_HOLD_MS) {

    holdTriggered = true;
    enterClockMode();
    return;
  }

  // Sensor dilepas
  if (reading == LOW && lastTouch == HIGH) {
    lastTouch = LOW;

    if (pressActive) {
      unsigned long heldTime = now - pressStart;
      pressActive = false;

      // Tahanan yang memicu mode jam bukan ketukan
      if (holdTriggered || heldTime >= CLOCK_HOLD_MS) {
        holdTriggered = false;
        return;
      }

      // Jam digital: hitung ketukan pendek
      if (clockMode) {
        tapCount++;
        lastTapTime = now;
      }
      // Game Over: sentuhan pendek mengulang game
      else if (gameActive && gameOver) {
        startDinoGame();
        return;
      }
      // Wajah Mochi: hitung ketukan biasa
      else if (!gameActive) {
        tapCount++;
        lastTapTime = now;
      }
    }
  }

  // Mode jam: 3 ketukan untuk kembali ke Mochi
  if (clockMode &&
      tapCount > 0 &&
      now - lastTapTime >= TAP_WINDOW_MS) {

    int count = tapCount;
    tapCount = 0;

    if (count >= 3) {
      exitClockMode();
    }
    return;
  }

  // Mode wajah Mochi
  if (!clockMode &&
      !gameActive &&
      tapCount > 0 &&
      now - lastTapTime >= TAP_WINDOW_MS) {

    int count = tapCount;
    tapCount = 0;

    handleTap(count);
  }
}

// =====================================
// GAMBAR WAJAH MOCHI
// =====================================

void drawEye(int x, int y, int w, int h) {
  if (h <= 3) {
    display.drawFastHLine(
      x - w / 2, y, w, SSD1306_WHITE
    );
    return;
  }

  display.fillRoundRect(
    x - w / 2, y - h / 2,
    w, h, h / 2, SSD1306_WHITE
  );

  display.fillCircle(
    x + lookX, y + lookY,
    3, SSD1306_BLACK
  );
}

void drawHeart(int x, int y) {
  display.fillCircle(x - 4, y - 3, 5, SSD1306_WHITE);
  display.fillCircle(x + 4, y - 3, 5, SSD1306_WHITE);

  display.fillTriangle(
    x - 9, y - 1,
    x + 9, y - 1,
    x, y + 10,
    SSD1306_WHITE
  );
}

void drawSpiral(int x, int y) {
  display.drawCircle(x, y, 7, SSD1306_WHITE);
  display.drawCircle(x, y, 4, SSD1306_WHITE);
  display.drawPixel(x, y, SSD1306_WHITE);
}

void drawFace() {
  display.clearDisplay();

  unsigned long now = millis();

  int eyeY = 28 + (int)(2.0 * sin(now / 350.0));
  int eyeW = 30;
  int eyeH = 24;

  if (mood == MARAH) eyeH = 18;
  if (mood == TIDUR) eyeH = 3;

  if (blinking && !fixedEyes()) {
    unsigned long elapsed = now - blinkStart;

    if (elapsed < 120) {
      eyeH = map(elapsed, 0, 120, eyeH, 2);
    } else if (elapsed < 240) {
      eyeH = map(elapsed, 120, 240, 2, 24);
    } else {
      blinking = false;
      scheduleBlink();
    }
  }

  if (mood == CINTA) {
    drawHeart(36, eyeY);
    drawHeart(92, eyeY);
  }
  else if (mood == PUSING) {
    int spin = (now / 80) % 8;

    drawSpiral(36, eyeY);
    drawSpiral(92, eyeY);

    display.drawLine(
      64, 5,
      64 + (int)(8 * sin(spin)),
      5 + (int)(4 * cos(spin)),
      SSD1306_WHITE
    );
  }
  else if (mood == KAGUM) {
    display.drawCircle(36, eyeY, 13, SSD1306_WHITE);
    display.drawCircle(92, eyeY, 13, SSD1306_WHITE);

    display.fillCircle(
      36 + lookX, eyeY + lookY, 4, SSD1306_WHITE
    );
    display.fillCircle(
      92 + lookX, eyeY + lookY, 4, SSD1306_WHITE
    );
  }
  else {
    drawEye(36, eyeY, eyeW, eyeH);
    drawEye(92, eyeY, eyeW, eyeH);

    if (mood == MARAH) {
      display.drawLine(20, 12, 48, 19, SSD1306_WHITE);
      display.drawLine(80, 19, 108, 12, SSD1306_WHITE);
    }
  }

  // Mulut
  if (mood == CINTA) {
    display.drawLine(58, 49, 64, 53, SSD1306_WHITE);
    display.drawLine(64, 53, 70, 49, SSD1306_WHITE);
  }
  else if (mood == MARAH) {
    display.drawLine(56, 51, 72, 51, SSD1306_WHITE);
    display.drawLine(56, 51, 60, 47, SSD1306_WHITE);
    display.drawLine(72, 51, 68, 47, SSD1306_WHITE);
  }
  else if (mood == TIDUR) {
    display.drawFastHLine(58, 49, 12, SSD1306_WHITE);

    display.setTextSize(1);
    display.setCursor(103, 5);
    display.print("Z");
    display.setCursor(112, 1);
    display.print("z");
  }
  else if (mood == KAGUM) {
    display.drawCircle(64, 50, 4, SSD1306_WHITE);
  }
  else if (mood == PUSING) {
    display.drawLine(57, 48, 71, 53, SSD1306_WHITE);
    display.drawLine(57, 53, 71, 48, SSD1306_WHITE);
  }
  else {
    display.drawLine(58, 49, 64, 52, SSD1306_WHITE);
    display.drawLine(64, 52, 70, 49, SSD1306_WHITE);
  }

  display.display();
}

// =====================================
// GAMBAR DINO DAN KAKTUS
// =====================================

void drawDino() {
  int x = dinoX;
  int y = dinoY;

  display.fillRect(x + 4, y, 8, 6, SSD1306_WHITE);
  display.fillRect(x, y + 5, 10, 6, SSD1306_WHITE);

  display.drawPixel(x - 1, y + 7, SSD1306_WHITE);
  display.drawPixel(x - 2, y + 6, SSD1306_WHITE);

  display.drawPixel(x + 9, y + 2, SSD1306_BLACK);

  if (!dinoJumping) {
    if ((millis() / 120) % 2 == 0) {
      display.drawLine(
        x + 2, y + 10, x + 1, y + 12, SSD1306_WHITE
      );
      display.drawLine(
        x + 7, y + 10, x + 9, y + 12, SSD1306_WHITE
      );
    } else {
      display.drawLine(
        x + 2, y + 10, x + 4, y + 12, SSD1306_WHITE
      );
      display.drawLine(
        x + 7, y + 10, x + 6, y + 12, SSD1306_WHITE
      );
    }
  } else {
    display.drawLine(
      x + 2, y + 10, x, y + 11, SSD1306_WHITE
    );
    display.drawLine(
      x + 7, y + 10, x + 9, y + 11, SSD1306_WHITE
    );
  }
}

void drawCactus(int x) {
  display.fillRect(
    x + 3, GROUND_Y - 12, 4, 12, SSD1306_WHITE
  );

  display.fillRect(
    x, GROUND_Y - 8, 3, 5, SSD1306_WHITE
  );
  display.drawPixel(
    x + 1, GROUND_Y - 9, SSD1306_WHITE
  );

  display.fillRect(
    x + 7, GROUND_Y - 10, 3, 5, SSD1306_WHITE
  );
  display.drawPixel(
    x + 8, GROUND_Y - 11, SSD1306_WHITE
  );
}

void drawDinoGame() {
  display.clearDisplay();

  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(78, 0);
  display.print("SKOR:");
  display.print(gameScore);

  display.drawFastHLine(
    0, GROUND_Y, SCREEN_WIDTH, SSD1306_WHITE
  );

  for (int i = 0; i < 16; i++) {
    int x = (i * 8 - groundOffset + 128) % 128;
    display.drawPixel(x, GROUND_Y + 3, SSD1306_WHITE);
  }

  drawDino();
  drawCactus(cactusX);

  if (gameOver) {
    display.fillRect(25, 17, 78, 23, SSD1306_BLACK);
    display.drawRect(25, 17, 78, 23, SSD1306_WHITE);

    display.setCursor(42, 21);
    display.print("GAME OVER");

    display.setCursor(31, 31);
    display.print("Ketuk utk ulang");
  }

  display.display();
}

// =====================================
// UPDATE ANIMASI MOCHI
// =====================================

void updateAnimation() {
  unsigned long now = millis();

  if (dizzyActive && now - dizzyStart >= 3000) {
    dizzyActive = false;
    setMood(savedMood);
  }

  if (!fixedEyes() && !blinking && now >= nextBlink) {
    blinking = true;
    blinkStart = now;
  }

  if (now >= nextLook) {
    lookX = random(-4, 5);
    lookY = random(-2, 3);
    nextLook = now + random(700, 1800);
  }
}

// =====================================
// SETUP
// =====================================

void setup() {
  pinMode(TOUCH_PIN, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);

  noTone(BUZZER_PIN);

  Wire.begin(OLED_SDA, OLED_SCL);

  if (!display.begin(
        SSD1306_SWITCHCAPVCC,
        OLED_ADDR
      )) {
    while (true) {
      delay(100);
    }
  }

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.display();

  randomSeed(micros());

  scheduleBlink();
  nextLook = millis() + 500;

  // Wi-Fi tidak langsung dinyalakan saat boot.
  // Wi-Fi mulai terhubung ketika mode jam dibuka.
}

// =====================================
// LOOP UTAMA
// =====================================

void loop() {
  updateTouch();
  updateSound();

  if (clockMode) {
    checkWiFi();

    if (millis() - lastClockDraw >= 250) {
      lastClockDraw = millis();
      drawDigitalClock();
    }

    return;
  }

  updateAnimation();

  if (gameActive) {
    updateDinoGame();
  }

  unsigned long now = millis();

  if (now - lastFrame >= FRAME_MS) {
    lastFrame = now;

    if (gameActive) {
      drawDinoGame();
    } else {
      drawFace();
    }
  }
}
