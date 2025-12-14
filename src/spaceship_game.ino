/*
 * Lilygo T-Display S3 Scrollozós Lövöldözős Játék
 *
 * Egy egyszerű "space shooter" játék a T-Display S3-ra.
 * Irányítás:
 * - Bal gomb (GPIO 0): Mozgás balra
 * - Jobb gomb (GPIO 14): Mozgás jobbra
 *
 * Az űrhajó automatikusan tüzel. Kerüld ki az ellenségeket és lődd ki őket!
 *
 * KÖNYVTÁR BEÁLLÍTÁSA:
 * Győződj meg róla, hogy a `TFT_eSPI` könyvtár telepítve van,
 * és a `User_Setup_Select.h` fájlban a T-Display S3
 * beállítása van kiválasztva (pl. Setup206_LilyGo_T_Display_S3.h).
 */

#include <Arduino.h>
#include <TFT_eSPI.h>
#include <SPI.h>

// --- Gombok pinjei ---
#define PIN_BUTTON_1 0  // Bal gomb
#define PIN_BUTTON_2 14 // Jobb gomb

// --- Kijelző méretei (forgatás után) ---
#define SCREEN_WIDTH 170
#define SCREEN_HEIGHT 320

// --- Globális objektumok ---
TFT_eSPI tft = TFT_eSPI(SCREEN_WIDTH, SCREEN_HEIGHT);
TFT_eSprite canvas = TFT_eSprite(&tft); // Teljes képernyős puffer (sprite) a villódzásmentes rajzoláshoz

// --- Játékbeállítások ---
#define PLAYER_WIDTH 20
#define PLAYER_HEIGHT 20
#define PLAYER_SPEED 5
#define PLAYER_LIVES 3
#define PLAYER_EXPLOSION_TIME 2000 // ms (2 másodperc)

#define BULLET_WIDTH 4
#define BULLET_HEIGHT 8
#define BULLET_SPEED 8
#define MAX_BULLETS 15
// Eredeti cooldown törölve, helyette:
#define BULLET_COOLDOWN_START 450 // ms (Lassabb kezdés)
#define BULLET_COOLDOWN_FAST 250  // ms (50+ pont)
#define BULLET_COOLDOWN_DUAL 300  // ms (100+ pont, dupla lövés)

#define ENEMY_WIDTH 18
#define ENEMY_HEIGHT 18
#define MAX_ENEMIES 10
#define ENEMY_SPAWN_INTERVAL 800 // ms
#define ENEMY_SHOOT_COOLDOWN 1500 // ms

// Ellenség típusok
#define ENEMY_TYPE_BLUE 0
#define ENEMY_TYPE_PURPLE 1
#define ENEMY_TYPE_RED 2

// Ellenség sebességek
#define ENEMY_SPEED_BLUE 2
#define ENEMY_SPEED_PURPLE 4
#define ENEMY_SPEED_RED 6

#define MAX_ENEMY_BULLETS 20
#define ENEMY_BULLET_SPEED 9

#define STAR_COUNT 50
#define STAR_SPEED_MIN 1
#define STAR_SPEED_MAX 3

// --- ÚJ: Menü beállítások ---
#define GRAVITY 0.4f
#define BOUNCE_FACTOR -0.5f
#define TITLE_TEXT_SIZE 4

#define MAX_PARTICLES 50
#define PARTICLE_LIFE 30 // Képkocka

// --- Játékobjektum struktúrák ---
struct Player {
    int x, y;
    int lives;
    bool alive;
    bool isExploding;
    unsigned long explosionStartTime;
};

struct Bullet {
    int x, y;
    bool active;
};

struct Enemy {
    float x, y; // INT-ről FLOAT-ra váltás a simább mozgásért
    float originalX; // A kóválygás bázis pozíciója
    int speed;
    bool active;
    int type; // ENEMY_TYPE_...
    unsigned long lastShot;
};

struct Star {
    int x, y;
    int speed;
};

// Új struktúrák
struct EnemyBullet {
    int x, y;
    bool active;
};

struct Particle {
    float x, y;
    float dx, dy; // Sebesség
    int life;
    uint16_t color;
    bool active;
};

// --- Globális játékállapot ---
Player player;
Bullet bullets[MAX_BULLETS];
Enemy enemies[MAX_ENEMIES];
Star stars[STAR_COUNT];
EnemyBullet enemyBullets[MAX_ENEMY_BULLETS];
Particle particles[MAX_PARTICLES];

int score = 0;
bool gameOver = false;

unsigned long lastBulletTime = 0;
unsigned long lastEnemySpawnTime = 0;

// --- ÚJ: Játékállapot-gép ---
#define STATE_MENU 0
#define STATE_GAME 1
#define STATE_GAME_OVER 2
int gameState = STATE_MENU;

// --- ÚJ: Menü animációs változók ---
float attackY, attackVelY;
float spaceY, spaceVelY;
float attackTargetY;
float spaceTargetY;
bool attackLanded = false;
bool spaceLanded = false;
int fadeInAlpha = 0;


// --- Játék inicializálása ---
void initGame() {
    // Játékos beállítása
    player.x = SCREEN_WIDTH / 2 - PLAYER_WIDTH / 2;
    player.y = SCREEN_HEIGHT - PLAYER_HEIGHT - 5;
    player.lives = PLAYER_LIVES;
    player.alive = true;
    player.isExploding = false;
    player.explosionStartTime = 0;

    // Állapot resetelése
    score = 0;
    gameOver = false;

    // Objektum poolok inicializálása
    for (int i = 0; i < MAX_BULLETS; i++) {
        bullets[i].active = false;
    }
    for (int i = 0; i < MAX_ENEMIES; i++) {
        enemies[i].active = false;
    }

    // Új poolok inicializálása
    for (int i = 0; i < MAX_ENEMY_BULLETS; i++) {
        enemyBullets[i].active = false;
    }
    for (int i = 0; i < MAX_PARTICLES; i++) {
        particles[i].active = false;
    }

    // Csillagok inicializálása
    for (int i = 0; i < STAR_COUNT; i++) {
        stars[i].x = random(0, SCREEN_WIDTH);
        stars[i].y = random(0, SCREEN_HEIGHT);
        stars[i].speed = random(STAR_SPEED_MIN, STAR_SPEED_MAX + 1);
    }

    lastBulletTime = 0;
    lastEnemySpawnTime = 0;
}

// --- ÚJ: Menü inicializálása ---
void initMenu() {
    // Célpozíciók kiszámítása
    attackTargetY = (SCREEN_HEIGHT / 2.0f) - 5;
    spaceTargetY = attackTargetY - 35; // Kb. 1 karakter magasság (32px) + padding

    // Kezdőpozíciók (képernyőn kívül)
    attackY = -50.0f;
    attackVelY = 0.0f;
    spaceY = -100.0f;
    spaceVelY = 0.0f;
    
    // Animációs flag-ek resetelése
    attackLanded = false;
    spaceLanded = false;
    fadeInAlpha = 0;

    // A játékállapotok resetelése (fontos, ha a game over-ből jövünk)
    gameOver = false;
    player.lives = PLAYER_LIVES;
    player.alive = true;
    player.isExploding = false;
}

// --- setup() ---
void setup() {
    Serial.begin(115200);

    // Gombok beállítása (belső felhúzó ellenállással)
    pinMode(PIN_BUTTON_1, INPUT_PULLUP);
    pinMode(PIN_BUTTON_2, INPUT_PULLUP);

    // TFT inicializálása
    tft.init();
    tft.setRotation(0); // Álló mód (portré)
    tft.fillScreen(TFT_BLACK);

    // Sprite (canvas) létrehozása a pufferelt rajzoláshoz
    canvas.createSprite(SCREEN_WIDTH, SCREEN_HEIGHT);
    canvas.setTextWrap(false);

    // Véletlenszám-generátor indítása
    randomSeed(analogRead(0));

    // Játék indítása (a csillagok miatt)
    initGame();
    // De a menüvel kezdünk
    initMenu();
    gameState = STATE_MENU;
}

// --- Segédfüggvény: Lövedék létrehozása (MÓDOSÍTVA) ---
void spawnBullet(int xPos) {
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (!bullets[i].active) {
            bullets[i].active = true;
            bullets[i].x = xPos;
            bullets[i].y = player.y - BULLET_HEIGHT;
            return; // Kilépés, miután egyet létrehoztunk
        }
    }
}

// --- Segédfüggvény: Ellenség létrehozása ---
void spawnEnemy() {
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].active) {
            enemies[i].active = true;
            enemies[i].x = random(0, SCREEN_WIDTH - ENEMY_WIDTH);
            enemies[i].y = -ENEMY_HEIGHT; // A képernyő felett kezd
            enemies[i].originalX = enemies[i].x; // Bázis pozíció rögzítése
            
            // Típus és sebesség beállítása
            enemies[i].type = random(0, 3); // 0, 1, 2
            switch (enemies[i].type) {
                case ENEMY_TYPE_BLUE:
                    enemies[i].speed = ENEMY_SPEED_BLUE;
                    break;
                case ENEMY_TYPE_PURPLE:
                    enemies[i].speed = ENEMY_SPEED_PURPLE;
                    break;
                case ENEMY_TYPE_RED:
                    enemies[i].speed = ENEMY_SPEED_RED;
                    break;
            }
            enemies[i].lastShot = millis(); // Kezdeti lövés időzítő
            return; // Kilépés
        }
    }
}

// --- ÚJ Segédfüggvények ---

// Ellenség lövedék
void spawnEnemyBullet(int x, int y) {
    for (int i = 0; i < MAX_ENEMY_BULLETS; i++) {
        if (!enemyBullets[i].active) {
            enemyBullets[i].active = true;
            enemyBullets[i].x = x;
            enemyBullets[i].y = y;
            return;
        }
    }
}

// Robbanás effekt
void spawnExplosion(int x, int y, int count, uint16_t color) {
    for (int c = 0; c < count; c++) {
        for (int i = 0; i < MAX_PARTICLES; i++) {
            if (!particles[i].active) {
                particles[i].active = true;
                particles[i].x = x;
                particles[i].y = y;
                // Véletlenszerű irány és sebesség (-3.0 to +3.0)
                particles[i].dx = (random(-30, 31) / 10.0f); 
                particles[i].dy = (random(-30, 31) / 10.0f);
                particles[i].life = random(PARTICLE_LIFE / 2, PARTICLE_LIFE);
                particles[i].color = color;
                break; // Következő részecske
            }
        }
    }
}

// Játékos robbanásának indítása
void triggerPlayerExplosion() {
    if (player.isExploding) return; // Ne robbanjon kétszer

    player.isExploding = true;
    player.explosionStartTime = millis();
    player.lives--;

    // Létrehoz 30 részecskét a játékos pozíciójában
    spawnExplosion(player.x + PLAYER_WIDTH / 2, player.y + PLAYER_HEIGHT / 2, 30, TFT_CYAN);
}


// --- Bemenet kezelése ---
void handleInput() {
    // Ha a játékos robban, ne lehessen irányítani
    if (player.isExploding) return;

    // Bal gomb
    if (digitalRead(PIN_BUTTON_1) == LOW) {
        player.x -= PLAYER_SPEED;
    }
    // Jobb gomb
    if (digitalRead(PIN_BUTTON_2) == LOW) {
        player.x += PLAYER_SPEED;
    }

    // Határok ellenőrzése
    if (player.x < 0) player.x = 0;
    if (player.x > SCREEN_WIDTH - PLAYER_WIDTH) player.x = SCREEN_WIDTH - PLAYER_WIDTH;
}

// --- ÚJ: Bemenet kezelése a Menüben ---
void handleMenuInput() {
    // Csak akkor léphet tovább, ha az animáció befejeződött
    if (spaceLanded && (digitalRead(PIN_BUTTON_1) == LOW || digitalRead(PIN_BUTTON_2) == LOW)) {
        gameState = STATE_GAME;
        initGame(); // Játékállapot nullázása
        delay(500); // Pergésmentesítés
    }
}

// --- ÚJ: Bemenet kezelése a Game Over képernyőn ---
void handleGameOverInput() {
    if (digitalRead(PIN_BUTTON_1) == LOW || digitalRead(PIN_BUTTON_2) == LOW) {
        gameState = STATE_MENU;
        initMenu(); // Menü animáció nullázása
        delay(500); // Pergésmentesítés
    }
}


// --- ÚJ: Csillagok frissítése (különválasztva) ---
void updateStars() {
    // 1. Csillagok mozgatása (scrollozás)
    for (int i = 0; i < STAR_COUNT; i++) {
        stars[i].y += stars[i].speed;
        if (stars[i].y > SCREEN_HEIGHT) {
            stars[i].y = 0;
            stars[i].x = random(0, SCREEN_WIDTH);
        }
    }
}

// --- Játéklogika frissítése ---
void updateGame() {
    unsigned long currentTime = millis();

    // FRISSÍTÉS: Csillagok mozgatása a játék alatt is
    updateStars();

    // 1. Játékos "respawn" logikája
    if (player.isExploding) {
        if (currentTime - player.explosionStartTime > PLAYER_EXPLOSION_TIME) {
            player.isExploding = false;
            if (player.lives > 0) {
                // Vissza a kezdőpozícióba
                player.x = SCREEN_WIDTH / 2 - PLAYER_WIDTH / 2;
                player.y = SCREEN_HEIGHT - PLAYER_HEIGHT - 5;
            } else {
                player.alive = false;
                gameOver = true;
                // A gameState váltást a fő loop() kezeli
            }
        }
    }

    // 2. Lövedékek mozgatása
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (bullets[i].active) {
            bullets[i].y -= BULLET_SPEED;
            if (bullets[i].y < 0) {
                bullets[i].active = false;
            }
        }
    }


    // 3. Ellenségek mozgatása (MÓDOSÍTVA)
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (enemies[i].active) {
            enemies[i].y += enemies[i].speed; // Függőleges mozgás

            // Vízszintes mozgás (kóválygás)
            switch (enemies[i].type) {
                case ENEMY_TYPE_PURPLE:
                    // Kisebb kóválygás
                    enemies[i].x = enemies[i].originalX + sin(enemies[i].y * 0.05f) * 15;
                    break;
                case ENEMY_TYPE_RED:
                    // Nagyobb kóválygás
                    enemies[i].x = enemies[i].originalX + sin(enemies[i].y * 0.08f) * 30;
                    break;
                case ENEMY_TYPE_BLUE:
                default:
                    // A kék nem mozog oldra
                    break;
            }

            // Képernyő elhagyása (függőleges)
            if (enemies[i].y > SCREEN_HEIGHT) {
                enemies[i].active = false;
            }

            // Képernyő elhagyása (vízszintes) - fontos, hogy ne lőjön, ha kint van
            if (enemies[i].x < -ENEMY_WIDTH || enemies[i].x > SCREEN_WIDTH) {
                enemies[i].active = false; 
            }
        }
    }

    // 4. Lövedék "spawno" időzítő (MÓDOSÍTVA)
    // Csak akkor lő, ha él és nem robban
    if (player.alive && !player.isExploding) {
        
        // Dinamikus tűzgyorsaság
        unsigned long currentBulletCooldown = BULLET_COOLDOWN_START;
        if (score >= 100) { // 100 pont felett
            currentBulletCooldown = BULLET_COOLDOWN_DUAL;
        } else if (score >= 50) { // 50-99 pont között
            currentBulletCooldown = BULLET_COOLDOWN_FAST;
        }

        if (currentTime - lastBulletTime > currentBulletCooldown) {
            lastBulletTime = currentTime;
            
            if (score < 100) {
                // Sima lövés
                spawnBullet(player.x + (PLAYER_WIDTH / 2) - (BULLET_WIDTH / 2));
            } else {
                // Dupla lövés
                spawnBullet(player.x + 3); // Bal
                spawnBullet(player.x + PLAYER_WIDTH - BULLET_WIDTH - 3); // Jobb
            }
        }
    }

    // 5. Ellenség "spawno" időzítő
    if (currentTime - lastEnemySpawnTime > ENEMY_SPAWN_INTERVAL) {
        lastEnemySpawnTime = currentTime;
        spawnEnemy();
    }

    // 6. ÚJ: Ellenség lövés
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (enemies[i].active) {
            // Csak a lila és piros lő
            if (enemies[i].type == ENEMY_TYPE_PURPLE || enemies[i].type == ENEMY_TYPE_RED) {
                if (currentTime - enemies[i].lastShot > ENEMY_SHOOT_COOLDOWN) {
                    enemies[i].lastShot = currentTime;
                    spawnEnemyBullet(enemies[i].x + ENEMY_WIDTH / 2, enemies[i].y + ENEMY_HEIGHT);
                }
            }
        }
    }

    // 7. ÚJ: Ellenség lövedékeinek mozgatása
    for (int i = 0; i < MAX_ENEMY_BULLETS; i++) {
        if (enemyBullets[i].active) {
            enemyBullets[i].y += ENEMY_BULLET_SPEED;
            if (enemyBullets[i].y > SCREEN_HEIGHT) {
                enemyBullets[i].active = false;
            }
        }
    }

    // 8. ÚJ: Részecskék mozgatása (Robbanás)
    for (int i = 0; i < MAX_PARTICLES; i++) {
        if (particles[i].active) {
            particles[i].x += particles[i].dx;
            particles[i].y += particles[i].dy;
            particles[i].life--;
            if (particles[i].life <= 0) {
                particles[i].active = false;
            }
        }
    }


    // 9. Ütközésvizsgálat (AABB - Axis-Aligned Bounding Box)

    // Lövedék vs Ellenség
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (bullets[i].active) {
            for (int j = 0; j < MAX_ENEMIES; j++) {
                if (enemies[j].active) {
                    // AABB csekk
                    if (bullets[i].x < enemies[j].x + ENEMY_WIDTH &&
                        bullets[i].x + BULLET_WIDTH > enemies[j].x &&
                        bullets[i].y < enemies[j].y + ENEMY_HEIGHT &&
                        bullets[i].y + BULLET_HEIGHT > enemies[j].y)
                    { // <-- Ez a kapocs hiányzott (és a tartalma)
                        // Találat!
                        bullets[i].active = false;
                        enemies[j].active = false;
                        
                        // Pontszám növelése típus alapján (MÓDOSÍTVA)
                        switch (enemies[j].type) {
                            case ENEMY_TYPE_BLUE: score += 1; break;
                            case ENEMY_TYPE_PURPLE: score += 2; break;
                            case ENEMY_TYPE_RED: score += 3; break;
                            default: score += 1; break; // Hibaeset
                        }
                        
                        // Ellenség színének meghatározása a robbanáshoz
                        uint16_t enemyColor;
                        switch (enemies[j].type) {
                            case ENEMY_TYPE_BLUE:
                                enemyColor = TFT_BLUE;
                                break;
                            case ENEMY_TYPE_PURPLE:
                                enemyColor = TFT_MAGENTA;
                                break;
                            case ENEMY_TYPE_RED:
                                enemyColor = TFT_RED;
                                break;
                            default:
                                enemyColor = TFT_GREEN; // Hibaeset
                                break;
                        }
                        
                        // Találat robbanás (opcionális, de menő)
                        spawnExplosion(enemies[j].x + ENEMY_WIDTH / 2, enemies[j].y + ENEMY_HEIGHT / 2, 10, enemyColor);
                    }
                }
            }
        }
    }

    // Játékos vs Ellenség
    // Csak akkor, ha a játékos él és nem robban épp
    if (player.alive && !player.isExploding) {
        for (int i = 0; i < MAX_ENEMIES; i++) {
            if (enemies[i].active) {
                if (player.x < enemies[i].x + ENEMY_WIDTH &&
                    player.x + PLAYER_WIDTH > enemies[i].x &&
                    player.y < enemies[i].y + ENEMY_HEIGHT &&
                    player.y + PLAYER_HEIGHT > enemies[i].y)
                {
                    // Játékos eltalálva!
                    enemies[i].active = false; // Ellenség is megsemmisül
                    triggerPlayerExplosion();
                }
            }
        }

        // ÚJ: Játékos vs Ellenség Lövedéke
        for (int i = 0; i < MAX_ENEMY_BULLETS; i++) {
            if (enemyBullets[i].active) {
                // Egyszerűbb kör/téglalap ütközés (a lövedék közepe a játékosban van-e)
                if (enemyBullets[i].x > player.x &&
                    enemyBullets[i].x < player.x + PLAYER_WIDTH &&
                    enemyBullets[i].y > player.y &&
                    enemyBullets[i].y < player.y + PLAYER_HEIGHT)
                {
                    enemyBullets[i].active = false;
                    triggerPlayerExplosion();
                }
            }
        }
    }
} // <-- EZ A FŐ HIÁNYZÓ KAPOCS (az updateGame() vége)

// --- ÚJ: Menülogika frissítése ---
void updateMenu() {
    // Csillagok frissítése a háttérben
    updateStars();

    // 1. "Attack" szó animációja
    if (!attackLanded) {
        attackVelY += GRAVITY;
        attackY += attackVelY;
        if (attackY >= attackTargetY) {
            attackY = attackTargetY;
            attackVelY *= BOUNCE_FACTOR;
            // Ha már alig pattog, megállítjuk
            if (abs(attackVelY) < 0.5f) {
                attackVelY = 0;
                attackLanded = true;
            }
        }
    } 
    // 2. "Space" szó animációja (ha az "Attack" már leér)
    else if (!spaceLanded) {
        spaceVelY += GRAVITY;
        spaceY += spaceVelY;
        if (spaceY >= spaceTargetY) {
            spaceY = spaceTargetY;
            spaceVelY *= BOUNCE_FACTOR;
            if (abs(spaceVelY) < 0.5f) {
                spaceVelY = 0;
                spaceLanded = true;
            }
        }
    } 
    // 3. "Press key" beúsztatása
    else {
        if (fadeInAlpha < 255) {
            fadeInAlpha += 4; // Beúsztatás sebessége
            if (fadeInAlpha > 255) fadeInAlpha = 255;
        }
    }
}


// --- ÚJ: Csillagok rajzolása (különválasztva) ---
void drawStars() {
    for (int i = 0; i < STAR_COUNT; i++) {
        canvas.drawPixel(stars[i].x, stars[i].y, TFT_WHITE);
    }
}

// --- Grafika kirajzolása a pufferbe ---
void drawGame() {
    // 1. Puffer törlése (háttér)
    canvas.fillSprite(TFT_BLACK);

    // 2. Csillagok rajzolása
    drawStars();

    // 3. Ellenségek rajzolása (szörnyek)
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (enemies[i].active) {
            uint16_t enemyColor;
            uint16_t eyeColor = TFT_YELLOW;

            // Szín beállítása típus alapján
            switch (enemies[i].type) {
                case ENEMY_TYPE_BLUE:
                    enemyColor = TFT_BLUE;
                    break;
                case ENEMY_TYPE_PURPLE:
                    enemyColor = TFT_MAGENTA;
                    break;
                case ENEMY_TYPE_RED:
                    enemyColor = TFT_RED;
                    eyeColor = TFT_BLACK; // Piros alapon jobban látszik
                    break;
                default:
                    enemyColor = TFT_GREEN; // Hibaeset
                    break;
            }

            canvas.fillRect(enemies[i].x, enemies[i].y, ENEMY_WIDTH, ENEMY_HEIGHT, enemyColor);
            // "Szemek"
            canvas.fillRect(enemies[i].x + 4, enemies[i].y + 5, 3, 3, eyeColor);
            canvas.fillRect(enemies[i].x + ENEMY_WIDTH - 7, enemies[i].y + 5, 3, 3, eyeColor);
        }
    }

    // 4. Lövedékek rajzolása
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (bullets[i].active) {
            canvas.fillRect(bullets[i].x, bullets[i].y, BULLET_WIDTH, BULLET_HEIGHT, TFT_ORANGE);
        }
    }

    // 5. Játékos rajzolása (űrhajó)
    // Csak akkor rajzoljuk, ha él és nem robban
    if (player.alive && !player.isExploding) {
        // Egyszerű űrhajó forma
        canvas.fillTriangle(
            player.x + PLAYER_WIDTH / 2, player.y, // Csúcs
            player.x, player.y + PLAYER_HEIGHT,     // Bal alsó
            player.x + PLAYER_WIDTH, player.y + PLAYER_HEIGHT, // Jobb alsó
            TFT_CYAN
        );
        // "Pilótafülke"
        canvas.fillRect(player.x + PLAYER_WIDTH / 2 - 2, player.y + 8, 4, 4, TFT_WHITE);
    }

    // 6. ÚJ: Ellenség lövedékeinek rajzolása
    for (int i = 0; i < MAX_ENEMY_BULLETS; i++) {
        if (enemyBullets[i].active) {
            canvas.fillCircle(enemyBullets[i].x, enemyBullets[i].y, 3, TFT_YELLOW);
        }
    }

    // 7. ÚJ: Részecskék rajzolása
    for (int i = 0; i < MAX_PARTICLES; i++) {
        if (particles[i].active) {
            canvas.drawPixel(particles[i].x, particles[i].y, particles[i].color);
        }
    }


    // 8. UI (Pontszám és Élet) rajzolása
    canvas.setTextColor(TFT_WHITE, TFT_BLACK);
    canvas.setTextSize(2);
    canvas.setCursor(5, 5);
    canvas.print("Score: "); // Angolra cserélve
    canvas.print(score);

    // Élet ikonok rajzolása
    int iconWidth = 10;
    int iconHeight = 10;
    int iconSpacing = 4; // Kisebb térköz
    int startX = SCREEN_WIDTH - iconWidth - 5; // 5px a jobb széltől
    int startY = 5; // 5px a tetejétől

    for (int i = 0; i < player.lives; i++) {
        // Az ikonokat balra rajzoljuk
        int iconX = startX - i * (iconWidth + iconSpacing);
        
        // Kicsi űrhajó ikon
        canvas.fillTriangle(
            iconX + iconWidth / 2, startY, // Csúcs
            iconX, startY + iconHeight,     // Bal alsó
            iconX + iconWidth, startY + iconHeight, // Jobb alsó
            TFT_CYAN
        );
    }
}

// --- Game Over képernyő ---
void drawGameOver() {
    canvas.fillSprite(TFT_BLACK);

    // FRISSÍTÉS: Csillagok rajzolása a game over képernyőn is
    drawStars();

    canvas.setTextColor(TFT_RED);
    canvas.setTextSize(3);
    // Szöveg igazítása
    canvas.setCursor(18, SCREEN_HEIGHT / 2 - 30); // "Game Over!"
    canvas.print("Game Over!");

    canvas.setTextColor(TFT_WHITE);
    canvas.setTextSize(2);
    canvas.setCursor(30, SCREEN_HEIGHT / 2 + 10); // "Score: "
    canvas.print("Score: ");
    canvas.print(score);

    // Szöveg angolra cserélve
    canvas.setCursor(15, SCREEN_HEIGHT / 2 + 40);
    canvas.print("Press key to");
    canvas.setCursor(45, SCREEN_HEIGHT / 2 + 65);
    canvas.print("go menu");

    // Puffer kirakása a képernyőre (ez hiányzott korábban)
    // canvas.pushSprite(0, 0); // A loop() kezeli
}

// --- ÚJ: Menü kirajzolása ---
void drawMenu() {
    canvas.fillSprite(TFT_BLACK);
    
    // 1. Csillagok
    drawStars();

    // 2. Cím szövegek
    canvas.setTextDatum(MC_DATUM); // Középre igazítás (Middle Center)
    
    // "Attack"
    canvas.setTextSize(TITLE_TEXT_SIZE);
    canvas.setTextColor(TFT_RED);
    canvas.drawString("Attack", SCREEN_WIDTH / 2, (int)attackY);
    
    // "Space"
    canvas.setTextColor(TFT_CYAN);
    canvas.drawString("Space", SCREEN_WIDTH / 2, (int)spaceY);

    // 3. "Press key" beúsztatás
    if (spaceLanded) {
        canvas.setTextSize(2);
        // Szín interpolálása feketéből (0) fehérbe (255)
        uint16_t fadeColor = tft.color565(fadeInAlpha, fadeInAlpha, fadeInAlpha);
        canvas.setTextColor(fadeColor);
        canvas.drawString("Press Any Key", SCREEN_WIDTH / 2, (int)attackTargetY + 50);
    }

    canvas.setTextDatum(TL_DATUM); // Alaphelyzetbe állítás a játék UI-hoz
}


// --- Fő ciklus (loop) ---
void loop() {
    
    switch (gameState) {
        case STATE_MENU:
            handleMenuInput();
            updateMenu();
            drawMenu();
            canvas.pushSprite(0, 0); // Puffer kirakása
            break;

        case STATE_GAME:
            handleInput();
            updateGame();
            drawGame();
            canvas.pushSprite(0, 0); // Puffer kirakása
            
            // Állapotváltás, ha a játék véget ért
            if (gameOver) {
                gameState = STATE_GAME_OVER;
            }
            break;

        case STATE_GAME_OVER:
            // FRISSÍTÉS: Csillagok frissítése a game over alatt is
            updateStars();
            drawGameOver();
            handleGameOverInput(); // Kezeli a gombnyomást és a váltást
            canvas.pushSprite(0, 0); // Puffer kirakása
            break;
    }

    // Fő ciklus késleltetése
    delay(10); 
}
