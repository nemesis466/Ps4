// Playable 3D zombie squad game for PS4 Piglet / OpenGL ES 2.0.
// The renderer and model loader below are kept compatible with the known-good
// Piglet viewer build. Existing assets: Soldier, Boss, box, AssaultRifle_01.

static int game3d_model(const char* name) {
    for (int i = 0; i < MODEL_COUNT; ++i)
        if (strcmp(MODELS[i].name, name) == 0) return i;
    return -1;
}

struct Game3dEnemy {
    bool active;
    bool boss;
    float x;
    float z;
    int hp;
    int maxHp;
};

struct Game3dBullet {
    bool active;
    bool toCrate;
    int target;
    int life;
    float x;
    float z;
    float startX;
    float startZ;
    float targetX;
    float targetZ;
};

static int game3d_pad = -1;
static bool game3d_padTried = false;
static bool game3d_prevCross = false;
static bool game3d_prevSquare = false;
static bool game3d_prevOptions = false;
static bool game3d_prevUp = false;
static bool game3d_prevDown = false;
static bool game3d_prevLeft = false;
static bool game3d_prevRight = false;
static int game3d_state = 0; // 0 menu, 1 playing, 2 paused, 3 game over, 4 settings
static int game3d_menuSelection = 0;
static int game3d_quality = 1; // 0 low, 1 balanced, 2 high
static int game3d_sensitivity = 2;
static int game3d_cameraMode = 1;

static int game3d_soldiers = 5;
static int game3d_lives = 3;
static int game3d_weaponLevel = 1;
static int game3d_level = 1;
static int game3d_score = 0;
static int game3d_kills = 0;
static int game3d_waveSpawned = 0;
static int game3d_spawnTimer = 0;
static int game3d_fireTimer = 0;
static int game3d_crateHp = 5;
static int game3d_crateMaxHp = 5;
static int game3d_crateRespawn = 0;
static bool game3d_crateActive = true;
static float game3d_crateX = 0.0f;
static float game3d_crateZ = -7.0f;
static float game3d_lane = 0.0f;
static int game3d_frameNo = 0;
static int game3d_shotIndex = 0;
static bool game3d_bossSpawned = false;
static bool game3d_bossDefeated = false;
static Game3dEnemy game3d_enemies[12]{};
static Game3dBullet game3d_bullets[32]{};

static void game3d_reset() {
    game3d_state = 1;
    game3d_soldiers = 5;
    game3d_lives = 3;
    game3d_weaponLevel = 1;
    game3d_level = 1;
    game3d_score = 0;
    game3d_kills = 0;
    game3d_waveSpawned = 0;
    game3d_spawnTimer = 0;
    game3d_fireTimer = 0;
    game3d_crateHp = 5;
    game3d_crateMaxHp = 5;
    game3d_crateRespawn = 0;
    game3d_crateActive = true;
    game3d_crateX = 0.0f;
    game3d_crateZ = -7.0f;
    game3d_lane = 0.0f;
    game3d_frameNo = 0;
    game3d_shotIndex = 0;
    game3d_bossSpawned = false;
    game3d_bossDefeated = false;
    for (int i = 0; i < 12; ++i) game3d_enemies[i].active = false;
    for (int i = 0; i < 32; ++i) game3d_bullets[i].active = false;
}

// Pad initialization intentionally disabled in diagnostic build #51.
static void game3d_openPad() {
    if (game3d_padTried) return;
    game3d_padTried = true;

    std::cout << "GAME3D PAD: begin initialization" << std::endl;

    // Keep the initialization sequence from the user's known-working app,
    // but stop safely if one stage reports an error.
    OrbisUserServiceInitializeParams up{};
    up.priority = ORBIS_KERNEL_PRIO_FIFO_LOWEST;
    int userServiceResult = sceUserServiceInitialize(&up);
    std::cout << "GAME3D PAD: user service result=" << userServiceResult << std::endl;
    if (userServiceResult < 0) {
        std::cout << "GAME3D PAD: user service init failed; input disabled" << std::endl;
        return;
    }

    int32_t userId = 0;
    int userResult = sceUserServiceGetInitialUser(&userId);
    std::cout << "GAME3D PAD: get initial user result=" << userResult
              << " userId=" << userId << std::endl;
    if (userResult < 0) {
        std::cout << "GAME3D PAD: no initial user; input disabled" << std::endl;
        return;
    }

    int padInitResult = scePadInit();
    std::cout << "GAME3D PAD: pad init result=" << padInitResult << std::endl;
    if (padInitResult < 0) {
        std::cout << "GAME3D PAD: pad init failed; input disabled" << std::endl;
        return;
    }

    game3d_pad = scePadOpen(userId, 0, 0, nullptr);
    std::cout << "GAME3D PAD: open handle=" << game3d_pad << std::endl;
    if (game3d_pad < 0)
        std::cout << "GAME3D PAD: controller not available; input disabled" << std::endl;
}
static void game3d_transform(float* out, float x, float y, float z,
                             float sx, float sy, float sz, float angle) {
    float T[16], R[16], S[16], TR[16];
    m4_translate(T, x, y, z);
    m4_rotY(R, angle);
    m4_identity(S);
    S[0] = sx; S[5] = sy; S[10] = sz;
    m4_mul(TR, T, R);
    m4_mul(out, TR, S);
}

static void game3d_draw(int model, const float* pv, float x, float y, float z,
                        float sx, float sy, float sz, float angle,
                        float lr = 0.35f, float lg = 0.72f, float lb = 0.62f) {
    if (model < 0 || model >= MODEL_COUNT) return;
    float M[16], MVP[16], N[16];
    // Global 2x object scale requested; keep world spacing and camera independent.
    game3d_transform(M, x, y, z, sx * 2.0f, sy * 2.0f, sz * 2.0f, angle);
    m4_mul(MVP, pv, M);
    m4_rotY(N, angle);
    float light[3] = {0.72f + lr * 0.18f, 0.82f + lg * 0.12f, 0.92f + lb * 0.08f};
    glUniform3fv(v_light, 1, light);
    v_drawModel(model, MVP, N);
}

static int game3d_activeEnemies() {
    int n = 0;
    for (int i = 0; i < 12; ++i)
        if (game3d_enemies[i].active) ++n;
    return n;
}

static bool game3d_spawnEnemy(bool boss) {
    for (int i = 0; i < 12; ++i) {
        if (game3d_enemies[i].active) continue;
        Game3dEnemy& e = game3d_enemies[i];
        e.active = true;
        e.boss = boss;
        if (boss) {
            e.x = 0.0f;
            e.z = -12.0f;
            e.hp = 24 + game3d_level * 7;
        } else {
            e.x = ((game3d_waveSpawned % 3) - 1) * 2.1f;
            e.z = -11.0f - (game3d_waveSpawned % 2) * 1.4f;
            e.hp = 2 + game3d_level / 3;
        }
        e.maxHp = e.hp;
        return true;
    }
    return false;
}

static void game3d_nextLevel() {
    ++game3d_level;
    if (game3d_level > 99) game3d_level = 99;
    game3d_waveSpawned = 0;
    game3d_spawnTimer = 0;
    game3d_bossSpawned = false;
    game3d_bossDefeated = false;
    game3d_crateMaxHp = 4 + game3d_level / 2;
    if (game3d_crateMaxHp > 20) game3d_crateMaxHp = 20;
}

static int game3d_findTarget() {
    int best = -1;
    float bestDistance = 100000.0f;
    for (int i = 0; i < 12; ++i) {
        const Game3dEnemy& e = game3d_enemies[i];
        if (!e.active) continue;
        float dx = e.x - game3d_lane;
        float d = dx * dx * 1.8f + (e.z + 2.0f) * (e.z + 2.0f) * 0.12f;
        if (d < bestDistance) {
            bestDistance = d;
            best = i;
        }
    }
    return best;
}

static void game3d_damageCrate() {
    if (!game3d_crateActive) return;
    int damage = 1 + game3d_weaponLevel / 3;
    game3d_crateHp -= damage;
    if (game3d_crateHp <= 0) {
        game3d_crateActive = false;
        game3d_crateRespawn = 0;
        game3d_score += 150;
        game3d_soldiers += 2;
        if (game3d_soldiers > 30) game3d_soldiers = 30;
        if (game3d_weaponLevel < 5) ++game3d_weaponLevel;
        std::cout << "GAME3D: crate reward; squad=" << game3d_soldiers
                  << " weapon=" << game3d_weaponLevel
                  << " score=" << game3d_score << std::endl;
    }
}

static void game3d_damageEnemy(int index) {
    if (index < 0 || index >= 12) return;
    Game3dEnemy& e = game3d_enemies[index];
    if (!e.active) return;
    e.hp -= 1 + game3d_weaponLevel / 3;
    if (e.hp > 0) return;

    e.active = false;
    if (e.boss) {
        game3d_score += 500;
        game3d_bossDefeated = true;
        std::cout << "GAME3D: boss defeated" << std::endl;
    } else {
        game3d_score += 50;
        ++game3d_kills;
        if (game3d_kills % 4 == 0 && game3d_soldiers < 30)
            ++game3d_soldiers;
    }
}

static void game3d_fire() {
    if (game3d_soldiers <= 0) return;
    int target = game3d_findTarget();
    bool toCrate = (target < 0 && game3d_crateActive);
    if (target < 0 && !toCrate) return;

    int shots = 1 + game3d_soldiers / 9;
    if (shots > 4) shots = 4;
    for (int shot = 0; shot < shots; ++shot) {
        int slot = -1;
        for (int i = 0; i < 32; ++i) {
            if (!game3d_bullets[i].active) { slot = i; break; }
        }
        if (slot < 0) break;

        int soldier = game3d_shotIndex++ % game3d_soldiers;
        int row = soldier / 5;
        int col = soldier % 5;
        float sx = game3d_lane + ((float)col - 2.0f) * 0.62f;
        float sz = 3.4f + row * 0.72f;

        float tx = game3d_crateX;
        float tz = game3d_crateZ;
        if (target >= 0) {
            tx = game3d_enemies[target].x;
            tz = game3d_enemies[target].z;
        }

        Game3dBullet& b = game3d_bullets[slot];
        b.active = true;
        b.toCrate = toCrate;
        b.target = target;
        b.life = 18;
        b.x = sx;
        b.z = sz;
        b.startX = sx;
        b.startZ = sz;
        b.targetX = tx;
        b.targetZ = tz;
    }
}

static void game3d_updateBullets() {
    for (int i = 0; i < 32; ++i) {
        Game3dBullet& b = game3d_bullets[i];
        if (!b.active) continue;

        --b.life;
        float t = 1.0f - (float)b.life / 18.0f;
        float tx = b.targetX;
        float tz = b.targetZ;
        if (b.target >= 0 && b.target < 12 && game3d_enemies[b.target].active) {
            tx = game3d_enemies[b.target].x;
            tz = game3d_enemies[b.target].z;
        } else if (b.toCrate && game3d_crateActive) {
            tx = game3d_crateX;
            tz = game3d_crateZ;
        }
        b.x = b.startX + (tx - b.startX) * t;
        b.z = b.startZ + (tz - b.startZ) * t;

        if (b.life <= 0) {
            if (b.target >= 0) game3d_damageEnemy(b.target);
            else if (b.toCrate) game3d_damageCrate();
            b.active = false;
        }
    }
}

static void game3d_updateInput() {
    if (game3d_pad < 0) return;

    // Match the confirmed working project's read/edge-detection pattern.
    OrbisPadData d{};
    bool readOk = (scePadRead(game3d_pad, &d, 1) == 0);
    unsigned int buttons = readOk ? d.buttons : 0;

    bool cross = (buttons & ORBIS_PAD_BUTTON_CROSS) != 0;
    bool square = (buttons & ORBIS_PAD_BUTTON_SQUARE) != 0;
    bool options = (buttons & ORBIS_PAD_BUTTON_OPTIONS) != 0;
    bool up = (buttons & ORBIS_PAD_BUTTON_UP) != 0;
    bool down = (buttons & ORBIS_PAD_BUTTON_DOWN) != 0;
    bool left = (buttons & ORBIS_PAD_BUTTON_LEFT) != 0;
    bool right = (buttons & ORBIS_PAD_BUTTON_RIGHT) != 0;
    bool crossPressed = cross && !game3d_prevCross;
    bool squarePressed = square && !game3d_prevSquare;
    bool optionsPressed = options && !game3d_prevOptions;
    bool upPressed = up && !game3d_prevUp;
    bool downPressed = down && !game3d_prevDown;
    bool leftPressed = left && !game3d_prevLeft;
    bool rightPressed = right && !game3d_prevRight;
    game3d_prevCross = cross; game3d_prevSquare = square;
    game3d_prevOptions = options; game3d_prevUp = up; game3d_prevDown = down;
    game3d_prevLeft = left; game3d_prevRight = right;

    if (optionsPressed) {
        if (game3d_state == 1) game3d_state = 2;
        else if (game3d_state == 2) game3d_state = 0;
        else if (game3d_state == 4) game3d_state = 0;
        else game3d_state = 0;
        return;
    }
    if (game3d_state == 0) {
        if (upPressed || downPressed) game3d_menuSelection = 1 - game3d_menuSelection;
        if (crossPressed) {
            if (game3d_menuSelection == 0) game3d_reset();
            else game3d_state = 4;
        }
        return;
    }
    if (game3d_state == 4) {
        if (upPressed || downPressed) game3d_menuSelection = (game3d_menuSelection + 1) % 4;
        if (leftPressed || rightPressed) {
            int d = rightPressed ? 1 : -1;
            if (game3d_menuSelection == 0) game3d_quality = (game3d_quality + d + 3) % 3;
            if (game3d_menuSelection == 1) game3d_sensitivity = (game3d_sensitivity + d + 5) % 5;
            if (game3d_menuSelection == 2) game3d_cameraMode = 1 - game3d_cameraMode;
        }
        if (crossPressed && game3d_menuSelection == 3) game3d_state = 0;
        return;
    }

    float axis = ((int)d.leftStick.x - 128) / 127.0f;
    if (axis > -0.12f && axis < 0.12f) axis = 0.0f;
    game3d_lane += axis * (0.035f + game3d_sensitivity * 0.02f);
    if (game3d_lane < -3.2f) game3d_lane = -3.2f;
    if (game3d_lane > 3.2f) game3d_lane = 3.2f;

    if (squarePressed || (crossPressed && game3d_state == 3)) game3d_reset();
    else if (crossPressed && game3d_state == 2) game3d_state = 1;
}

static void game3d_update() {
    if (game3d_state != 1) return;

    ++game3d_frameNo;

    // Normal waves contain eight enemies. Every third level ends with a boss.
    ++game3d_spawnTimer;
    if (game3d_level % 3 == 0) {
        if (!game3d_bossSpawned && game3d_spawnTimer >= 90) {
            if (game3d_spawnEnemy(true)) game3d_bossSpawned = true;
        }
        if (game3d_bossDefeated) game3d_nextLevel();
    } else {
        int interval = 86 - game3d_level * 2;
        if (interval < 42) interval = 42;
        if (game3d_waveSpawned < 8 && game3d_spawnTimer >= interval) {
            if (game3d_spawnEnemy(false)) {
                ++game3d_waveSpawned;
                game3d_spawnTimer = 0;
            }
        }
        if (game3d_waveSpawned >= 8 && game3d_activeEnemies() == 0)
            game3d_nextLevel();
    }

    for (int i = 0; i < 12; ++i) {
        Game3dEnemy& e = game3d_enemies[i];
        if (!e.active) continue;
        float speed = e.boss ? 0.026f : (0.038f + game3d_level * 0.00055f);
        e.z += speed;
        if (e.z > 2.8f) {
            e.active = false;
            game3d_lives -= e.boss ? 2 : 1;
            game3d_soldiers -= e.boss ? 2 : 1;
            if (e.boss) { game3d_bossSpawned = false; game3d_spawnTimer = 0; }
        }
    }

    if (game3d_crateActive) {
        game3d_crateZ += 0.026f;
        if (game3d_crateZ > 2.5f) {
            game3d_crateActive = false;
            game3d_crateRespawn = 0;
            game3d_soldiers -= 2;
        }
    } else {
        ++game3d_crateRespawn;
        if (game3d_crateRespawn >= 150) {
            game3d_crateActive = true;
            game3d_crateZ = -12.0f;
            game3d_crateX = ((game3d_level + game3d_weaponLevel) % 3 - 1) * 2.1f;
            game3d_crateMaxHp = 4 + game3d_level / 2;
            if (game3d_crateMaxHp > 20) game3d_crateMaxHp = 20;
            game3d_crateHp = game3d_crateMaxHp;
        }
    }

    if (game3d_fireTimer > 0) --game3d_fireTimer;
    if (game3d_fireTimer == 0) {
        game3d_fire();
        int rate = 28 - game3d_weaponLevel * 3 - game3d_soldiers / 6;
        if (rate < 8) rate = 8;
        game3d_fireTimer = rate;
    }

    game3d_updateBullets();

    if (game3d_soldiers < 0) game3d_soldiers = 0;
    if (game3d_lives <= 0 || game3d_soldiers <= 0) {
        game3d_lives = 0;
        game3d_soldiers = 0;
        game3d_state = 3;
        std::cout << "GAME3D: game over; score=" << game3d_score
                  << " level=" << game3d_level << std::endl;
    }
}

static void game3d_uiRect(int x, int y, int w, int h,
                          float r, float g, float b) {
    if (w <= 0 || h <= 0) return;
    glScissor(x, 1080 - y - h, w, h);
    glClearColor(r, g, b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
}

static void game3d_uiDigit(int value, int x, int y, int s,
                           float r, float g, float b) {
    static const unsigned char masks[10] = {
        0x3f, 0x06, 0x5b, 0x4f, 0x66,
        0x6d, 0x7d, 0x07, 0x7f, 0x6f
    };
    if (value < 0 || value > 9) value = 0;
    unsigned char m = masks[value];
    if (m & 0x01) game3d_uiRect(x + 2*s, y,     3*s, s, r,g,b);
    if (m & 0x02) game3d_uiRect(x + 5*s, y + s, s, 3*s, r,g,b);
    if (m & 0x04) game3d_uiRect(x + 5*s, y + 5*s, s, 3*s, r,g,b);
    if (m & 0x08) game3d_uiRect(x + 2*s, y + 8*s, 3*s, s, r,g,b);
    if (m & 0x10) game3d_uiRect(x,       y + 5*s, s, 3*s, r,g,b);
    if (m & 0x20) game3d_uiRect(x,       y + s, s, 3*s, r,g,b);
    if (m & 0x40) game3d_uiRect(x + 2*s, y + 4*s, 3*s, s, r,g,b);
}

static void game3d_uiNumber(int value, int digits, int x, int y, int s,
                            float r, float g, float b) {
    if (value < 0) value = 0;
    int div = 1;
    for (int i = 1; i < digits; ++i) div *= 10;
    for (int i = 0; i < digits; ++i) {
        int digit = (value / div) % 10;
        game3d_uiDigit(digit, x + i * 8 * s, y, s, r, g, b);
        if (div > 1) div /= 10;
    }
}

static void game3d_drawHud() {
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_SCISSOR_TEST);

    // Three compact color-coded counters: squad, level and score.
    game3d_uiRect(22, 18, 164, 78, 0.035f, 0.075f, 0.14f);
    game3d_uiRect(194, 18, 150, 78, 0.10f, 0.075f, 0.025f);
    game3d_uiRect(352, 18, 270, 78, 0.025f, 0.11f, 0.075f);
    game3d_uiRect(34, 30, 8, 52, 0.12f, 0.48f, 1.0f);
    game3d_uiRect(206, 30, 8, 52, 1.0f, 0.68f, 0.12f);
    game3d_uiRect(364, 30, 8, 52, 0.12f, 0.95f, 0.48f);

    // Keep the HUD lightweight: counters are represented by bars to avoid
    // dozens of per-frame scissored clears from the seven-segment font.

    // Wave progress and remaining lives.
    game3d_uiRect(22, 108, 600, 14, 0.035f, 0.075f, 0.12f);
    float progress = (game3d_level % 3 == 0)
        ? (game3d_bossSpawned ? 0.72f : 0.18f)
        : (float)game3d_waveSpawned / 8.0f;
    if (progress < 0.0f) progress = 0.0f;
    if (progress > 1.0f) progress = 1.0f;
    game3d_uiRect(26, 112, (int)(592.0f * progress), 6,
                  0.95f, 0.62f, 0.16f);

    game3d_uiRect(22, 132, 150, 12, 0.035f, 0.075f, 0.12f);
    for (int i = 0; i < game3d_lives; ++i)
        game3d_uiRect(28 + i * 44, 135, 34, 6, 0.18f, 0.92f, 0.42f);

    if (game3d_level % 3 == 0 && game3d_bossSpawned) {
        int bossHp = 0, bossMax = 1;
        for (int i = 0; i < 12; ++i) {
            if (game3d_enemies[i].active && game3d_enemies[i].boss) {
                bossHp = game3d_enemies[i].hp;
                bossMax = game3d_enemies[i].maxHp;
                break;
            }
        }
        game3d_uiRect(680, 32, 560, 22, 0.15f, 0.025f, 0.035f);
        if (bossHp > 0)
            game3d_uiRect(684, 36, (int)(552.0f * bossHp / bossMax), 14,
                          0.95f, 0.14f, 0.12f);
    }

    if (game3d_state == 2 || game3d_state == 3) {
        game3d_uiRect(690, 390, 540, 230, 0.015f, 0.025f, 0.055f);
        game3d_uiRect(704, 404, 512, 202, 
                      game3d_state == 3 ? 0.24f : 0.12f,
                      game3d_state == 3 ? 0.025f : 0.10f,
                      game3d_state == 3 ? 0.035f : 0.20f);
        // Pause symbol or restart marker.
        if (game3d_state == 2) {
            game3d_uiRect(875, 458, 42, 100, 0.9f, 0.92f, 1.0f);
            game3d_uiRect(1003, 458, 42, 100, 0.9f, 0.92f, 1.0f);
        } else {
            game3d_uiNumber(game3d_score % 10000, 4, 820, 470, 7,
                            1.0f, 0.78f, 0.24f);
        }
    }

    glDisable(GL_SCISSOR_TEST);
    glClearColor(18.0f / 255.0f, 28.0f / 255.0f, 42.0f / 255.0f, 1.0f);
    glEnable(GL_DEPTH_TEST);
}

static void game3d_drawMenu() {
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_SCISSOR_TEST);
    game3d_uiRect(430, 210, 1060, 660, 0.015f, 0.025f, 0.055f);
    game3d_uiRect(452, 232, 1016, 616, 0.055f, 0.095f, 0.15f);
    game3d_uiRect(500, 300, 920, 118, game3d_menuSelection == 0 ? 0.12f : 0.07f,
                  0.24f, 0.32f);
    game3d_uiRect(500, 450, 920, 118, game3d_menuSelection == 1 ? 0.12f : 0.07f,
                  0.24f, 0.32f);
    if (game3d_state == 4) {
        for (int i = 0; i < 4; ++i) {
            float hi = (game3d_menuSelection == i) ? 0.22f : 0.08f;
            game3d_uiRect(500, 290 + i * 125, 920, 88, hi, 0.18f, 0.25f);
            game3d_uiRect(1240, 318 + i * 125, 130, 32, 0.15f, 0.85f, 0.68f);
        }
        game3d_uiNumber(game3d_quality + 1, 1, 1300, 330, 3, 1,1,1);
        game3d_uiNumber(game3d_sensitivity + 1, 1, 1300, 455, 3, 1,1,1);
        game3d_uiNumber(game3d_cameraMode + 1, 1, 1300, 580, 3, 1,1,1);
        game3d_uiRect(500, 665, 920, 88, game3d_menuSelection == 3 ? 0.20f : 0.08f,
                      0.22f, 0.32f);
    } else {
        game3d_uiRect(500, 600, 920, 118, 0.06f, 0.14f, 0.20f);
        game3d_uiNumber(1, 1, 900, 340, 9, 1,1,1);
        game3d_uiNumber(2, 1, 900, 490, 9, 1,1,1);
    }
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_DEPTH_TEST);
}

static void game3d_frame() {
    static bool modelSetup = false;
    if (!v_ready && !v_failed) {
        v_build();
        v_ready = !v_failed;
    }
    if (v_failed || MODEL_COUNT == 0) {
        glClearColor(0.10f, 0.02f, 0.03f, 1.0f);
        return;
    }

    if (!modelSetup) {
        game3d_reset();
        game3d_state = 0; // show main menu after initialization
        game3d_menuSelection = 0;
        modelSetup = true;
        std::cout << "GAME3D: models=" << MODEL_COUNT
                  << " Soldier=" << game3d_model("Soldier")
                  << " Boss=" << game3d_model("Boss")
                  << " box=" << game3d_model("box")
                  << " rifle=" << game3d_model("AssaultRifle_01")
                  << std::endl;
    }

    game3d_updateInput();
    game3d_update();

    const int soldierModel = game3d_model("Soldier");
    const int enemyModel = game3d_model("Boss");
    const int crateModel = game3d_model("box");
    const int rifleModel = game3d_model("AssaultRifle_01");

    float P[16], CamRot[16], CamPos[16], V[16], PV[16];
    m4_perspective(P, game3d_cameraMode ? 0.92f : 1.12f, 1920.0f / 1080.0f, 0.35f, 70.0f);
    m4_rotX(CamRot, 0.52f); // camera pitched down toward the playfield
    m4_translate(CamPos, 0.0f, -6.2f, -15.0f);
    m4_mul(V, CamRot, CamPos);
    m4_mul(PV, P, V);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_CULL_FACE);
    glUseProgram(v_prog);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(v_samp, 0);
    glEnableVertexAttribArray(v_aPos);
    glEnableVertexAttribArray(v_aNrm);
    glEnableVertexAttribArray(v_aUv);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // Ground and lane guides.
    game3d_draw(crateModel, PV, 0.0f, -0.42f, -1.0f,
                5.2f, 0.10f, 11.5f, 0.0f);
    if (game3d_quality > 0) {
        for (int lane = -1; lane <= 1; ++lane)
            game3d_draw(crateModel, PV, (float)lane * 2.1f, -0.30f, -2.0f,
                        0.035f, 0.012f, 8.8f, 0.0f,
                        0.55f, 0.62f, 0.72f);
    }

    // Reward crate.
    if (game3d_crateActive) {
        float pulse = 0.04f * sinf((float)game3d_frameNo * 0.08f);
        game3d_draw(crateModel, PV, game3d_crateX, 0.62f, game3d_crateZ,
                    0.62f + pulse, 0.62f + pulse, 0.62f + pulse,
                    0.0f, 0.92f, 0.72f, 0.28f);
    }

    // Squad: the Soldier asset already contains its weapon; skip redundant rifle mesh draws.
    int visibleSoldiers = game3d_soldiers;
    if (game3d_quality == 0 && visibleSoldiers > 8) visibleSoldiers = 8;
    for (int i = 0; i < visibleSoldiers; ++i) {
        int row = i / 5;
        int col = i % 5;
        float x = game3d_lane + ((float)col - 2.0f) * 0.62f;
        float z = 3.6f + row * 0.72f;
        game3d_draw(soldierModel, PV, x, 0.0f, z,
                    0.48f, 0.48f, 0.48f, 3.1415926f);
    }

    // Zombies and boss.
    for (int i = 0; i < 12; ++i) {
        const Game3dEnemy& e = game3d_enemies[i];
        if (!e.active) continue;
        float phase = (float)game3d_frameNo * 0.075f + (float)i;
        float sway = sinf(phase) * 0.16f;
        float bob = sinf(phase * 1.7f) * (e.boss ? 0.10f : 0.055f);
        float scale = e.boss ? 0.92f : 0.52f;
        game3d_draw(enemyModel, PV, e.x, bob, e.z,
                    scale, scale, scale, sway,
                    e.boss ? 0.85f : 0.68f,
                    e.boss ? 0.30f : 0.58f,
                    e.boss ? 0.24f : 0.48f);
    }

    // Projectile simulation remains active; omit per-bullet model draws to save GPU submissions.
    game3d_drawHud();
    if (game3d_state == 0 || game3d_state == 4) game3d_drawMenu();

    if (game3d_frameNo == 1)
        std::cout << "GAME3D: started. Left stick moves; CROSS pauses/resumes; SQUARE resets."
                  << std::endl;
}
