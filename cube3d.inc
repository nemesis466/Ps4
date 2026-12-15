    static std::pair<unsigned char*, uint64_t> findShader3d(const char* name) {
        for (OrbisShaderBlob* e{scePrecompiledShaderEntries}; e->ident != nullptr; ++e) {
            if (strcmp(name, e->ident) == 0) {
                return std::make_pair(static_cast<unsigned char*>(e->code), static_cast<uint64_t>(e->len));
            }
        }
        return std::make_pair(static_cast<unsigned char*>(nullptr), static_cast<uint64_t>(0));
    }

    // матрицы 4x4, хранятся по столбцам (как требует OpenGL)
    static void m4_identity(float* m) { for (int i = 0; i < 16; i++) m[i] = 0.0f; m[0] = m[5] = m[10] = m[15] = 1.0f; }
    static void m4_mul(float* out, const float* a, const float* b) {
        float r[16];
        for (int c = 0; c < 4; c++)
            for (int row = 0; row < 4; row++) {
                float s = 0.0f;
                for (int k = 0; k < 4; k++) s += a[k * 4 + row] * b[c * 4 + k];
                r[c * 4 + row] = s;
            }
        for (int i = 0; i < 16; i++) out[i] = r[i];
    }
    static void m4_translate(float* m, float x, float y, float z) { m4_identity(m); m[12] = x; m[13] = y; m[14] = z; }
    static void m4_scale(float* m, float s) { m4_identity(m); m[0] = m[5] = m[10] = s; }
    static void m4_rotY(float* m, float a) { m4_identity(m); float c = cosf(a), s = sinf(a); m[0] = c; m[2] = -s; m[8] = s; m[10] = c; }
    static void m4_rotX(float* m, float a) { m4_identity(m); float c = cosf(a), s = sinf(a); m[5] = c; m[6] = s; m[9] = -s; m[10] = c; }
    static void m4_perspective(float* m, float fovy, float aspect, float zn, float zf) {
        float f = 1.0f / tanf(fovy * 0.5f);
        for (int i = 0; i < 16; i++) m[i] = 0.0f;
        m[0] = f / aspect;
        m[5] = f;
        m[10] = (zf + zn) / (zn - zf);
        m[11] = -1.0f;
        m[14] = 2.0f * zf * zn / (zn - zf);
    }

    static GLuint g3_prog = 0, g3_tex = 0;
    static GLint g3_mvp = -1, g3_nrm = -1, g3_light = -1, g3_samp = -1, g3_aPos = -1, g3_aNrm = -1, g3_aUv = -1;
    static float g3_pos[36 * 4], g3_n[36 * 3], g3_uv[36 * 4];
    static bool g3_ready = false, g3_failed = false;

    static void g3_build() {
        // геометрия куба: 6 граней, у каждой нормаль и две оси
        const float faces[6][9] = {
            { 1, 0, 0,  0, 1, 0,  0, 0, 1},
            {-1, 0, 0,  0, 0, 1,  0, 1, 0},
            { 0, 1, 0,  0, 0, 1,  1, 0, 0},
            { 0,-1, 0,  1, 0, 0,  0, 0, 1},
            { 0, 0, 1,  1, 0, 0,  0, 1, 0},
            { 0, 0,-1,  0, 1, 0,  1, 0, 0}
        };
        const float cs[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        const int tri[6] = {0, 1, 2, 0, 2, 3};
        int vi = 0;
        for (int f = 0; f < 6; f++) {
            const float* F = faces[f];
            for (int t = 0; t < 6; t++) {
                int c = tri[t];
                float su = cs[c][0], sv = cs[c][1];
                g3_pos[vi * 4 + 0] = F[0] + su * F[3] + sv * F[6];
                g3_pos[vi * 4 + 1] = F[1] + su * F[4] + sv * F[7];
                g3_pos[vi * 4 + 2] = F[2] + su * F[5] + sv * F[8];
                g3_pos[vi * 4 + 3] = 1.0f;
                g3_n[vi * 3 + 0] = F[0];
                g3_n[vi * 3 + 1] = F[1];
                g3_n[vi * 3 + 2] = F[2];
                g3_uv[vi * 4 + 0] = (su + 1.0f) * 0.5f;
                g3_uv[vi * 4 + 1] = (sv + 1.0f) * 0.5f;
                g3_uv[vi * 4 + 2] = 0.0f;
                g3_uv[vi * 4 + 3] = 1.0f;
                vi++;
            }
        }

        auto vs = findShader3d("khronos/earth.vert");
        auto fs = findShader3d("khronos/earth.frag");
        if (vs.second == 0 || fs.second == 0) {
            std::cout << "3D: shaders not found" << std::endl;
            g3_failed = true;
            return;
        }
        GLuint v = glCreateShader(GL_VERTEX_SHADER);
        GLuint f = glCreateShader(GL_FRAGMENT_SHADER);
        g3_prog = glCreateProgram();
        glShaderBinary(1, &v, 0, vs.first, vs.second);
        glShaderBinary(1, &f, 0, fs.first, fs.second);
        glAttachShader(g3_prog, v);
        glAttachShader(g3_prog, f);
        glLinkProgram(g3_prog);
        std::cout << "3D: link glError=0x" << std::hex << glGetError() << std::dec << std::endl;

        g3_mvp = glGetUniformLocation(g3_prog, "u_modelViewProjMatrix");
        g3_nrm = glGetUniformLocation(g3_prog, "u_normalMatrix");
        g3_light = glGetUniformLocation(g3_prog, "lightDir");
        g3_samp = glGetUniformLocation(g3_prog, "sampler2d");
        g3_aPos = glGetAttribLocation(g3_prog, "vPosition");
        g3_aNrm = glGetAttribLocation(g3_prog, "vNormal");
        g3_aUv = glGetAttribLocation(g3_prog, "vTexCoord");
        std::cout << "3D: uniforms mvp=" << g3_mvp << " nrm=" << g3_nrm << " light=" << g3_light << " samp=" << g3_samp
                  << " attribs pos=" << g3_aPos << " nrm=" << g3_aNrm << " uv=" << g3_aUv << std::endl;
        if (g3_mvp < 0 || g3_nrm < 0 || g3_light < 0 || g3_samp < 0 || g3_aPos < 0 || g3_aNrm < 0 || g3_aUv < 0) {
            g3_failed = true;
            return;
        }

        // текстура 2x2 (оранжево-белая шахматка)
        unsigned char px[16] = {255, 140, 40, 255,  255, 240, 200, 255,
                                255, 240, 200, 255,  255, 140, 40, 255};
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glGenTextures(1, &g3_tex);
        glBindTexture(GL_TEXTURE_2D, g3_tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        std::cout << "3D: texture glError=0x" << std::hex << glGetError() << std::dec << std::endl;
    }

    static void g3_draw(const float* mvp, const float* nrm) {
        glUniformMatrix4fv(g3_mvp, 1, GL_FALSE, mvp);
        glUniformMatrix4fv(g3_nrm, 1, GL_FALSE, nrm);
        glDrawArrays(GL_TRIANGLES, 0, 36);
    }

    static void draw3dTest() {
        static int frame = 0;
        if (!g3_ready && !g3_failed) { g3_build(); g3_ready = !g3_failed; }
        if (g3_failed) return;
        frame++;

        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glUseProgram(g3_prog);
        float light[3] = {0.35f, 0.55f, 0.76f};
        glUniform3fv(g3_light, 1, light);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, g3_tex);
        glUniform1i(g3_samp, 0);
        glEnableVertexAttribArray(g3_aPos);
        glEnableVertexAttribArray(g3_aNrm);
        glEnableVertexAttribArray(g3_aUv);
        glVertexAttribPointer(g3_aPos, 4, GL_FLOAT, GL_FALSE, 0, g3_pos);
        glVertexAttribPointer(g3_aNrm, 3, GL_FLOAT, GL_FALSE, 0, g3_n);
        glVertexAttribPointer(g3_aUv, 4, GL_FLOAT, GL_FALSE, 0, g3_uv);

        float t = (float)frame * 0.02f;
        float P[16], V[16], PV[16];
        m4_perspective(P, 1.0472f, 1920.0f / 1080.0f, 0.5f, 50.0f);
        m4_translate(V, 0.0f, 0.0f, -6.0f);
        m4_mul(PV, P, V);

        // куб A: вращается
        float ry[16], rx[16], R[16], S[16], M[16], MVP[16];
        m4_rotY(ry, t);
        m4_rotX(rx, t * 0.6f);
        m4_mul(R, ry, rx);
        m4_scale(S, 1.2f);
        m4_mul(M, R, S);
        m4_mul(MVP, PV, M);
        g3_draw(MVP, R);

        // куб B: меньше, неподвижный, пересекается с A (проверка буфера глубины)
        float R2[16], rx2[16], ry2[16], T2[16], S2[16], TR[16], M2[16];
        m4_rotY(ry2, 0.5f);
        m4_rotX(rx2, 0.3f);
        m4_mul(R2, ry2, rx2);
        m4_translate(T2, 0.9f, 0.1f, 0.5f);
        m4_scale(S2, 0.7f);
        m4_mul(TR, T2, R2);
        m4_mul(M2, TR, S2);
        m4_mul(MVP, PV, M2);
        g3_draw(MVP, R2);

        if (frame == 2) {
            GLint depthBits = -1;
            glGetIntegerv(GL_DEPTH_BITS, &depthBits);
            std::cout << "3D: depthBits=" << depthBits << " glError=0x" << std::hex << glGetError() << std::dec << std::endl;
        }
    }

