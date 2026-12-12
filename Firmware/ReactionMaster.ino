/*
  =====================================================
  REACTION MASTER v2 - Arduino Uno R3
  =====================================================
  1 to 4 players, 4 games:
    P1 = REACTION SPEED : press as fast as possible after the green light
    P2 = HIDDEN TIME    : stop when you think the target time has passed
    P3 = TRAP MODE      : fake beeps without the green light - trust your eyes
    P4 = SURVIVAL       : the slowest player is out each round, last one wins

  New in v2:
    - False start: pressing before GO loses the round (low buzz + angry face)
    - Exhibition records saved in EEPROM (they survive power off)
      * best reaction time (games 1, 3, 4)
      * best time guess (game 2)
      Hold START while powering on to erase the records.
    - Trap mode and Survival mode
    - Buzzer sounds: countdown beeps, start jingle, win, record and sad tunes
    - Idle mode: after 20 s without a press, the OLED and the LEDs call
      people to come and play, and the record is shown
    - Accurate timing: after GO the OLED is drawn once and frozen, and the
      buttons are read directly, so times are accurate to about 1 ms

  Pins (unchanged):
    Players P1..P4 -> D2..D5, START/RESET -> D6 (INPUT_PULLUP, to GND)
    Buzzer -> D7, Red LEDs -> D8, D9, D10, Green LED -> D11
    LCD 16x2 I2C 0x27 and OLED SSD1306 0x3C on A4 (SDA) / A5 (SCL)

  Libraries: LiquidCrystal_I2C, Adafruit GFX Library, Adafruit SSD1306
*/

#include <Wire.h>
#include <EEPROM.h>
#include <LiquidCrystal_I2C.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>


// =====================================================
// 1. DISPLAYS
// =====================================================

LiquidCrystal_I2C lcd(0x27, 16, 2);

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1

Adafruit_SSD1306 oled(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

const byte OLED_ADDRESS = 0x3C;


// =====================================================
// 2. PINS
// =====================================================

const byte playerButtons[4] = {2, 3, 4, 5};
const byte startButton = 6;

const byte buzzer = 7;
const byte redLights[3] = {8, 9, 10};
const byte greenLight = 11;

const byte buttonPins[5] = {2, 3, 4, 5, 6};
const byte START = 4;                 // index of START in buttonPins


// =====================================================
// 3. BUTTON SYSTEM (debounced, used in menus and waits)
// =====================================================

const unsigned long debounceDelay = 30;

bool lastReading[5] = {HIGH, HIGH, HIGH, HIGH, HIGH};
bool stableState[5] = {HIGH, HIGH, HIGH, HIGH, HIGH};

unsigned long lastDebounceTime[5] = {0, 0, 0, 0, 0};

bool buttonEvent[5] = {false, false, false, false, false};


void updateButtons() {

  for (byte i = 0; i < 5; i++) {

    buttonEvent[i] = false;

    bool reading = digitalRead(buttonPins[i]);

    if (reading != lastReading[i]) {
      lastDebounceTime[i] = millis();
      lastReading[i] = reading;
    }

    if (millis() - lastDebounceTime[i] >= debounceDelay) {

      if (reading != stableState[i]) {

        stableState[i] = reading;

        if (stableState[i] == LOW) {
          buttonEvent[i] = true;
        }
      }
    }
  }
}


// After reading buttons directly (timing phase), re-sync the debouncer
// so a button that is still held does not create a false event later.
void syncButtons() {

  for (byte i = 0; i < 5; i++) {
    lastReading[i] = digitalRead(buttonPins[i]);
    stableState[i] = lastReading[i];
    lastDebounceTime[i] = millis();
    buttonEvent[i] = false;
  }
}


// =====================================================
// 4. GAME SETTINGS
// =====================================================

const unsigned long redLightInterval = 1000;

const unsigned long minimumRandomWait = 1500;
const unsigned long maximumRandomWait = 4000;

const unsigned long trapMinimumWait = 3000;     // longer wait = room for fake beeps
const unsigned long trapMaximumWait = 6500;

const unsigned long targetMinimum = 5000;
const unsigned long targetMaximum = 15000;

const unsigned long reactionTimeout = 5000;     // no press after 5 s = NO PRESS
const unsigned long timeChallengeExtra = 10000; // time game: target + 10 s

const unsigned long idleDelay = 20000;          // idle mode after 20 s


// =====================================================
// 5. GAME MODES, PLAYER DATA AND RECORDS
// =====================================================

const byte MODE_NONE     = 0;
const byte MODE_REACTION = 1;
const byte MODE_TIME     = 2;
const byte MODE_TRAP     = 3;
const byte MODE_SURVIVAL = 4;

byte gameMode = MODE_NONE;

// Player status during a round
const byte ST_OUT     = 0;   // not playing this round
const byte ST_WAIT    = 1;   // playing, has not pressed yet
const byte ST_OK      = 2;   // pressed after GO, time recorded
const byte ST_FALSE   = 3;   // pressed before GO (false start / trapped)
const byte ST_NOPRESS = 4;   // did not press before the timeout

bool selected[4] = {false, false, false, false};   // chosen in the menu
bool playing[4]  = {false, false, false, false};   // still in the game
byte status[4]   = {ST_OUT, ST_OUT, ST_OUT, ST_OUT};

unsigned long playerTime[4] = {0, 0, 0, 0};
unsigned long playerDifference[4] = {0, 0, 0, 0};

unsigned long targetTime = 0;
unsigned long roundStartTime = 0;
unsigned long bestScore = 0;

int activePlayers = 0;
int winner = -1;

// Records in EEPROM
const unsigned long NO_RECORD = 0xFFFFFFFFUL;
const int EE_REACTION = 0;    // bytes 0..3
const int EE_TIME     = 4;    // bytes 4..7

unsigned long recordReaction = NO_RECORD;
unsigned long recordTime = NO_RECORD;
unsigned long recordShown = 0;     // value shown on the record screen

// Round results
const byte R_RESET = 0;
const byte R_DONE  = 1;


// =====================================================
// 6. OLED SCENES
// =====================================================

enum OLEDScene {
  WAKE,
  GAME_MENU,
  PLAYER_SELECT,
  TARGET_DISPLAY,
  COUNTDOWN,
  NERVOUS,
  GO_SCENE,
  FOCUSED,
  RESULTS,
  WINNER_SCENE,
  TIE_SCENE,
  FALSE_SCENE,
  RECORD_SCENE,
  IDLE_SCENE,
  OUT_SCENE,
  NOWIN_SCENE
};

OLEDScene currentScene = WAKE;

unsigned long lastFrame = 0;
unsigned long frameInterval = 80;
int frameNumber = 0;


void setScene(byte scene) {
  currentScene = (OLEDScene)scene;
  frameNumber = 0;
  lastFrame = 0;
}


// =====================================================
// 7. OLED HEADER AND TEXT HELPERS
// =====================================================

void drawHeader(const __FlashStringHelper* title) {

  oled.setTextSize(1);
  oled.setTextColor(WHITE);

  oled.setCursor(3, 2);
  oled.print(title);

  oled.drawLine(0, 13, 127, 13, WHITE);
}


void drawModeHeader() {

  if (gameMode == MODE_REACTION) {
    drawHeader(F("REACTION TEST"));
  } else if (gameMode == MODE_TIME) {
    drawHeader(F("TIME CHALLENGE"));
  } else if (gameMode == MODE_TRAP) {
    drawHeader(F("TRAP MODE"));
  } else {
    drawHeader(F("SURVIVAL"));
  }
}


// Prints a time like 0.245s on the OLED
void oledSeconds(unsigned long value) {

  oled.print(value / 1000);
  oled.print('.');

  unsigned int milliseconds = value % 1000;

  if (milliseconds < 100) oled.print('0');
  if (milliseconds < 10)  oled.print('0');

  oled.print(milliseconds);
  oled.print('s');
}


// =====================================================
// 8. OLED FACE
// =====================================================

enum Mouth {
  SMILE,
  SURPRISED,
  STRAIGHT,
  SAD,
  EXCITED
};


void drawFace(int cx, int cy, int eyeW, int eyeH, int gap,
              int movement, byte mouth, bool blink) {

  int leftX = cx - gap / 2 - eyeW + movement;
  int rightX = cx + gap / 2 + movement;

  int eyeY = cy - eyeH / 2;

  // Completely white eyes, no black pupils.

  if (blink) {

    oled.drawLine(leftX, cy, leftX + eyeW, cy, WHITE);
    oled.drawLine(rightX, cy, rightX + eyeW, cy, WHITE);

  } else {

    oled.fillRoundRect(leftX, eyeY, eyeW, eyeH, 7, WHITE);
    oled.fillRoundRect(rightX, eyeY, eyeW, eyeH, 7, WHITE);
  }

  // Mouth

  int mx = cx;
  int my = cy + eyeH / 2 + 5;

  switch (mouth) {

    case SMILE:
      oled.drawLine(mx - 9, my, mx - 5, my + 4, WHITE);
      oled.drawLine(mx - 5, my + 4, mx + 5, my + 4, WHITE);
      oled.drawLine(mx + 5, my + 4, mx + 9, my, WHITE);
      break;

    case SURPRISED:
      oled.drawRoundRect(mx - 4, my - 2, 9, 10, 4, WHITE);
      break;

    case STRAIGHT:
      oled.drawLine(mx - 8, my + 2, mx + 8, my + 2, WHITE);
      break;

    case SAD:
      oled.drawLine(mx - 9, my + 4, mx - 5, my, WHITE);
      oled.drawLine(mx - 5, my, mx + 5, my, WHITE);
      oled.drawLine(mx + 5, my, mx + 9, my + 4, WHITE);
      break;

    case EXCITED:
      oled.fillRoundRect(mx - 9, my - 2, 18, 9, 3, WHITE);
      break;
  }
}


// =====================================================
// 9. OLED EFFECTS
// =====================================================

void drawSweat(int x, int y) {
  oled.drawCircle(x, y, 3, WHITE);
  oled.drawLine(x, y - 5, x, y - 3, WHITE);
}


void drawStars(int offset) {
  oled.drawLine(10, 23 + offset, 10, 31 + offset, WHITE);
  oled.drawLine(6, 27 + offset, 14, 27 + offset, WHITE);

  oled.drawLine(117, 20 - offset, 117, 28 - offset, WHITE);
  oled.drawLine(113, 24 - offset, 121, 24 - offset, WHITE);
}


void drawEyebrows() {
  oled.drawLine(18, 18, 45, 20, WHITE);
  oled.drawLine(83, 20, 110, 18, WHITE);
}


void drawAngryEyebrows() {
  oled.drawLine(22, 17, 50, 23, WHITE);
  oled.drawLine(78, 23, 106, 17, WHITE);
}


// =====================================================
// 10. OLED ANIMATIONS
// =====================================================

void sceneWake() {

  drawHeader(F("SYSTEM START"));

  bool sleeping = frameNumber < 12;
  bool blink = frameNumber % 35 < 3;

  if (sleeping) {

    drawFace(64, 38, 29, 18, 8, 0, STRAIGHT, true);

    oled.setCursor(92, 19);
    oled.print('Z');

    oled.setCursor(103, 17);
    oled.print('z');

  } else {

    int eyeHeight = 24;

    if (frameNumber % 30 < 10) {
      eyeHeight = 29;
    }

    drawFace(64, 37, 31, eyeHeight, 10,
             (frameNumber / 8) % 3 - 1, SMILE, blink);
  }
}


void sceneGameMenu() {

  drawHeader(F("CHOOSE GAME"));

  int movement = frameNumber % 24 < 12 ? -3 : 3;

  drawFace(64, 35, 29, 21, 10, movement, SURPRISED,
           frameNumber % 35 < 3);

  oled.setTextSize(1);
  oled.setCursor(7, 56);
  oled.print(F("1RCT 2TIM 3TRP 4SRV"));
}


void scenePlayerSelect() {

  drawHeader(F("SELECT PLAYERS"));

  int movement = ((frameNumber / 8) % 3 - 1) * 3;

  drawFace(64, 36, 25, 19, 9, movement, SMILE,
           frameNumber % 40 < 3);

  oled.setTextSize(1);
  oled.setCursor(12, 56);
  oled.print(F("P1 P2 P3 P4"));
}


void sceneTarget() {

  drawHeader(F("TIME CHALLENGE"));

  int movement = frameNumber % 24 < 12 ? -2 : 2;

  drawFace(64, 37, 30, 23, 10, movement, STRAIGHT,
           frameNumber % 40 < 3);

  oled.setTextSize(1);
  oled.setCursor(46, 57);
  oled.print(F("FOCUS!"));
}


void sceneCountdown() {

  drawHeader(F("GET READY"));

  int light = (frameNumber / 13) % 4;
  int eyeHeight = light == 3 ? 27 : 19;

  drawFace(64, 36, 26, eyeHeight, 9, 0,
           light == 3 ? EXCITED : SURPRISED,
           frameNumber % 30 < 3);

  for (int i = 0; i < 3; i++) {

    int x = 34 + i * 30;

    if (i < light) {
      oled.fillCircle(x, 59, 4, WHITE);
    } else {
      oled.drawCircle(x, 59, 4, WHITE);
    }
  }
}


void sceneNervous() {

  if (gameMode == MODE_TRAP) {
    drawHeader(F("WATCH THE LIGHT"));
  } else {
    drawHeader(F("WAIT FOR GO"));
  }

  int movement = frameNumber % 20 < 10 ? -3 : 3;
  int eyeHeight = frameNumber % 16 < 8 ? 25 : 20;

  drawFace(64, 36, 30, eyeHeight, 10, movement, SURPRISED,
           frameNumber % 35 < 3);

  drawSweat(116, 24 + (frameNumber % 8));
}


void sceneGo() {

  drawHeader(F("GO! GO! GO!"));

  int eyeHeight = frameNumber % 15 < 8 ? 29 : 23;

  drawFace(64, 36, 33, eyeHeight, 10, 0, EXCITED,
           frameNumber % 18 < 2);

  oled.drawLine(2, 28, 12, 28, WHITE);
  oled.drawLine(116, 28, 126, 28, WHITE);

  oled.drawLine(4, 44, 14, 44, WHITE);
  oled.drawLine(114, 44, 124, 44, WHITE);
}


void sceneFocused() {

  drawModeHeader();

  drawEyebrows();

  int movement = frameNumber % 24 < 12 ? -2 : 2;

  drawFace(64, 36, 26, 19, 9, movement, STRAIGHT,
           frameNumber % 45 < 3);

  oled.setTextSize(1);
  oled.setCursor(43, 57);
  oled.print(F("FOCUSED"));
}


void sceneResults() {

  drawHeader(F("RESULTS"));

  int movement = frameNumber % 24 < 12 ? -2 : 2;

  drawFace(64, 36, 29, 22, 10, movement, SURPRISED,
           frameNumber % 35 < 3);

  oled.setTextSize(1);
  oled.setCursor(40, 57);
  oled.print(F("WHO WON?"));
}


void sceneWinner() {

  if (gameMode == MODE_SURVIVAL) {
    drawHeader(F("CHAMPION!"));
  } else {
    drawHeader(F("VICTORY!"));
  }

  bool blink = frameNumber % 35 < 4;

  if (blink) {

    drawFace(64, 36, 30, 23, 10, 0, SMILE, true);

  } else {

    oled.fillRoundRect(20, 20, 30, 25, 8, WHITE);
    oled.fillRoundRect(78, 20, 30, 25, 8, WHITE);

    drawStars((frameNumber / 5) % 4);

    oled.drawLine(54, 51, 59, 55, WHITE);
    oled.drawLine(59, 55, 69, 55, WHITE);
    oled.drawLine(69, 55, 74, 51, WHITE);
  }

  oled.setTextSize(1);
  oled.setCursor(43, 57);
  oled.print(F("PLAYER "));
  oled.print(winner + 1);
}


void sceneTie() {

  drawHeader(F("IT'S A TIE!"));

  int movement = frameNumber % 20 < 10 ? -3 : 3;

  drawFace(64, 36, 29, 22, 10, movement, SURPRISED,
           frameNumber % 35 < 3);

  oled.setTextSize(1);

  oled.setCursor(9, 57);
  oled.print('?');

  oled.setCursor(115, 57);
  oled.print('?');
}


// Angry / worried face after a false start
void sceneFalse() {

  if (gameMode == MODE_TRAP) {
    drawHeader(F("TRAPPED!"));
  } else {
    drawHeader(F("FALSE START!"));
  }

  drawAngryEyebrows();

  int shake = frameNumber % 4 < 2 ? -2 : 2;

  drawFace(64, 37, 28, 16, 12, shake, SAD, false);

  oled.setTextSize(1);
  oled.setCursor(34, 57);
  oled.print(F("TOO EARLY!"));
}


// Big celebration for a new exhibition record
void sceneRecord() {

  drawHeader(F("NEW RECORD!"));

  drawStars((frameNumber / 4) % 4);

  int eyeHeight = frameNumber % 10 < 5 ? 22 : 18;

  drawFace(64, 33, 28, eyeHeight, 10, 0, EXCITED,
           frameNumber % 30 < 2);

  oled.setTextSize(1);
  oled.setCursor(46, 57);
  oledSeconds(recordShown);
}


// Idle mode: the face looks around and calls people to play
void sceneIdle() {

  drawHeader(F("REACTION MASTER"));

  int look = (frameNumber / 10) % 4;
  int movement = (look == 0) ? -6 : (look == 2 ? 6 : 0);

  drawFace(64, 34, 26, 20, 10, movement, SMILE,
           frameNumber % 40 < 3);

  oled.setTextSize(1);

  if ((frameNumber / 15) % 2 == 0 || recordReaction == NO_RECORD) {
    oled.setCursor(31, 57);
    oled.print(F("PRESS START"));
  } else {
    oled.setCursor(31, 57);
    oled.print(F("BEST "));
    oledSeconds(recordReaction);
  }
}


// Survival: someone is eliminated
void sceneOut() {

  drawHeader(F("ELIMINATED!"));

  drawFace(64, 36, 28, 18, 10, 0, SAD, frameNumber % 25 < 3);

  drawSweat(110, 22 + (frameNumber % 8));

  oled.setTextSize(1);
  oled.setCursor(43, 57);
  oled.print(F("BYE BYE!"));
}


// Nobody made a valid press
void sceneNoWinner() {

  drawHeader(F("NO WINNER!"));

  int movement = frameNumber % 20 < 10 ? -2 : 2;

  drawFace(64, 36, 28, 18, 10, movement, SAD, frameNumber % 30 < 3);

  oled.setTextSize(1);
  oled.setCursor(37, 57);
  oled.print(F("TRY AGAIN"));
}


// =====================================================
// 11. OLED RENDERER
// =====================================================

void renderOLED() {

  oled.clearDisplay();

  switch (currentScene) {
    case WAKE:           sceneWake();         break;
    case GAME_MENU:      sceneGameMenu();     break;
    case PLAYER_SELECT:  scenePlayerSelect(); break;
    case TARGET_DISPLAY: sceneTarget();       break;
    case COUNTDOWN:      sceneCountdown();    break;
    case NERVOUS:        sceneNervous();      break;
    case GO_SCENE:       sceneGo();           break;
    case FOCUSED:        sceneFocused();      break;
    case RESULTS:        sceneResults();      break;
    case WINNER_SCENE:   sceneWinner();       break;
    case TIE_SCENE:      sceneTie();          break;
    case FALSE_SCENE:    sceneFalse();        break;
    case RECORD_SCENE:   sceneRecord();       break;
    case IDLE_SCENE:     sceneIdle();         break;
    case OUT_SCENE:      sceneOut();          break;
    case NOWIN_SCENE:    sceneNoWinner();     break;
  }

  oled.display();
}


void updateOLED() {

  unsigned long now = millis();

  if (now - lastFrame >= frameInterval) {
    lastFrame = now;
    frameNumber++;
    renderOLED();
  }
}


// =====================================================
// 12. LED CONTROL
// =====================================================

void allLightsOff() {

  for (byte i = 0; i < 3; i++) {
    digitalWrite(redLights[i], LOW);
  }

  digitalWrite(greenLight, LOW);
}


// Idle mode: the 4 LEDs chase each other to attract visitors
void updateIdleLights() {

  byte step = (millis() / 350) % 4;

  for (byte i = 0; i < 3; i++) {
    digitalWrite(redLights[i], step == i ? HIGH : LOW);
  }

  digitalWrite(greenLight, step == 3 ? HIGH : LOW);
}


// =====================================================
// 13. LCD HELPERS
// =====================================================

byte menuPage = 0;


void showMenuLine() {

  lcd.setCursor(0, 1);

  if (menuPage == 0) {
    lcd.print(F("P1=REACT P2=TIME"));
  } else {
    lcd.print(F("P3=TRAP  P4=SURV"));
  }
}


void showGameMenu() {

  lcd.clear();

  lcd.setCursor(0, 0);
  lcd.print(F("SELECT GAME"));

  showMenuLine();
}


void showModeChosen() {

  lcd.clear();
  lcd.setCursor(0, 0);

  if (gameMode == MODE_REACTION) {
    lcd.print(F("REACTION SPEED"));
  } else if (gameMode == MODE_TIME) {
    lcd.print(F("HIDDEN TIME"));
  } else if (gameMode == MODE_TRAP) {
    lcd.print(F("TRAP MODE"));
  } else {
    lcd.print(F("SURVIVAL"));
  }

  lcd.setCursor(0, 1);
  lcd.print(F("Press START"));
}


void showPlayerSelection() {

  lcd.clear();

  lcd.setCursor(0, 0);

  if (gameMode == MODE_SURVIVAL) {
    lcd.print(F("Players (min 2):"));
  } else {
    lcd.print(F("Select players:"));
  }

  lcd.setCursor(0, 1);

  for (byte i = 0; i < 4; i++) {

    lcd.print('P');
    lcd.print(i + 1);
    lcd.print(selected[i] ? '*' : '-');

    if (i < 3) {
      lcd.print(' ');
    }
  }
}


void printSeconds(unsigned long value) {

  lcd.print(value / 1000);
  lcd.print('.');

  unsigned int milliseconds = value % 1000;

  if (milliseconds < 100) lcd.print('0');
  if (milliseconds < 10)  lcd.print('0');

  lcd.print(milliseconds);
  lcd.print('s');
}


void printRecordLine() {

  lcd.print(F("Record: "));

  if (recordReaction == NO_RECORD) {
    lcd.print(F("---"));
  } else {
    printSeconds(recordReaction);
  }
}


void showIdleLCD() {

  lcd.clear();

  lcd.setCursor(0, 0);
  lcd.print(F("REACTION MASTER"));

  lcd.setCursor(0, 1);
  printRecordLine();
}


// =====================================================
// 14. WAIT SYSTEM
// =====================================================

// Waits "duration" ms while animating the OLED.
// Returns false if START/RESET was pressed.
bool waitWithReset(unsigned long duration) {

  unsigned long start = millis();

  while (millis() - start < duration) {

    updateButtons();
    updateOLED();

    if (buttonEvent[START]) {
      return false;
    }

    delay(2);
  }

  return true;
}


// =====================================================
// 15. SOUNDS AND MELODIES
// =====================================================
// Each melody is a list of {frequency Hz, duration ms} pairs, stored
// in Flash (PROGMEM) to save RAM.

const uint16_t MEL_START[]  PROGMEM = {660, 80,  880, 80,  1320, 140};
const uint16_t MEL_WIN[]    PROGMEM = {523, 120, 659, 120, 784, 120, 1047, 320};
const uint16_t MEL_RECORD[] PROGMEM = {784, 90,  988, 90,  1175, 90, 1568, 200,
                                       1175, 90, 1568, 350};
const uint16_t MEL_SAD[]    PROGMEM = {440, 180, 392, 180, 330, 180, 262, 450};

#define MEL_LEN(m) (sizeof(m) / (2 * sizeof(uint16_t)))


// Plays a melody while the OLED keeps animating.
// Returns false if START/RESET was pressed.
bool playMelody(const uint16_t* melody, byte notes) {

  for (byte i = 0; i < notes; i++) {

    uint16_t frequency = pgm_read_word(&melody[i * 2]);
    uint16_t duration  = pgm_read_word(&melody[i * 2 + 1]);

    tone(buzzer, frequency, duration);

    if (!waitWithReset(duration + 30)) {
      noTone(buzzer);
      return false;
    }
  }

  return true;
}


void soundCountdownBeep() { tone(buzzer, 880, 100); }
void soundGo()            { tone(buzzer, 1500, 300); }   // also the trap beep
void soundFalseStart()    { tone(buzzer, 150, 500); }
void soundClick()         { tone(buzzer, 1200, 40); }


// =====================================================
// 16. RECORDS (EEPROM)
// =====================================================

void loadRecords() {

  EEPROM.get(EE_REACTION, recordReaction);
  EEPROM.get(EE_TIME, recordTime);

  // A new Arduino has 0xFF everywhere = no record.
  if (recordReaction == 0) recordReaction = NO_RECORD;
  if (recordTime == 0)     recordTime = NO_RECORD;
}


void clearRecords() {

  recordReaction = NO_RECORD;
  recordTime = NO_RECORD;

  EEPROM.put(EE_REACTION, recordReaction);
  EEPROM.put(EE_TIME, recordTime);
}


// Shows the record screen with the special melody.
void celebrateRecord(unsigned long value) {

  recordShown = value;

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(F("** NEW RECORD **"));

  lcd.setCursor(0, 1);
  lcd.print('P');
  lcd.print(winner + 1);
  lcd.print(F("  "));
  printSeconds(value);

  setScene(RECORD_SCENE);

  digitalWrite(greenLight, HIGH);

  playMelody(MEL_RECORD, MEL_LEN(MEL_RECORD));
  waitWithReset(2000);

  digitalWrite(greenLight, LOW);
}


// Checks the current winner against the saved records.
// Returns true if a new record was set.
bool checkRecords() {

  if (winner < 0) {
    return false;
  }

  if (gameMode == MODE_TIME) {

    if (playerDifference[winner] < recordTime) {
      recordTime = playerDifference[winner];
      EEPROM.put(EE_TIME, recordTime);
      celebrateRecord(recordTime);
      return true;
    }

  } else {

    if (playerTime[winner] < recordReaction) {
      recordReaction = playerTime[winner];
      EEPROM.put(EE_REACTION, recordReaction);
      celebrateRecord(recordReaction);
      return true;
    }
  }

  return false;
}


// =====================================================
// 17. RESET DATA
// =====================================================

void clearPlayerData() {

  for (byte i = 0; i < 4; i++) {
    selected[i] = false;
    playing[i] = false;
    status[i] = ST_OUT;
    playerTime[i] = 0;
    playerDifference[i] = 0;
  }

  activePlayers = 0;
  winner = -1;
  bestScore = 0;
  targetTime = 0;
}


void resetToMenu() {

  clearPlayerData();

  gameMode = MODE_NONE;
  menuPage = 0;

  allLightsOff();
  noTone(buzzer);

  setScene(GAME_MENU);
  showGameMenu();
}


byte countPlaying() {

  byte count = 0;

  for (byte i = 0; i < 4; i++) {
    if (playing[i]) count++;
  }

  return count;
}


// =====================================================
// 18. GAME SELECTION (with idle mode)
// =====================================================

// Blocks until a game is chosen (P1..P4) and confirmed with START.
void gameSelection() {

  menuPage = 0;
  setScene(GAME_MENU);
  showGameMenu();

  unsigned long lastActivity = millis();
  unsigned long lastPage = millis();
  bool idle = false;

  while (true) {

    updateButtons();
    updateOLED();

    bool anyPress = false;

    for (byte i = 0; i < 5; i++) {
      if (buttonEvent[i]) anyPress = true;
    }

    // ---- Idle mode ----
    if (idle) {

      updateIdleLights();

      if (anyPress) {
        // The press only wakes the game up, it does not choose anything.
        idle = false;
        allLightsOff();
        soundClick();
        lastActivity = millis();
        gameMode = MODE_NONE;
        menuPage = 0;
        setScene(GAME_MENU);
        showGameMenu();
      }

      delay(2);
      continue;
    }

    if (anyPress) {
      lastActivity = millis();
    }

    if (millis() - lastActivity >= idleDelay) {
      idle = true;
      gameMode = MODE_NONE;
      setScene(IDLE_SCENE);
      showIdleLCD();
      continue;
    }

    // ---- Choose a game with P1..P4 ----
    for (byte i = 0; i < 4; i++) {

      if (buttonEvent[i]) {
        gameMode = i + 1;
        soundClick();
        showModeChosen();
      }
    }

    // The menu line alternates between the 4 games.
    if (gameMode == MODE_NONE && millis() - lastPage >= 2000) {
      lastPage = millis();
      menuPage ^= 1;
      showMenuLine();
    }

    // ---- Confirm ----
    if (buttonEvent[START]) {

      if (gameMode != MODE_NONE) {
        playMelody(MEL_START, MEL_LEN(MEL_START));
        return;
      }

      lcd.clear();
      lcd.print(F("Choose a game!"));

      waitWithReset(1000);

      showGameMenu();
    }

    delay(2);
  }
}


// =====================================================
// 19. PLAYER SELECTION
// =====================================================

// Blocks until enough players are selected and START is pressed.
bool selectPlayers() {

  clearPlayerData();

  setScene(PLAYER_SELECT);
  showPlayerSelection();

  byte minimumPlayers = (gameMode == MODE_SURVIVAL) ? 2 : 1;

  while (true) {

    updateButtons();
    updateOLED();

    for (byte i = 0; i < 4; i++) {

      if (buttonEvent[i]) {
        selected[i] = !selected[i];
        soundClick();
        showPlayerSelection();
      }
    }

    if (buttonEvent[START]) {

      activePlayers = 0;

      for (byte i = 0; i < 4; i++) {
        if (selected[i]) {
          activePlayers++;
        }
      }

      if (activePlayers >= minimumPlayers) {
        return true;
      }

      lcd.clear();

      if (minimumPlayers == 2) {
        lcd.print(F("Need 2+ players!"));
      } else {
        lcd.print(F("Select players!"));
      }

      waitWithReset(1000);

      showPlayerSelection();
    }

    delay(2);
  }
}


// =====================================================
// 20. TARGET DISPLAY (Hidden Time game)
// =====================================================

bool showTargetTime() {

  targetTime = random(targetMinimum, targetMaximum + 1);

  lcd.clear();

  lcd.setCursor(0, 0);
  lcd.print(F("TARGET: "));
  printSeconds(targetTime);

  lcd.setCursor(0, 1);
  lcd.print(F("Remember it!"));

  setScene(TARGET_DISPLAY);

  // Give players time to memorize the target.
  return waitWithReset(3000);
}


// =====================================================
// 21. FALSE START DETECTION
// =====================================================

// Marks player i as false start.
// Returns true if every player of the round is now out.
bool registerFalseStart(byte i) {

  status[i] = ST_FALSE;

  soundFalseStart();

  lcd.setCursor(0, 1);
  lcd.print('P');
  lcd.print(i + 1);

  if (gameMode == MODE_TRAP) {
    lcd.print(F(" TRAPPED!      "));
  } else {
    lcd.print(F(" TOO EARLY!    "));
  }

  setScene(FALSE_SCENE);

  for (byte p = 0; p < 4; p++) {
    if (status[p] == ST_WAIT) {
      return false;
    }
  }

  return true;
}


// Returns true if every player of the round is out.
bool checkFalseStarts() {

  for (byte i = 0; i < 4; i++) {

    if (status[i] == ST_WAIT && buttonEvent[i]) {

      if (registerFalseStart(i)) {
        return true;
      }
    }
  }

  return false;
}


// Waits before GO while watching for false starts.
// fake1 / fake2 = moments (ms) of fake beeps in Trap mode, 0 = none.
// Returns 0 = START pressed, 1 = wait completed, 2 = everyone is out.
byte waitBeforeGo(unsigned long duration,
                  unsigned long fake1, unsigned long fake2) {

  unsigned long start = millis();

  bool fake1Done = false;
  bool fake2Done = false;

  while (millis() - start < duration) {

    updateButtons();
    updateOLED();

    if (buttonEvent[START]) {
      return 0;
    }

    if (checkFalseStarts()) {
      return 2;
    }

    unsigned long elapsed = millis() - start;

    if (fake1 != 0 && !fake1Done && elapsed >= fake1) {
      fake1Done = true;
      soundGo();               // same sound as GO, but no green light!
    }

    if (fake2 != 0 && !fake2Done && elapsed >= fake2) {
      fake2Done = true;
      soundGo();
    }

    delay(2);
  }

  return 1;
}


// =====================================================
// 22. ONE ROUND (used by every game)
// =====================================================

// Plays one round for the players in playing[].
// Fills status[] and playerTime[].
// Returns R_RESET if START was pressed, R_DONE otherwise.
byte runRound(unsigned long timeout) {

  for (byte i = 0; i < 4; i++) {
    status[i] = playing[i] ? ST_WAIT : ST_OUT;
    playerTime[i] = 0;
    playerDifference[i] = 0;
  }

  allLightsOff();


  // ---- 1. Wait until the players release their buttons ----

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(F("GET READY!"));
  lcd.setCursor(0, 1);
  lcd.print(F("Release buttons"));

  setScene(COUNTDOWN);

  while (true) {

    bool allReleased = true;

    for (byte i = 0; i < 4; i++) {
      if (playing[i] && digitalRead(playerButtons[i]) == LOW) {
        allReleased = false;
      }
    }

    updateButtons();
    updateOLED();

    if (buttonEvent[START]) {
      return R_RESET;
    }

    if (allReleased) {
      break;
    }

    delay(5);
  }


  // ---- 2. Three red lights (pressing now = false start) ----

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(F("COUNTDOWN..."));

  setScene(COUNTDOWN);

  byte result;

  for (byte i = 0; i < 3; i++) {

    digitalWrite(redLights[i], HIGH);
    soundCountdownBeep();

    result = waitBeforeGo(redLightInterval, 0, 0);

    if (result == 0) {
      allLightsOff();
      return R_RESET;
    }

    if (result == 2) {
      allLightsOff();
      return R_DONE;
    }
  }


  // ---- 3. Random wait (+ fake beeps in Trap mode) ----

  bool trap = (gameMode == MODE_TRAP);

  unsigned long randomWait;
  unsigned long fake1 = 0;
  unsigned long fake2 = 0;

  if (trap) {

    randomWait = random(trapMinimumWait, trapMaximumWait + 1);

    fake1 = random(600, randomWait - 900);

    if (random(0, 2) == 1) {
      fake2 = fake1 + random(700, 1500);
      if (fake2 > randomWait - 500) {
        fake2 = 0;
      }
    }

  } else {
    randomWait = random(minimumRandomWait, maximumRandomWait + 1);
  }

  lcd.setCursor(0, 0);
  if (trap) {
    lcd.print(F("WATCH THE LIGHT!"));
  } else {
    lcd.print(F("WAIT FOR GO!    "));
  }

  if (currentScene != FALSE_SCENE) {
    setScene(NERVOUS);
  }

  result = waitBeforeGo(randomWait, fake1, fake2);

  if (result == 0) {
    allLightsOff();
    return R_RESET;
  }

  if (result == 2) {
    allLightsOff();
    return R_DONE;
  }


  // ---- 4. GO! ----

  for (byte i = 0; i < 3; i++) {
    digitalWrite(redLights[i], LOW);
  }

  // The OLED is drawn ONCE here and then frozen: drawing it takes
  // about 25 ms, which would make the measured times inaccurate.
  if (gameMode == MODE_TIME) {
    setScene(FOCUSED);
  } else {
    setScene(GO_SCENE);
  }

  frameNumber = 1;
  renderOLED();

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(F("GO! GO! GO!"));

  digitalWrite(greenLight, HIGH);
  soundGo();

  roundStartTime = millis();


  // ---- 5. Timing: buttons are read directly, nothing else ----

  while (true) {

    unsigned long elapsed = millis() - roundStartTime;

    bool someoneWaiting = false;

    for (byte i = 0; i < 4; i++) {

      if (status[i] == ST_WAIT) {

        if (digitalRead(playerButtons[i]) == LOW) {
          playerTime[i] = elapsed;
          status[i] = ST_OK;
        } else {
          someoneWaiting = true;
        }
      }
    }

    if (!someoneWaiting) {
      break;
    }

    if (elapsed >= timeout) {

      for (byte i = 0; i < 4; i++) {
        if (status[i] == ST_WAIT) {
          status[i] = ST_NOPRESS;
        }
      }

      break;
    }

    // START cancels the round.
    if (digitalRead(startButton) == LOW) {

      allLightsOff();

      while (digitalRead(startButton) == LOW) {
        delay(5);
      }

      syncButtons();
      return R_RESET;
    }
  }

  digitalWrite(greenLight, LOW);

  syncButtons();

  return R_DONE;
}


// =====================================================
// 23. CALCULATE DIFFERENCES (Hidden Time game)
// =====================================================

void calculateDifferences() {

  for (byte i = 0; i < 4; i++) {

    if (status[i] == ST_OK) {

      if (playerTime[i] >= targetTime) {
        playerDifference[i] = playerTime[i] - targetTime;
      } else {
        playerDifference[i] = targetTime - playerTime[i];
      }
    }
  }
}


// =====================================================
// 24. FIND WINNER (only valid presses count)
// =====================================================

unsigned long scoreOf(byte i) {
  return (gameMode == MODE_TIME) ? playerDifference[i] : playerTime[i];
}


void calculateWinner() {

  winner = -1;
  bestScore = 0xFFFFFFFFUL;

  for (byte i = 0; i < 4; i++) {

    if (status[i] == ST_OK && scoreOf(i) < bestScore) {
      bestScore = scoreOf(i);
      winner = i;
    }
  }
}


bool isTie() {

  if (winner < 0) {
    return false;
  }

  byte tiedPlayers = 0;

  for (byte i = 0; i < 4; i++) {
    if (status[i] == ST_OK && scoreOf(i) == bestScore) {
      tiedPlayers++;
    }
  }

  return tiedPlayers > 1;
}


// =====================================================
// 25. SHOW RESULTS
// =====================================================

// Returns false if START/RESET was pressed during the results.
bool showResults() {

  setScene(RESULTS);

  for (byte i = 0; i < 4; i++) {

    if (status[i] == ST_OUT) {
      continue;
    }

    lcd.clear();

    lcd.setCursor(0, 0);
    lcd.print('P');
    lcd.print(i + 1);
    lcd.print(F(": "));

    if (status[i] == ST_OK) {

      printSeconds(playerTime[i]);

      lcd.setCursor(0, 1);

      if (gameMode == MODE_TIME) {
        lcd.print(F("Diff: "));
        printSeconds(playerDifference[i]);
      } else {
        lcd.print(F("Reaction time"));
      }

    } else if (status[i] == ST_FALSE) {

      lcd.print(F("---"));
      lcd.setCursor(0, 1);

      if (gameMode == MODE_TRAP) {
        lcd.print(F("TRAPPED!"));
      } else {
        lcd.print(F("FALSE START"));
      }

    } else {

      lcd.print(F("---"));
      lcd.setCursor(0, 1);
      lcd.print(F("NO PRESS"));
    }

    if (!waitWithReset(2200)) {
      return false;
    }
  }

  // Show the target after everyone has finished.

  if (gameMode == MODE_TIME) {

    lcd.clear();

    lcd.setCursor(0, 0);
    lcd.print(F("TARGET: "));
    printSeconds(targetTime);

    lcd.setCursor(0, 1);
    lcd.print(F("Results ready"));

    if (!waitWithReset(2500)) {
      return false;
    }
  }

  return true;
}


// =====================================================
// 26. SHOW WINNER
// =====================================================

void showWinner() {

  lcd.clear();

  if (winner < 0) {

    lcd.setCursor(0, 0);
    lcd.print(F("NO WINNER!"));
    lcd.setCursor(0, 1);
    lcd.print(F("Nobody was valid"));

    setScene(NOWIN_SCENE);
    playMelody(MEL_SAD, MEL_LEN(MEL_SAD));
    return;
  }

  if (isTie()) {

    lcd.setCursor(0, 0);
    lcd.print(F("IT'S A TIE!"));

    lcd.setCursor(0, 1);
    lcd.print(F("Score: "));
    printSeconds(bestScore);

    setScene(TIE_SCENE);

  } else {

    lcd.setCursor(0, 0);
    lcd.print(F("PLAYER "));
    lcd.print(winner + 1);
    lcd.print(F(" WINS!"));

    lcd.setCursor(0, 1);

    if (gameMode == MODE_TIME) {
      lcd.print(F("Diff: "));
      printSeconds(playerDifference[winner]);
    } else {
      printSeconds(playerTime[winner]);
    }

    setScene(WINNER_SCENE);
  }

  digitalWrite(greenLight, HIGH);

  playMelody(MEL_WIN, MEL_LEN(MEL_WIN));
}


// =====================================================
// 27. SURVIVAL GAME
// =====================================================

// Returns false if START/RESET was pressed.
bool runSurvival() {

  for (byte i = 0; i < 4; i++) {
    playing[i] = selected[i];
  }

  byte roundNumber = 1;

  while (countPlaying() > 1) {

    // ---- Announce the round ----

    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print(F("ROUND "));
    lcd.print(roundNumber);

    lcd.setCursor(0, 1);
    lcd.print(F("Players left: "));
    lcd.print(countPlaying());

    setScene(FOCUSED);

    if (!waitWithReset(2000)) {
      return false;
    }

    // ---- Play ----

    if (runRound(reactionTimeout) == R_RESET) {
      return false;
    }

    calculateWinner();

    if (!showResults()) {
      return false;
    }

    checkRecords();      // the fastest of the round can set a record

    // ---- Who is out? ----

    byte alive = countPlaying();
    byte failed = 0;

    for (byte i = 0; i < 4; i++) {
      if (playing[i] && (status[i] == ST_FALSE || status[i] == ST_NOPRESS)) {
        failed++;
      }
    }

    bool out[4] = {false, false, false, false};

    if (failed == alive) {

      // Everybody failed: nobody is out, replay the round.
      lcd.clear();
      lcd.setCursor(0, 0);
      lcd.print(F("EVERYONE FAILED"));
      lcd.setCursor(0, 1);
      lcd.print(F("Replay round!"));

      setScene(NOWIN_SCENE);

      if (!playMelody(MEL_SAD, MEL_LEN(MEL_SAD))) return false;
      if (!waitWithReset(1500)) return false;

      continue;
    }

    if (failed > 0) {

      // False starts and no-press players are out.
      for (byte i = 0; i < 4; i++) {
        if (playing[i] && (status[i] == ST_FALSE || status[i] == ST_NOPRESS)) {
          out[i] = true;
        }
      }

    } else {

      // Everybody pressed: the slowest is out.
      int slowest = -1;
      unsigned long worst = 0;

      for (byte i = 0; i < 4; i++) {
        if (playing[i] && playerTime[i] >= worst) {
          worst = playerTime[i];
          slowest = i;
        }
      }

      out[slowest] = true;
    }

    // ---- Show who is out and who is left ----

    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print(F("OUT: "));

    for (byte i = 0; i < 4; i++) {
      if (out[i]) {
        lcd.print('P');
        lcd.print(i + 1);
        lcd.print(' ');
        playing[i] = false;
      }
    }

    lcd.setCursor(0, 1);
    lcd.print(F("LEFT: "));

    for (byte i = 0; i < 4; i++) {
      if (playing[i]) {
        lcd.print('P');
        lcd.print(i + 1);
        lcd.print(' ');
      }
    }

    setScene(OUT_SCENE);

    if (!playMelody(MEL_SAD, MEL_LEN(MEL_SAD))) return false;
    if (!waitWithReset(2000)) return false;

    roundNumber++;
  }

  // ---- Champion ----

  winner = -1;

  for (byte i = 0; i < 4; i++) {
    if (playing[i]) winner = i;
  }

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(F("CHAMPION: P"));
  lcd.print(winner + 1);

  lcd.setCursor(0, 1);
  lcd.print(F("Last one alive!"));

  setScene(WINNER_SCENE);

  digitalWrite(greenLight, HIGH);

  playMelody(MEL_WIN, MEL_LEN(MEL_WIN));

  return true;
}


// =====================================================
// 28. WAIT FOR RESTART
// =====================================================

void waitForRestart() {

  while (true) {

    updateButtons();
    updateOLED();

    if (buttonEvent[START]) {
      break;
    }

    delay(5);
  }
}


// =====================================================
// 29. RUN COMPLETE GAME
// =====================================================

void runGame() {

  // ---- Survival has its own loop of rounds ----

  if (gameMode == MODE_SURVIVAL) {

    if (runSurvival()) {
      waitForRestart();
    }

    resetToMenu();
    return;
  }

  // ---- Reaction, Hidden Time and Trap: one round ----

  for (byte i = 0; i < 4; i++) {
    playing[i] = selected[i];
  }

  unsigned long timeout = reactionTimeout;

  if (gameMode == MODE_TIME) {

    if (!showTargetTime()) {
      resetToMenu();
      return;
    }

    timeout = targetTime + timeChallengeExtra;

  } else {
    targetTime = 0;
  }

  if (runRound(timeout) == R_RESET) {
    resetToMenu();
    return;
  }

  if (gameMode == MODE_TIME) {
    calculateDifferences();
  }

  calculateWinner();

  if (!showResults()) {
    resetToMenu();
    return;
  }

  showWinner();

  if (!waitWithReset(2500)) {
    resetToMenu();
    return;
  }

  if (checkRecords()) {
    // Back to the winner face after the record celebration.
    if (winner >= 0) {
      setScene(isTie() ? TIE_SCENE : WINNER_SCENE);
    }
  }

  lcd.setCursor(0, 1);
  lcd.print(F("START = menu    "));

  waitForRestart();

  resetToMenu();
}


// =====================================================
// 30. SETUP
// =====================================================

void setup() {

  // Buttons first, so START can be checked at power on.
  for (byte i = 0; i < 5; i++) {
    pinMode(buttonPins[i], INPUT_PULLUP);
  }

  // Outputs.
  pinMode(buzzer, OUTPUT);

  for (byte i = 0; i < 3; i++) {
    pinMode(redLights[i], OUTPUT);
  }

  pinMode(greenLight, OUTPUT);

  allLightsOff();

  Wire.begin();

  // LCD.
  lcd.init();
  lcd.backlight();

  // OLED.
  if (!oled.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS)) {

    lcd.clear();
    lcd.print(F("OLED ERROR"));
    lcd.setCursor(0, 1);
    lcd.print(F("Check SDA/SCL"));

    while (true) {
      delay(100);
    }
  }

  oled.clearDisplay();
  oled.display();

  // Records.
  loadRecords();

  // Hold START while powering on = erase the records.
  if (digitalRead(startButton) == LOW) {

    clearRecords();

    lcd.clear();
    lcd.print(F("RECORDS CLEARED"));
    tone(buzzer, 600, 300);

    while (digitalRead(startButton) == LOW) {
      delay(10);
    }

    delay(800);
  }

  syncButtons();

  // Random seed (A0 must stay unconnected).
  randomSeed(analogRead(A0));

  // Wake-up animation.
  setScene(WAKE);

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(F("REACTION MASTER"));
  lcd.setCursor(0, 1);
  printRecordLine();

  unsigned long wakeStart = millis();

  while (millis() - wakeStart < 1800) {
    updateOLED();
    delay(5);
  }

  resetToMenu();
}


// =====================================================
// 31. MAIN LOOP
// =====================================================

void loop() {

  // 1) Choose the game (blocks until P1..P4 + START).
  if (gameMode == MODE_NONE) {
    gameSelection();
  }

  // 2) Choose the players (blocks until enough players + START),
  //    then play. runGame() always ends with resetToMenu().
  if (selectPlayers()) {
    runGame();
  }
}
