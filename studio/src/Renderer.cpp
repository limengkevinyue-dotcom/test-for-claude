#include "Renderer.h"

#include <cmath>
#include <cstdio>
#include <random>

namespace Studio {

// ---------------------------------------------------------------- math

Mat4 Mat4::identity() {
    Mat4 r{};
    r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.f;
    return r;
}

Mat4 Mat4::perspective(float fovy, float aspect, float n, float f) {
    Mat4 r{};
    const float t = 1.f / std::tan(fovy * 0.5f);
    r.m[0] = t / aspect;
    r.m[5] = t;
    r.m[10] = (f + n) / (n - f);
    r.m[11] = -1.f;
    r.m[14] = 2.f * f * n / (n - f);
    return r;
}

static void normalize3(float v[3]) {
    const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (l > 0.f) {
        v[0] /= l, v[1] /= l, v[2] /= l;
    }
}

Mat4 Mat4::lookAt(const float e[3], const float c[3], const float up[3]) {
    float f[3] = { c[0] - e[0], c[1] - e[1], c[2] - e[2] };
    normalize3(f);
    float s[3] = { f[1] * up[2] - f[2] * up[1], f[2] * up[0] - f[0] * up[2], f[0] * up[1] - f[1] * up[0] };
    normalize3(s);
    const float u[3] = { s[1] * f[2] - s[2] * f[1], s[2] * f[0] - s[0] * f[2], s[0] * f[1] - s[1] * f[0] };
    Mat4 r = identity();
    r.m[0] = s[0], r.m[4] = s[1], r.m[8] = s[2];
    r.m[1] = u[0], r.m[5] = u[1], r.m[9] = u[2];
    r.m[2] = -f[0], r.m[6] = -f[1], r.m[10] = -f[2];
    r.m[12] = -(s[0] * e[0] + s[1] * e[1] + s[2] * e[2]);
    r.m[13] = -(u[0] * e[0] + u[1] * e[1] + u[2] * e[2]);
    r.m[14] = f[0] * e[0] + f[1] * e[1] + f[2] * e[2];
    return r;
}

Mat4 Mat4::operator*(const Mat4& o) const {
    Mat4 r{};
    for (int c = 0; c < 4; ++c) {
        for (int rr = 0; rr < 4; ++rr) {
            float sum = 0.f;
            for (int k = 0; k < 4; ++k) {
                sum += m[k * 4 + rr] * o.m[c * 4 + k];
            }
            r.m[c * 4 + rr] = sum;
        }
    }
    return r;
}

void Camera::eye(float out[3]) const {
    out[0] = target[0] + distance * std::cos(pitch) * std::cos(yaw);
    out[1] = target[1] + distance * std::cos(pitch) * std::sin(yaw);
    out[2] = target[2] + distance * std::sin(pitch);
}

Mat4 Camera::view() const {
    float e[3];
    eye(e);
    const float up[3] = { 0.f, 0.f, 1.f };
    return Mat4::lookAt(e, target, up);
}

Mat4 Camera::projection(float aspect) const {
    return Mat4::perspective(fovy, aspect, distance * 0.001f, distance * 100.f);
}

// ---------------------------------------------------------------- shaders

static const char* kParticleVs = R"(#version 330 core
layout(location = 0) in vec4 aPos;   // xyz + radius
layout(location = 1) in vec3 aColor;
uniform mat4 uView;
uniform mat4 uProj;
uniform float uViewportH;
uniform float uScale;
uniform int uStyle;
out vec3 vColor;
out float vFade;
void main() {
    vec4 viewPos = uView * vec4(aPos.xyz, 1.0);
    gl_Position = uProj * viewPos;
    float halo = (uStyle == 0) ? 2.0 : 1.0;
    float px = aPos.w * uScale * halo * uProj[1][1] * uViewportH / max(gl_Position.w, 1e-6);
    // keep sub-pixel particles visible, but dim them so the total light is conserved
    float minPx = (uStyle == 0) ? 3.0 : 2.0;
    vFade = clamp((px * px) / (minPx * minPx), 0.25, 1.0);
    gl_PointSize = clamp(px, minPx, 256.0);
    vColor = aColor;
}
)";

static const char* kParticleFs = R"(#version 330 core
in vec3 vColor;
in float vFade;
uniform int uStyle;
uniform float uIntensity;
out vec4 frag;
void main() {
    vec2 p = gl_PointCoord * 2.0 - 1.0;
    float d2 = dot(p, p);
    if (d2 > 1.0) discard;
    if (uStyle == 0) {
        // soft glowing sprite: bright core with a gaussian halo
        float core = exp(-d2 * 18.0);
        float halo = exp(-d2 * 4.0) * 0.35;
        frag = vec4(vColor * (core + halo) * uIntensity * vFade, 1.0);
    } else {
        // lit sphere impostor
        vec3 n = vec3(p.x, -p.y, sqrt(1.0 - d2));
        vec3 l = normalize(vec3(-0.45, 0.55, 0.70));
        float diff = max(dot(n, l), 0.0);
        float rim = pow(1.0 - n.z, 3.0) * 0.35;
        float spec = pow(max(dot(reflect(-l, n), vec3(0, 0, 1)), 0.0), 24.0) * 0.25;
        vec3 c = vColor * (0.10 + 0.95 * diff) + vec3(spec) + vColor * rim;
        frag = vec4(c * uIntensity, 1.0);
    }
}
)";

static const char* kStarVs = R"(#version 330 core
layout(location = 0) in vec4 aStar;  // direction + brightness
uniform mat4 uViewRot;
uniform mat4 uProj;
out float vB;
void main() {
    vec4 p = uProj * (uViewRot * vec4(aStar.xyz, 0.0) + vec4(0, 0, 0, 1));
    gl_Position = p.xyww;
    gl_PointSize = 1.0 + 2.0 * aStar.w;
    vB = aStar.w;
}
)";

static const char* kStarFs = R"(#version 330 core
in float vB;
out vec4 frag;
void main() {
    vec2 p = gl_PointCoord * 2.0 - 1.0;
    float a = exp(-dot(p, p) * 3.0);
    vec3 tint = mix(vec3(0.75, 0.82, 1.0), vec3(1.0, 0.92, 0.80), fract(vB * 7.31));
    frag = vec4(tint * a * (0.15 + 0.85 * vB * vB) * 0.6, 1.0);
}
)";

static const char* kQuadVs = R"(#version 330 core
out vec2 vUv;
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vUv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

static const char* kBrightFs = R"(#version 330 core
in vec2 vUv;
uniform sampler2D uTex;
out vec4 frag;
void main() {
    vec3 c = texture(uTex, vUv).rgb;
    float l = max(c.r, max(c.g, c.b));
    frag = vec4(c * smoothstep(0.6, 1.6, l), 1.0);
}
)";

static const char* kBlurFs = R"(#version 330 core
in vec2 vUv;
uniform sampler2D uTex;
uniform vec2 uDir;
out vec4 frag;
void main() {
    const float w[5] = float[](0.2270, 0.1946, 0.1216, 0.0541, 0.0162);
    vec3 c = texture(uTex, vUv).rgb * w[0];
    for (int i = 1; i < 5; ++i) {
        c += texture(uTex, vUv + uDir * float(i)).rgb * w[i];
        c += texture(uTex, vUv - uDir * float(i)).rgb * w[i];
    }
    frag = vec4(c, 1.0);
}
)";

static const char* kCompositeFs = R"(#version 330 core
in vec2 vUv;
uniform sampler2D uScene;
uniform sampler2D uBloom;
uniform float uExposure;
uniform float uBloomStrength;
uniform vec3 uBackground;
out vec4 frag;
vec3 aces(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}
void main() {
    vec3 scene = texture(uScene, vUv).rgb;
    vec3 bloom = texture(uBloom, vUv).rgb;
    // deep-space backdrop: subtle vertical gradient
    vec3 bg = uBackground * (0.55 + 0.9 * vUv.y);
    vec3 c = bg + (scene + bloom * uBloomStrength) * uExposure;
    c = aces(c);
    float vig = smoothstep(1.25, 0.35, length(vUv - 0.5) * 1.4);
    c *= mix(0.72, 1.0, vig);
    frag = vec4(pow(c, vec3(1.0 / 2.2)), 1.0);
}
)";

static GLuint compile(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        std::fprintf(stderr, "shader compile error:\n%s\n", log);
    }
    return s;
}

static GLuint program(const char* vs, const char* fs) {
    GLuint p = glCreateProgram();
    GLuint v = compile(GL_VERTEX_SHADER, vs), f = compile(GL_FRAGMENT_SHADER, fs);
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetProgramInfoLog(p, sizeof(log), nullptr, log);
        std::fprintf(stderr, "shader link error:\n%s\n", log);
        return 0;
    }
    return p;
}

// ---------------------------------------------------------------- renderer

bool Renderer::init() {
    particleProg_ = program(kParticleVs, kParticleFs);
    starProg_ = program(kStarVs, kStarFs);
    brightProg_ = program(kQuadVs, kBrightFs);
    blurProg_ = program(kQuadVs, kBlurFs);
    compositeProg_ = program(kQuadVs, kCompositeFs);
    if (!particleProg_ || !starProg_ || !brightProg_ || !blurProg_ || !compositeProg_) {
        return false;
    }

    glGenVertexArrays(1, &particleVao_);
    glGenBuffers(2, particleVbo_);
    glBindVertexArray(particleVao_);
    glBindBuffer(GL_ARRAY_BUFFER, particleVbo_[0]);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 0, nullptr);
    glBindBuffer(GL_ARRAY_BUFFER, particleVbo_[1]);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 0, nullptr);

    // procedural starfield: random directions, power-law brightness
    std::mt19937 rng(7);
    std::normal_distribution<float> g(0.f, 1.f);
    std::uniform_real_distribution<float> u(0.f, 1.f);
    std::vector<float> stars;
    starCount_ = 6000;
    for (std::size_t i = 0; i < starCount_; ++i) {
        float d[3] = { g(rng), g(rng), g(rng) };
        normalize3(d);
        const float b = std::pow(u(rng), 6.f);
        stars.insert(stars.end(), { d[0], d[1], d[2], b });
    }
    glGenVertexArrays(1, &starVao_);
    glGenBuffers(1, &starVbo_);
    glBindVertexArray(starVao_);
    glBindBuffer(GL_ARRAY_BUFFER, starVbo_);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(stars.size() * sizeof(float)), stars.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 0, nullptr);

    glGenVertexArrays(1, &quadVao_);
    glBindVertexArray(0);
    return true;
}

void Renderer::shutdown() {
    glDeleteProgram(particleProg_);
    glDeleteProgram(starProg_);
    glDeleteProgram(brightProg_);
    glDeleteProgram(blurProg_);
    glDeleteProgram(compositeProg_);
    glDeleteBuffers(2, particleVbo_);
    glDeleteBuffers(1, &starVbo_);
    GLuint vaos[3] = { particleVao_, starVao_, quadVao_ };
    glDeleteVertexArrays(3, vaos);
    glDeleteFramebuffers(1, &hdrFbo_);
    glDeleteTextures(1, &hdrTex_);
    glDeleteRenderbuffers(1, &depthRb_);
    glDeleteFramebuffers(2, bloomFbo_);
    glDeleteTextures(2, bloomTex_);
}

static GLuint makeTexture(int w, int h) {
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

void Renderer::resize(int w, int h) {
    if (w == width_ && h == height_) {
        return;
    }
    width_ = w, height_ = h;
    glDeleteFramebuffers(1, &hdrFbo_);
    glDeleteTextures(1, &hdrTex_);
    glDeleteRenderbuffers(1, &depthRb_);
    glDeleteFramebuffers(2, bloomFbo_);
    glDeleteTextures(2, bloomTex_);

    hdrTex_ = makeTexture(w, h);
    glGenRenderbuffers(1, &depthRb_);
    glBindRenderbuffer(GL_RENDERBUFFER, depthRb_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
    glGenFramebuffers(1, &hdrFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, hdrFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, hdrTex_, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depthRb_);

    bloomW_ = w / 2 > 1 ? w / 2 : 1;
    bloomH_ = h / 2 > 1 ? h / 2 : 1;
    glGenFramebuffers(2, bloomFbo_);
    for (int i = 0; i < 2; ++i) {
        bloomTex_[i] = makeTexture(bloomW_, bloomH_);
        glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo_[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, bloomTex_[i], 0);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::upload(const std::vector<float>& xyzr, const std::vector<float>& rgb) {
    count_ = xyzr.size() / 4;
    glBindBuffer(GL_ARRAY_BUFFER, particleVbo_[0]);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(xyzr.size() * sizeof(float)), xyzr.data(), GL_STREAM_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, particleVbo_[1]);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(rgb.size() * sizeof(float)), rgb.data(), GL_STREAM_DRAW);
}

void Renderer::drawFullscreen() {
    glBindVertexArray(quadVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

void Renderer::render(const Camera& cam, int w, int h, const RenderSettings& s) {
    if (w <= 0 || h <= 0) {
        return;
    }
    resize(w, h);
    const Mat4 view = cam.view();
    const Mat4 proj = cam.projection(float(w) / float(h));

    // --- scene into HDR buffer
    glBindFramebuffer(GL_FRAMEBUFFER, hdrFbo_);
    glViewport(0, 0, w, h);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_PROGRAM_POINT_SIZE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);

    if (s.stars) {
        Mat4 rot = view;
        rot.m[12] = rot.m[13] = rot.m[14] = 0.f;
        glDisable(GL_DEPTH_TEST);
        glUseProgram(starProg_);
        glUniformMatrix4fv(glGetUniformLocation(starProg_, "uViewRot"), 1, GL_FALSE, rot.m);
        glUniformMatrix4fv(glGetUniformLocation(starProg_, "uProj"), 1, GL_FALSE, proj.m);
        glBindVertexArray(starVao_);
        glDrawArrays(GL_POINTS, 0, GLsizei(starCount_));
    }

    if (count_ > 0) {
        if (s.style == Style::Glow) {
            glDisable(GL_DEPTH_TEST);
            glBlendFunc(GL_ONE, GL_ONE);
        } else {
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(GL_LESS);
            glDisable(GL_BLEND);
        }
        glUseProgram(particleProg_);
        glUniformMatrix4fv(glGetUniformLocation(particleProg_, "uView"), 1, GL_FALSE, view.m);
        glUniformMatrix4fv(glGetUniformLocation(particleProg_, "uProj"), 1, GL_FALSE, proj.m);
        glUniform1f(glGetUniformLocation(particleProg_, "uViewportH"), float(h) * 0.5f);
        glUniform1f(glGetUniformLocation(particleProg_, "uScale"), s.particleScale);
        glUniform1f(glGetUniformLocation(particleProg_, "uIntensity"), s.intensity);
        glUniform1i(glGetUniformLocation(particleProg_, "uStyle"), int(s.style));
        glBindVertexArray(particleVao_);
        glDrawArrays(GL_POINTS, 0, GLsizei(count_));
        glEnable(GL_BLEND);
    }
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    // --- bloom: bright pass at half resolution, then separable blur
    glViewport(0, 0, bloomW_, bloomH_);
    glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo_[0]);
    glUseProgram(brightProg_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, hdrTex_);
    glUniform1i(glGetUniformLocation(brightProg_, "uTex"), 0);
    drawFullscreen();
    glUseProgram(blurProg_);
    glUniform1i(glGetUniformLocation(blurProg_, "uTex"), 0);
    for (int pass = 0; pass < 6; ++pass) {
        const int src = pass % 2, dst = 1 - src;
        const float spread = 1.0f + float(pass / 2);
        glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo_[dst]);
        glBindTexture(GL_TEXTURE_2D, bloomTex_[src]);
        if (pass % 2 == 0) {
            glUniform2f(glGetUniformLocation(blurProg_, "uDir"), spread / float(bloomW_), 0.f);
        } else {
            glUniform2f(glGetUniformLocation(blurProg_, "uDir"), 0.f, spread / float(bloomH_));
        }
        drawFullscreen();
    }

    // --- composite to the window
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w, h);
    glUseProgram(compositeProg_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, hdrTex_);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, bloomTex_[0]);
    glUniform1i(glGetUniformLocation(compositeProg_, "uScene"), 0);
    glUniform1i(glGetUniformLocation(compositeProg_, "uBloom"), 1);
    glUniform1f(glGetUniformLocation(compositeProg_, "uExposure"), s.exposure);
    glUniform1f(glGetUniformLocation(compositeProg_, "uBloomStrength"), s.bloom);
    glUniform3fv(glGetUniformLocation(compositeProg_, "uBackground"), 1, s.background);
    drawFullscreen();
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(0);
    glUseProgram(0);
}

} // namespace Studio
