// 3D gameplay prototype for PS4 Piglet/OpenGL ES 2.0.
// Model order is resolved by name so adding assets does not break the scene.

static int game3d_model(const char* name) {
    for (int i = 0; i < MODEL_COUNT; ++i)
        if (strcmp(MODELS[i].name, name) == 0) return i;
    return -1;
}

static int game3d_pad = -1;
static bool game3d_padTried = false;
static int game3d_soldiers = 5;
static int game3d_crateHp = 5;
static int game3d_crateLevel = 0;
static int game3d_health = 5;
static int game3d_score = 0;
static float game3d_lane = 0.0f;
static float game3d_enemyX = 0.0f;
static float game3d_enemyZ = -7.0f;
static int game3d_frameNo = 0;

static void game3d_openPad() {
    if (game3d_padTried) return;
    game3d_padTried = true;
    sceUserServiceInitialize(nullptr);
    scePadInit();
    int32_t userId = 0;
    if (sceUserServiceGetInitialUser(&userId) >= 0)
        game3d_pad = scePadOpen(userId, ORBIS_PAD_PORT_TYPE_STANDARD, 0, nullptr);
    std::cout << "GAME3D: DualShock handle=" << game3d_pad << std::endl;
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
                        float sx, float sy, float sz, float angle) {
    if (model < 0 || model >= MODEL_COUNT) return;
    float M[16], MVP[16], N[16];
    game3d_transform(M, x, y, z, sx, sy, sz, angle);
    m4_mul(MVP, pv, M);
    m4_rotY(N, angle);
    float light[3] = {0.35f, 0.72f, 0.62f};
    glUniform3fv(v_light, 1, light);
    v_drawModel(model, MVP, N);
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
        game3d_openPad();
        modelSetup = true;
        std::cout << "GAME3D: models=" << MODEL_COUNT
                  << " Soldier=" << game3d_model("Soldier")
                  << " Boss=" << game3d_model("Boss")
                  << " box=" << game3d_model("box")
                  << " rifle=" << game3d_model("AssaultRifle_01") << std::endl;
    }

    const int soldierModel = game3d_model("Soldier");
    const int enemyModel = game3d_model("Boss");
    const int crateModel = game3d_model("box");
    const int rifleModel = game3d_model("AssaultRifle_01");

    ++game3d_frameNo;
    if (game3d_pad >= 0) {
        OrbisPadData pad{};
        if (scePadReadState(game3d_pad, &pad) >= 0 && pad.connected) {
            float axis = ((int)pad.leftStick.x - 128) / 127.0f;
            if (axis > -0.12f && axis < 0.12f) axis = 0.0f;
            game3d_lane += axis * 0.075f;
            if (game3d_lane < -3.2f) game3d_lane = -3.2f;
            if (game3d_lane >  3.2f) game3d_lane =  3.2f;
            if ((pad.buttons & ORBIS_PAD_BUTTON_SQUARE) && game3d_frameNo % 15 == 0) {
                game3d_soldiers = 5;
                game3d_crateHp = 5;
                game3d_crateLevel = 0;
                game3d_health = 5;
                game3d_score = 0;
                game3d_lane = 0.0f;
                game3d_enemyZ = -7.0f;
            }
        }
    }

    float P[16], CamRot[16], CamPos[16], V[16], PV[16];
    m4_perspective(P, 0.92f, 1920.0f / 1080.0f, 0.35f, 70.0f);
    m4_rotX(CamRot, -0.34f);
    m4_translate(CamPos, 0.0f, -5.2f, -12.5f);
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

    // Ground strip uses the supplied box mesh, flattened into a wide platform.
    game3d_draw(crateModel, PV, 0.0f, -0.42f, -1.0f, 5.2f, 0.10f, 11.5f, 0.0f);

    float crateX = ((game3d_crateLevel % 3) - 1) * 1.75f;
    if (game3d_crateHp > 0) {
        game3d_draw(crateModel, PV, crateX, 0.62f, -1.5f, 0.62f, 0.62f, 0.62f, 0.0f);
        float travel = (game3d_frameNo % 18) / 18.0f;
        game3d_draw(rifleModel, PV,
                    game3d_lane + (crateX - game3d_lane) * travel,
                    0.72f, 3.0f - travel * 4.0f,
                    0.035f, 0.035f, 0.035f, 1.5707963f);
        if (game3d_frameNo % 18 == 0) {
            --game3d_crateHp;
            if (game3d_crateHp <= 0) {
                game3d_score += 100;
                game3d_soldiers += 2;
                if (game3d_soldiers > 18) game3d_soldiers = 18;
                ++game3d_crateLevel;
                game3d_crateHp = 4 + game3d_crateLevel * 2;
                std::cout << "GAME3D: crate destroyed; squad=" << game3d_soldiers
                          << " score=" << game3d_score << std::endl;
            }
        }
    }

    for (int i = 0; i < game3d_soldiers; ++i) {
        int row = i / 5;
        int col = i % 5;
        float x = game3d_lane + ((float)col - 2.0f) * 0.72f;
        float z = 4.0f + row * 0.92f;
        game3d_draw(soldierModel, PV, x, 0.0f, z, 0.48f, 0.48f, 0.48f, 3.1415926f);
        game3d_draw(rifleModel, PV, x + 0.22f, 0.42f, z - 0.28f,
                    0.105f, 0.105f, 0.105f, 1.5707963f);
    }

    game3d_enemyZ += 0.008f;
    if (game3d_enemyZ > 3.0f) {
        game3d_enemyZ = -8.5f;
        --game3d_health;
        std::cout << "GAME3D: enemy reached squad; health=" << game3d_health << std::endl;
        if (game3d_health <= 0) {
            game3d_health = 5;
            game3d_score = 0;
            game3d_soldiers = 5;
            game3d_crateLevel = 0;
            game3d_crateHp = 5;
        }
    }
    // Three instances of the supplied boss mesh form the first zombie wave.
    for (int enemy = 0; enemy < 3; ++enemy) {
        float laneX = ((float)enemy - 1.0f) * 2.0f;
        float z = game3d_enemyZ - (float)enemy * 3.2f;
        game3d_draw(enemyModel, PV, laneX, 0.0f, z,
                    0.52f, 0.52f, 0.52f, 0.0f);
    }

    if (game3d_frameNo == 1)
        std::cout << "GAME3D: 3D battlefield started. Left stick moves squad; SQUARE resets." << std::endl;
}
