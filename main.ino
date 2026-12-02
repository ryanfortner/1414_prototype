#include <DIYables_4Digit7Segment_TM1637.h>
#include <Servo.h>

// Display Pins
#define DISP_CLK_PIN 2
#define DISP_DIO_PIN 3
// Button Pins
#define BUTTON_RED_PIN 6
#define BUTTON_RESET_PIN 5
#define BUTTON_YELLOW_PIN 4
// Buzzer Pin
#define BUZZER_PIN 11
// Servo Pins
#define SERVO_LEFT_PIN 9
#define SERVO_RIGHT_PIN 10

/* SHAKE SETTINGS */
const float CENTER = 90;
const float NORMAL_AMP = 8;       // degrees each side of center
const float NORMAL_HZ  = 4;       // swings per second
const unsigned long HOLD_MS = 150;  // shake keeps going this long after the last press/hold
const unsigned long DETACH_DELAY_MS = 200; // time to return to center before detaching

/* COMBO SETTINGS */
const unsigned long COMBO_WINDOW = 1000;  // all 3 presses must happen within this time

/* BEAM (servo + shake state) */
struct Beam {
  Servo servo;
  uint8_t pin = 0;
  float offset = 0; // per-beam mounting offset from CENTER
  bool active = false;
  unsigned long startMs = 0;
  unsigned long durationMs = 0;
  unsigned long detachAt = 0;
  float amplitude = 0;
  float freqHz = 0;
};
Beam leftBeam, rightBeam;

void writeAngle(Beam &s, float angle) {
  s.servo.writeMicroseconds(544 + angle * (2400 - 544) / 180.0);
}

void stopBeam(Beam &s) {
  s.active = false;
  s.amplitude = 0;
  writeAngle(s, CENTER + s.offset);
  if (!s.servo.attached()) {
    s.servo.attach(s.pin);
  }
  s.detachAt = millis() + DETACH_DELAY_MS;
}

// start or extend an already running shake
void shake(Beam &s, unsigned long durationMs, float amp, float hz) {
  unsigned long now = millis();
  s.detachAt = 0; // cancel any pending detach
  if (!s.servo.attached()) {
    s.servo.attach(s.pin);
  }

  if (!s.active) {
    s.active = true;
    s.startMs = now;
    s.durationMs = durationMs;
    s.amplitude = amp;
    s.freqHz = hz;
  } else {
    unsigned long wantEnd = now + durationMs;
    unsigned long curEnd = s.startMs + s.durationMs;
    if (wantEnd > curEnd) s.durationMs = wantEnd - s.startMs;
    if (amp >= s.amplitude) {   // stronger shake takes over amp + freq
      s.amplitude = amp;
      s.freqHz = hz;
    }
  }
}

// call every loop pass
void updateServo(Beam &s) {
  if (!s.active) {
    if (s.detachAt > 0 && (long)(millis() - s.detachAt) >= 0) {
      s.servo.detach();
      s.detachAt = 0;
    }
    return;
  }
  unsigned long elapsed = millis() - s.startMs;
  if (elapsed >= s.durationMs) {
    stopBeam(s);
    return;
  }
  float angle = CENTER + s.offset + s.amplitude * sin(2 * PI * s.freqHz * elapsed / 1000.0);
  writeAngle(s, angle);
}

/* BUTTONS */
struct Button {
  uint8_t pin;
  bool down = false;
  bool was = false;
  unsigned long lastEdge = 0;

  // returns true once per debounced press
  bool update(unsigned long now) {
    down = !digitalRead(pin);   // INPUT_PULLUP: pressed = LOW
    bool pressed = down && !was && (now - lastEdge > 25);
    if (pressed) lastEdge = now;
    was = down;
    return pressed;
  }
};
Button redBtn, yellowBtn, resetBtn;

/* COMBOS */
char comboBuf[3] = {0, 0, 0};
unsigned long comboTime[3] = {0, 0, 0};

void pushPress(char c) {
  comboBuf[0] = comboBuf[1];  comboTime[0] = comboTime[1];
  comboBuf[1] = comboBuf[2];  comboTime[1] = comboTime[2];
  comboBuf[2] = c;            comboTime[2] = millis();
}

bool matchCombo(const char *pattern) {
  for (int i = 0; i < 3; i++) if (comboBuf[i] != pattern[i]) return false;
  return (comboTime[2] - comboTime[0]) <= COMBO_WINDOW;
}

void clearCombo() {
  for (int i = 0; i < 3; i++) { comboBuf[i] = 0; comboTime[i] = 0; }
}

/* GAME STATE */
DIYables_4Digit7Segment_TM1637 display(DISP_CLK_PIN, DISP_DIO_PIN);
unsigned long previousMillis = 0;
const long interval = 1000;
int countdown = 30;

enum GameState { PLAYING, FINALE, GAME_OVER };
GameState state = PLAYING;

void resetGame() {
  stopBeam(leftBeam);
  stopBeam(rightBeam);
  clearCombo();
  countdown = 30;
  previousMillis = millis();
  state = PLAYING;
  display.print(countdown);
}

void checkCombos() {
  if (state != PLAYING) return; // combos only during play
  if (matchCombo("LRL")) { // green-blue-green: big finale shake on both
    state = FINALE;
    clearCombo();
  } else if (matchCombo("LLL")) { // the left's sabotage
    tone(BUZZER_PIN, 1000, 500);
    shake(rightBeam, 1200, NORMAL_AMP, NORMAL_HZ); // original: 1200, 45, 9
    clearCombo();
  } else if (matchCombo("RRR")) { // the right's sabotage
    tone(BUZZER_PIN, 500, 500);
    shake(leftBeam, 1200, NORMAL_AMP, NORMAL_HZ); // original: 1200, 45, 9
    clearCombo();
  }
}

void playGameOverTone() {
  // Classic descending 3-note game-over sound
  tone(BUZZER_PIN, 600, 200);
  delay(220);
  tone(BUZZER_PIN, 450, 200);
  delay(220);
  tone(BUZZER_PIN, 300, 500);
  delay(520);
  noTone(BUZZER_PIN);
}


/* ----------------------------------- SETUP ----------------------------------- */
void setup() {
  Serial.begin(115200);

  redBtn.pin = BUTTON_RED_PIN;
  yellowBtn.pin = BUTTON_YELLOW_PIN;
  resetBtn.pin = BUTTON_RESET_PIN;
  pinMode(BUTTON_RED_PIN, INPUT_PULLUP);
  pinMode(BUTTON_YELLOW_PIN, INPUT_PULLUP);
  pinMode(BUTTON_RESET_PIN, INPUT_PULLUP);

  display.begin();
  display.setBrightness(2);

  leftBeam.pin = SERVO_LEFT_PIN;
  rightBeam.pin = SERVO_RIGHT_PIN;
  leftBeam.offset = 90;
  rightBeam.offset = 90;

  resetGame();
}

/* LOOP */
void loop() {
  unsigned long now = millis();

  /* ---- buttons ---- */
  if (resetBtn.update(now)) resetGame();

  if (redBtn.update(now)) { pushPress('L'); checkCombos(); }
  if (yellowBtn.update(now))  { pushPress('R'); checkCombos(); }

  /* ---- countdown (non-blocking) ---- */
  if (state == PLAYING && now - previousMillis >= interval) {
    previousMillis = now;
    if (countdown > 0) {
      countdown--;
      display.print(countdown);
    }
    if (countdown == 0) {
      state = GAME_OVER;
      stopBeam(leftBeam);
      stopBeam(rightBeam);
      playGameOverTone();
    }
  }

  /* ---- finale -> game over (press reset to play again) ---- */
  if (state == FINALE && !leftBeam.active && !rightBeam.active) {
    state = GAME_OVER;
    stopBeam(leftBeam);
    stopBeam(rightBeam);
  }

  /* ---- drive servos ---- */
  updateServo(leftBeam);
  updateServo(rightBeam);

  // delay(15);
}
