#pragma once
// OpenGL 3.3 particle renderer: starfield, HDR particle sprites (glow or lit
// spheres), bloom and filmic tone mapping.

#include <GL/glew.h>

#include <cstddef>
#include <vector>

namespace Studio {

struct Mat4 {
    float m[16];  // column-major
    static Mat4 identity();
    static Mat4 perspective(float fovyRad, float aspect, float zNear, float zFar);
    static Mat4 lookAt(const float eye[3], const float target[3], const float up[3]);
    Mat4 operator*(const Mat4& o) const;
};

struct Camera {
    float target[3] = { 0, 0, 0 };
    float yaw = 0.6f;      ///< radians
    float pitch = 0.35f;   ///< radians
    float distance = 10.f;
    float fovy = 0.7854f;  ///< 45 degrees

    void eye(float out[3]) const;
    Mat4 view() const;
    Mat4 projection(float aspect) const;
};

enum class Style { Glow = 0, Spheres = 1 };

struct RenderSettings {
    Style style = Style::Glow;
    float particleScale = 1.0f;
    float intensity = 1.0f;
    float exposure = 1.0f;
    float bloom = 0.6f;
    bool stars = true;
    float background[3] = { 0.010f, 0.014f, 0.030f };
};

class Renderer {
public:
    bool init();
    void shutdown();

    /// Uploads particles: xyzr per particle and an RGB colour (0..1) per particle.
    void upload(const std::vector<float>& xyzr, const std::vector<float>& rgb);
    void render(const Camera& cam, int width, int height, const RenderSettings& s);
    std::size_t particleCount() const { return count_; }

private:
    void resize(int w, int h);
    void drawFullscreen();

    GLuint particleProg_ = 0, starProg_ = 0, brightProg_ = 0, blurProg_ = 0, compositeProg_ = 0;
    GLuint particleVao_ = 0, particleVbo_[2] = {}, starVao_ = 0, starVbo_ = 0, quadVao_ = 0;
    GLuint hdrFbo_ = 0, hdrTex_ = 0, depthRb_ = 0;
    GLuint bloomFbo_[2] = {}, bloomTex_[2] = {};
    int width_ = 0, height_ = 0, bloomW_ = 0, bloomH_ = 0;
    std::size_t count_ = 0;
    std::size_t starCount_ = 0;
};

} // namespace Studio
