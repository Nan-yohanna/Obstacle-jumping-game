/*
  ================================================================
  DINO JUMP - OLED + Joystick Edition
  ================================================================
  Chrome-Dino-style endless runner for a 128x64 SSD1306 OLED,
  controlled with a standard 2-axis analog joystick module.

  WIRING
  ------
  SSD1306 OLED (I2C):
    VCC -> 5V (or 3.3V, check your module)
    GND -> GND
    SCL -> A5 (Uno/Nano)
    SDA -> A4 (Uno/Nano)

  Joystick module:
    VRx -> A0   (not used, reserved for future left/right)
    VRy -> A1   (push UP = jump, push DOWN = duck)
    SW  -> D2   (press = jump, also used to restart after game over)
    +5V -> 5V
    GND -> GND

  LIBRARIES NEEDED (Library Manager):
    - Adafruit GFX Library
    - Adafruit SSD1306

  ================================================================
*/

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ---------- Display setup ----------
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// ---------- Pins ----------
#define PIN_VRX A0
#define PIN_VRY A1
#define PIN_SW  2

// ---------- Ground / physics ----------
const int GROUND_Y = 54;          // y coordinate of the ground line
const float GRAVITY = 0.9f;
const float JUMP_VELOCITY = -8.5f;

// ---------- Dino ----------
int dinoX = 12;
float dinoY = GROUND_Y;           // top-left y of dino sprite
float dinoVelY = 0;
bool isJumping = false;
bool isDucking = false;

const int DINO_W = 10;
const int DINO_H_STAND = 14;
const int DINO_H_DUCK = 8;

// ---------- Obstacles ----------
struct Obstacle {
  float x;
  int w;
  int h;
  bool active;
};

const int MAX_OBSTACLES = 3;
Obstacle obstacles[MAX_OBSTACLES];

// ---------- Game state ----------
float gameSpeed = 3.0f;
unsigned long score = 0;
unsigned long lastScoreTick = 0;
bool gameOver = false;
unsigned long lastSpawnCheck = 0;
int nextSpawnGap = 0;

// Debounce for the joystick button
bool lastSwState = HIGH;
unsigned long lastSwChange = 0;

void setup() {
  pinMode(PIN_SW, INPUT_PULLUP);

  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    // If init fails there's nothing we can do without serial,
    // just halt so we don't run with a dead display.
    while (true) {}
  }

  randomSeed(analogRead(A2)); // floating pin for entropy
  resetGame();
}

void loop() {
  if (gameOver) {
    handleGameOverInput();
    drawGameOverScreen();
    return;
  }

  readInput();
  updatePhysics();
  updateObstacles();
  updateScore();
  checkCollisions();
  drawGame();
}

// ---------------------------------------------------------------
// Input
// ---------------------------------------------------------------
void readInput() {
  int vry = analogRead(PIN_VRY);
  bool swPressed = (digitalRead(PIN_SW) == LOW);

  bool wantJump = swPressed || (vry < 300);   // stick pushed up
  bool wantDuck = (vry > 700);                // stick pushed down

  if (wantJump && !isJumping) {
    isJumping = true;
    dinoVelY = JUMP_VELOCITY;
  }

  // Can't duck mid-air; ducking only matters on the ground
  isDucking = wantDuck && !isJumping;
}

// ---------------------------------------------------------------
// Physics
// ---------------------------------------------------------------
void updatePhysics() {
  if (isJumping) {
    dinoVelY += GRAVITY;
    dinoY += dinoVelY;
    if (dinoY >= GROUND_Y) {
      dinoY = GROUND_Y;
      isJumping = false;
      dinoVelY = 0;
    }
  } else {
    dinoY = GROUND_Y;
  }
}

// ---------------------------------------------------------------
// Obstacles
// ---------------------------------------------------------------
void updateObstacles() {
  for (int i = 0; i < MAX_OBSTACLES; i++) {
    if (obstacles[i].active) {
      obstacles[i].x -= gameSpeed;
      if (obstacles[i].x + obstacles[i].w < 0) {
        obstacles[i].active = false;
      }
    }
  }

  if (millis() - lastSpawnCheck > 40) {
    lastSpawnCheck = millis();
    nextSpawnGap -= 40;
    if (nextSpawnGap <= 0) {
      spawnObstacle();
      // Gap scales down slightly as speed increases, with randomness
      int baseGap = 900 - (int)(gameSpeed * 40);
      if (baseGap < 350) baseGap = 350;
      nextSpawnGap = baseGap + random(0, 400);
    }
  }
}

void spawnObstacle() {
  for (int i = 0; i < MAX_OBSTACLES; i++) {
    if (!obstacles[i].active) {
      bool tall = random(0, 2) == 0;
      obstacles[i].active = true;
      obstacles[i].x = SCREEN_WIDTH + 2;
      obstacles[i].w = tall ? 6 : 10;
      obstacles[i].h = tall ? 16 : 8;
      return;
    }
  }
}

// ---------------------------------------------------------------
// Score / difficulty
// ---------------------------------------------------------------
void updateScore() {
  if (millis() - lastScoreTick > 100) {
    lastScoreTick = millis();
    score += 1;
    // Ramp difficulty gradually, cap it so it stays playable
    gameSpeed = 3.0f + (score / 100.0f) * 0.5f;
    if (gameSpeed > 9.0f) gameSpeed = 9.0f;
  }
}

// ---------------------------------------------------------------
// Collision
// ---------------------------------------------------------------
void checkCollisions() {
  int dh = isDucking ? DINO_H_DUCK : DINO_H_STAND;
  int dTop = (int)dinoY - dh;
  int dBottom = (int)dinoY;
  int dLeft = dinoX;
  int dRight = dinoX + DINO_W;

  for (int i = 0; i < MAX_OBSTACLES; i++) {
    if (!obstacles[i].active) continue;
    int oLeft = (int)obstacles[i].x;
    int oRight = oLeft + obstacles[i].w;
    int oTop = GROUND_Y - obstacles[i].h;
    int oBottom = GROUND_Y;

    bool overlapX = dRight > oLeft && dLeft < oRight;
    bool overlapY = dBottom > oTop && dTop < oBottom;

    if (overlapX && overlapY) {
      gameOver = true;
      return;
    }
  }
}

// ---------------------------------------------------------------
// Rendering
// ---------------------------------------------------------------
void drawGame() {
  display.clearDisplay();

  // Ground line
  display.drawLine(0, GROUND_Y + 1, SCREEN_WIDTH, GROUND_Y + 1, SSD1306_WHITE);

  // Dino
  int dh = isDucking ? DINO_H_DUCK : DINO_H_STAND;
  int dw = isDucking ? DINO_W + 4 : DINO_W;
  display.fillRect(dinoX, (int)dinoY - dh, dw, dh, SSD1306_WHITE);

  // Obstacles
  for (int i = 0; i < MAX_OBSTACLES; i++) {
    if (obstacles[i].active) {
      int top = GROUND_Y - obstacles[i].h;
      display.fillRect((int)obstacles[i].x, top, obstacles[i].w, obstacles[i].h, SSD1306_WHITE);
    }
  }

  // Score, top-right
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(90, 0);
  display.print(score);

  display.display();
}

void drawGameOverScreen() {
  display.clearDisplay();
  display.setTextSize(2);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(18, 16);
  display.print("GAME OVER");

  display.setTextSize(1);
  display.setCursor(20, 40);
  display.print("Score: ");
  display.print(score);

  display.setCursor(8, 54);
  display.print("Press SW to restart");
  display.display();
}

void handleGameOverInput() {
  bool sw = digitalRead(PIN_SW);
  unsigned long now = millis();
  if (sw != lastSwState && (now - lastSwChange) > 50) {
    lastSwChange = now;
    lastSwState = sw;
    if (sw == LOW) { // fresh press
      resetGame();
    }
  }
}

// ---------------------------------------------------------------
// Reset
// ---------------------------------------------------------------
void resetGame() {
  dinoY = GROUND_Y;
  dinoVelY = 0;
  isJumping = false;
  isDucking = false;
  score = 0;
  gameSpeed = 3.0f;
  gameOver = false;
  lastScoreTick = millis();
  lastSpawnCheck = millis();
  nextSpawnGap = 300;
  for (int i = 0; i < MAX_OBSTACLES; i++) obstacles[i].active = false;
}
