    // ===== просмотр 3D-моделей на видеокарте (Piglet) =====
    // перед этим файлом сборка вставляет models.inc (данные моделей)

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

    static const int V_MAXMODELS = 8;
    static const int V_MAXPARTS = 16;
    static GLuint v_prog = 0;
    static GLuint v_tex[V_MAXMODELS][V_MAXPARTS];
    static GLint v_mvp = -1, v_nrm = -1, v_light = -1, v_samp = -1, v_aPos = -1, v_aNrm = -1, v_aUv = -1;
    static bool v_ready = false, v_failed = false;

    static GLuint v_makeTexture(const ModelPart& part) {
        GLuint t = 0;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        bool done = false;
        if (part.png != nullptr) {
            int w = 0, h = 0, ch = 0;
            unsigned char* data = stbi_load_from_memory(part.png, part.pngLen, &w, &h, &ch, 4);
            if (data != nullptr && w > 0 && h > 0) {
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
                stbi_image_free(data);
                done = true;
            } else {
                std::cout << "3D: png decode failed" << std::endl;
            }
        }
        if (!done) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, part.color);
        }
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        return t;
    }

    static void v_build() {
        auto vs = findShader3d("khronos/earth.vert");
        auto fs = findShader3d("khronos/earth.frag");
        if (vs.second == 0 || fs.second == 0) {
            std::cout << "3D: shaders not found" << std::endl;
            v_failed = true;
            return;
        }
        GLuint v = glCreateShader(GL_VERTEX_SHADER);
        GLuint f = glCreateShader(GL_FRAGMENT_SHADER);
        v_prog = glCreateProgram();
        glShaderBinary(1, &v, 0, vs.first, vs.second);
        glShaderBinary(1, &f, 0, fs.first, fs.second);
        glAttachShader(v_prog, v);
        glAttachShader(v_prog, f);
        glLinkProgram(v_prog);
        v_mvp = glGetUniformLocation(v_prog, "u_modelViewProjMatrix");
        v_nrm = glGetUniformLocation(v_prog, "u_normalMatrix");
        v_light = glGetUniformLocation(v_prog, "lightDir");
        v_samp = glGetUniformLocation(v_prog, "sampler2d");
        v_aPos = glGetAttribLocation(v_prog, "vPosition");
        v_aNrm = glGetAttribLocation(v_prog, "vNormal");
        v_aUv = glGetAttribLocation(v_prog, "vTexCoord");
        std::cout << "3D: link glError=0x" << std::hex << glGetError() << std::dec
                  << " models=" << MODEL_COUNT << std::endl;
        if (v_mvp < 0 || v_nrm < 0 || v_light < 0 || v_samp < 0 || v_aPos < 0 || v_aNrm < 0 || v_aUv < 0) {
            std::cout << "3D: some inputs not found" << std::endl;
            v_failed = true;
            return;
        }
        for (int m = 0; m < MODEL_COUNT && m < V_MAXMODELS; m++) {
            const ModelDef& md = MODELS[m];
            int tris = 0;
            for (int p = 0; p < md.nparts && p < V_MAXPARTS; p++) {
                v_tex[m][p] = v_makeTexture(md.parts[p]);
                tris += md.parts[p].nverts / 3;
            }
            std::cout << "3D: model " << m << " " << md.name << " parts=" << md.nparts << " tris=" << tris << std::endl;
        }
        std::cout << "3D: textures glError=0x" << std::hex << glGetError() << std::dec << std::endl;
    }

    static void v_drawModel(int m, const float* mvp, const float* nrm) {
        const ModelDef& md = MODELS[m];
        glUniformMatrix4fv(v_mvp, 1, GL_FALSE, mvp);
        glUniformMatrix4fv(v_nrm, 1, GL_FALSE, nrm);
        for (int p = 0; p < md.nparts && p < V_MAXPARTS; p++) {
            const ModelPart& part = md.parts[p];
            glBindTexture(GL_TEXTURE_2D, v_tex[m][p]);
            glVertexAttribPointer(v_aPos, 4, GL_FLOAT, GL_FALSE, 0, part.pos);
            glVertexAttribPointer(v_aNrm, 3, GL_FLOAT, GL_FALSE, 0, part.nrm);
            glVertexAttribPointer(v_aUv, 4, GL_FLOAT, GL_FALSE, 0, part.uv);
            glDrawArrays(GL_TRIANGLES, 0, part.nverts);
        }
    }

    static void draw3dTest() {
        static int frame = 0;
        if (!v_ready && !v_failed) { v_build(); v_ready = !v_failed; }
        if (v_failed || MODEL_COUNT == 0) return;
        frame++;

        int mi = (frame / 240) % MODEL_COUNT;
        if (mi >= V_MAXMODELS) mi = 0;

        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glUseProgram(v_prog);
        glActiveTexture(GL_TEXTURE0);
        glUniform1i(v_samp, 0);
        glEnableVertexAttribArray(v_aPos);
        glEnableVertexAttribArray(v_aNrm);
        glEnableVertexAttribArray(v_aUv);

        float t = (float)frame * 0.02f;
        float P[16], V[16], PV[16];
        m4_perspective(P, 1.0472f, 1920.0f / 1080.0f, 0.5f, 50.0f);
        m4_translate(V, 0.0f, 0.0f, -3.3f);
        m4_mul(PV, P, V);

        float ry[16], rx[16], R[16], MVP[16];
        m4_rotY(ry, t);
        m4_rotX(rx, 0.18f);
        m4_mul(R, rx, ry);          // сначала крутим вокруг своей вертикали, потом наклоняем
        m4_mul(MVP, PV, R);

        // проход 1: основной свет (заменяет цвет на экране)
        float key[3] = {0.35f, 0.55f, 0.76f};
        glUniform3fv(v_light, 1, key);
        v_drawModel(mi, MVP, R);

        // проход 2: заполняющий свет с другой стороны, складывается с первым
        glBlendFunc(GL_ONE, GL_ONE);
        float fill[3] = {-0.55f, -0.25f, 0.40f};
        glUniform3fv(v_light, 1, fill);
        v_drawModel(mi, MVP, R);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        if (frame == 2) {
            GLint depthBits = -1;
            glGetIntegerv(GL_DEPTH_BITS, &depthBits);
            std::cout << "3D: depthBits=" << depthBits << " glError=0x" << std::hex << glGetError() << std::dec << std::endl;
        }
    }

