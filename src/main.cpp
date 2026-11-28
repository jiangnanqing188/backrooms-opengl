#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include "Camera.h"
#include "Png.h"
#include "Shader.h"
#include "World.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <vector>

namespace {

constexpr int MAX_LIGHTS = 18;
const glm::vec3 FOG_COLOR(0.38f, 0.38f, 0.30f);

GLFWwindow* gWindow = nullptr;
Camera* gCamera = nullptr;
bool gCaptureMouse = true;

struct HudVertex {
    float x, y, r, g, b, a;
};

void mouseCallback(GLFWwindow*, double xpos, double ypos) {
    static bool first = true;
    static double lastX = 0.0, lastY = 0.0;
    if (first) { lastX = xpos; lastY = ypos; first = false; }
    double dx = xpos - lastX;
    double dy = lastY - ypos;
    lastX = xpos;
    lastY = ypos;
    if (gCamera && gCaptureMouse)
        gCamera->ProcessMouseMovement(static_cast<float>(dx), static_cast<float>(dy));
}

std::string findShaderDir() {
    for (const char* c : {"shaders", "../shaders", "../../shaders"}) {
        std::ifstream f(std::string(c) + "/scene.vert");
        if (f.good()) return c;
    }
    return "";
}

bool linkOk(const Shader& s, const char* name) {
    GLint ok = 0;
    glGetProgramiv(s.ID, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024] = {0};
        glGetProgramInfoLog(s.ID, sizeof(log), nullptr, log);
        std::cerr << name << " link failed:\n" << log << std::endl;
        return false;
    }
    return true;
}

void pushRect(std::vector<HudVertex>& v, float x0, float y0, float x1, float y1,
              const glm::vec4& c, int fbW, int fbH) {
    auto p = [&](float px, float py) {
        return HudVertex{px / fbW * 2.0f - 1.0f, 1.0f - py / fbH * 2.0f,
                         c.r, c.g, c.b, c.a};
    };
    HudVertex a = p(x0, y0), b = p(x1, y0), d = p(x1, y1), e = p(x0, y1);
    v.push_back(a); v.push_back(b); v.push_back(d);
    v.push_back(a); v.push_back(d); v.push_back(e);
}

void buildMinimap(std::vector<HudVertex>& v, const World& w, const Camera& cam,
                  int fbW, int fbH) {
    const float margin = 16.0f;
    const float size = std::min(fbW, fbH) * 0.28f;
    const float x0 = fbW - size - margin;
    const float y0 = margin;
    const float span = World::GRID * World::CELL;

    pushRect(v, x0 - 6.0f, y0 - 6.0f, x0 + size + 6.0f, y0 + size + 6.0f,
             glm::vec4(0.02f, 0.03f, 0.025f, 0.78f), fbW, fbH);
    const float cell = size / World::GRID;
    for (int z = 0; z < World::GRID; ++z) {
        for (int x = 0; x < World::GRID; ++x) {
            if (!w.walkable(x, z)) continue;
            pushRect(v, x0 + x * cell + 0.8f, y0 + z * cell + 0.8f,
                     x0 + (x + 1) * cell - 0.8f, y0 + (z + 1) * cell - 0.8f,
                     glm::vec4(0.52f, 0.53f, 0.44f, 0.85f), fbW, fbH);
        }
    }
    for (const Light& L : w.lights()) {
        float px = x0 + L.pos.x / span * size;
        float py = y0 + L.pos.z / span * size;
        pushRect(v, px - 2.0f, py - 2.0f, px + 2.0f, py + 2.0f,
                 glm::vec4(1.0f, 0.90f, 0.58f, 0.95f), fbW, fbH);
    }
    float px = x0 + cam.Position.x / span * size;
    float py = y0 + cam.Position.z / span * size;
    pushRect(v, px - 3.4f, py - 3.4f, px + 3.4f, py + 3.4f,
             glm::vec4(1.0f, 0.82f, 0.18f, 1.0f), fbW, fbH);
    glm::vec2 f = glm::normalize(glm::vec2(cam.Front.x, cam.Front.z));
    float tx = px + f.x * 8.0f, ty = py + f.y * 8.0f;
    pushRect(v, tx - 1.6f, ty - 1.6f, tx + 1.6f, ty + 1.6f,
             glm::vec4(1.0f, 0.82f, 0.18f, 0.95f), fbW, fbH);
}

bool captureFrame(const std::string& path, int fbW, int fbH) {
    // 默认 GL_PACK_ALIGNMENT=4 会在宽度*3 非 4 的倍数时填充每行并写越界；
    // XWayland 分数缩放下的帧缓冲宽度（如 1706）正好会触发这一点。
    std::vector<unsigned char> pixels(static_cast<std::size_t>(fbW) * fbH * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, fbW, fbH, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    return writePngRGB(path, pixels.data(), fbW, fbH);
}

void updateTitle(double fps, const Camera& cam, std::uint32_t seed) {
    char buf[256];
    std::snprintf(buf, sizeof(buf),
                  "Backrooms | FPS: %.1f | Pos: (%.2f, %.2f, %.2f) | Seed: %u",
                  fps, cam.Position.x, cam.Position.y, cam.Position.z, seed);
    glfwSetWindowTitle(gWindow, buf);
    std::cout << buf << std::endl;  // 同一状态镜像到终端，便于无窗口管理器时验收
}

struct GLResources {
    GLuint sceneVAO = 0, sceneVBO = 0, hudVAO = 0, hudVBO = 0;
};

void setupVertexArrays(GLResources& r, const World& w) {
    glGenVertexArrays(1, &r.sceneVAO);
    glGenBuffers(1, &r.sceneVBO);
    glBindVertexArray(r.sceneVAO);
    glBindBuffer(GL_ARRAY_BUFFER, r.sceneVBO);
    glBufferData(GL_ARRAY_BUFFER, w.vertices().size() * sizeof(Vertex),
                 w.vertices().data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)(6 * sizeof(float)));

    glGenVertexArrays(1, &r.hudVAO);
    glGenBuffers(1, &r.hudVBO);
    glBindVertexArray(r.hudVAO);
    glBindBuffer(GL_ARRAY_BUFFER, r.hudVBO);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 6 * sizeof(float),
                          (void*)(2 * sizeof(float)));
    glBindVertexArray(0);
}

void renderFrame(Shader& scene, Shader& hud, const GLResources& r, const World& w,
                 Camera& cam, int fbW, int fbH, float time) {
    glViewport(0, 0, fbW, fbH);
    glClearColor(FOG_COLOR.r, FOG_COLOR.g, FOG_COLOR.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    scene.use();
    glm::mat4 proj = glm::perspective(glm::radians(cam.Zoom),
                                      static_cast<float>(fbW) / static_cast<float>(fbH),
                                      0.05f, 250.0f);
    scene.setMat4("uProjection", proj);
    scene.setMat4("uView", cam.GetViewMatrix());
    scene.setVec3("uCameraPos", cam.Position);
    scene.setFloat("uTime", time);
    scene.setVec2("uResolution", glm::vec2(static_cast<float>(fbW), static_cast<float>(fbH)));
    scene.setVec3("uFogColor", FOG_COLOR);
    scene.setFloat("uFogDensity", 0.030f);

    glm::vec3 lightPos[MAX_LIGHTS];
    glm::vec3 lightColor[MAX_LIGHTS];
    int n = std::min(static_cast<int>(w.lights().size()), MAX_LIGHTS);
    for (int i = 0; i < n; ++i) {
        const Light& L = w.lights()[i];
        lightPos[i] = L.pos;
        float s = L.strength * (0.94f + 0.06f * std::sin(time * 0.8f + L.phase));
        if (L.flicker > 0.5f) {
            float dip = std::pow(0.5f + 0.5f * std::sin(time * 0.37f + L.phase * 2.3f), 6.0f);
            s *= 1.0f - 0.55f * dip;
        }
        lightColor[i] = glm::vec3(1.0f, 0.94f, 0.78f) * s * 1.05f;
    }
    scene.setInt("uLightCount", n);
    glUniform3fv(glGetUniformLocation(scene.ID, "uLightPos[0]"), n, &lightPos[0][0]);
    glUniform3fv(glGetUniformLocation(scene.ID, "uLightColor[0]"), n, &lightColor[0][0]);

    glBindVertexArray(r.sceneVAO);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(w.vertices().size()));

    // 右上角俯视小地图（2D 叠加层）
    std::vector<HudVertex> hudVerts;
    hudVerts.reserve(World::GRID * World::GRID * 6 + 64);
    buildMinimap(hudVerts, w, cam, fbW, fbH);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    hud.use();
    glBindVertexArray(r.hudVAO);
    glBindBuffer(GL_ARRAY_BUFFER, r.hudVBO);
    glBufferData(GL_ARRAY_BUFFER, hudVerts.size() * sizeof(HudVertex),
                 hudVerts.data(), GL_DYNAMIC_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(hudVerts.size()));
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glBindVertexArray(0);
}

void moveWithCollision(Camera& cam, const World& w, float dt) {
    glm::vec3 f = glm::normalize(glm::vec3(cam.Front.x, 0.0f, cam.Front.z));
    glm::vec3 r = glm::normalize(glm::vec3(cam.Right.x, 0.0f, cam.Right.z));
    glm::vec3 delta(0.0f);
    if (glfwGetKey(gWindow, GLFW_KEY_W) == GLFW_PRESS) delta += f;
    if (glfwGetKey(gWindow, GLFW_KEY_S) == GLFW_PRESS) delta -= f;
    if (glfwGetKey(gWindow, GLFW_KEY_A) == GLFW_PRESS) delta -= r;
    if (glfwGetKey(gWindow, GLFW_KEY_D) == GLFW_PRESS) delta += r;
    if (glm::dot(delta, delta) < 1e-6f) return;
    delta = glm::normalize(delta) * (3.2f * dt);

    float nx = cam.Position.x + delta.x;
    if (w.canStand(nx, cam.Position.z)) cam.Position.x = nx;
    float nz = cam.Position.z + delta.z;
    if (w.canStand(cam.Position.x, nz)) cam.Position.z = nz;
    cam.Position.y = w.groundHeight(cam.Position.x, cam.Position.z) + World::EYE_H;
}

int runChecks(const World& w) {
    const int N = World::GRID;
    const int DX[4] = {1, 0, -1, 0}, DZ[4] = {0, 1, 0, -1};
    glm::vec3 sp = w.spawnPosition();
    int sx = static_cast<int>(std::floor(sp.x / World::CELL));
    int sz = static_cast<int>(std::floor(sp.z / World::CELL));
    std::vector<std::vector<bool>> seen(N, std::vector<bool>(N, false));
    std::vector<std::pair<int, int>> queue{{sx, sz}};
    seen[sx][sz] = true;
    int reachable = 0;
    for (std::size_t i = 0; i < queue.size(); ++i) {
        auto x = queue[i].first, z = queue[i].second;
        ++reachable;
        for (int d = 0; d < 4; ++d) {
            int nx = x + DX[d], nz = z + DZ[d];
            if (nx < 0 || nz < 0 || nx >= N || nz >= N || seen[nx][nz] || !w.walkable(nx, nz))
                continue;
            seen[nx][nz] = true;
            queue.push_back({nx, nz});
        }
    }
    int walkCount = 0, standFail = 0;
    float minH = 1e9f, maxH = -1e9f;
    bool hasFlat = false, finite = true;
    for (int z = 0; z < N; ++z) {
        for (int x = 0; x < N; ++x) {
            if (!w.walkable(x, z)) continue;
            ++walkCount;
            float cx = (x + 0.5f) * World::CELL, cz = (z + 0.5f) * World::CELL;
            if (!w.canStand(cx, cz)) ++standFail;
            float h = w.groundHeight(cx, cz);
            minH = std::min(minH, h);
            maxH = std::max(maxH, h);
            if (std::abs(h) < 0.05f) hasFlat = true;
        }
    }
    for (const Vertex& v : w.vertices())
        if (!std::isfinite(v.pos.x) || !std::isfinite(v.pos.y) || !std::isfinite(v.pos.z))
            { finite = false; break; }
    bool ok = reachable == walkCount && w.corridorCount() >= 6 && w.lights().size() >= 2 &&
              (maxH - minH) > 0.5f && hasFlat && standFail == 0 && finite;
    std::cout << "check: cells=" << walkCount << " reachable=" << reachable
              << " corridors=" << w.corridorCount() << " lights=" << w.lights().size()
              << " slope=" << (maxH - minH) << "m flat=" << (hasFlat ? "yes" : "no")
              << " collision=" << (standFail == 0 ? "OK" : "FAIL")
              << " geometry=" << (finite ? "OK" : "FAIL")
              << " => " << (ok ? "PASS" : "FAIL") << std::endl;
    return ok ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    std::uint32_t seed = std::random_device{}();
    std::string tourDir;
    bool checkOnly = false;
    int winW = 1280, winH = 720;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--seed" && i + 1 < argc) seed = static_cast<std::uint32_t>(std::strtoul(argv[++i], nullptr, 10));
        else if (a == "--tour" && i + 1 < argc) tourDir = argv[++i];
        else if (a == "--width" && i + 1 < argc) winW = std::atoi(argv[++i]);
        else if (a == "--height" && i + 1 < argc) winH = std::atoi(argv[++i]);
        else if (a == "--check") checkOnly = true;
        else {
            std::cerr << "usage: backrooms [--seed N] [--tour DIR] [--check] [--width W] [--height H]\n";
            return 1;
        }
    }

    World world;
    world.generate(seed);
    std::cout << "seed=" << seed << " corridors=" << world.corridorCount()
              << " lights=" << world.lights().size()
              << " views=" << world.views().size()
              << " vertices=" << world.vertices().size() << std::endl;
    if (checkOnly) return runChecks(world);

    if (!glfwInit()) { std::cerr << "glfwInit failed\n"; return 1; }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    gWindow = glfwCreateWindow(winW, winH, "Backrooms", nullptr, nullptr);
    if (!gWindow) { std::cerr << "window creation failed\n"; glfwTerminate(); return 1; }
    glfwMakeContextCurrent(gWindow);
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cerr << "gladLoadGLLoader failed\n"; glfwTerminate(); return 1;
    }
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glfwSwapInterval(1);
    gCaptureMouse = tourDir.empty();
    if (gCaptureMouse) glfwSetInputMode(gWindow, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    glfwSetCursorPosCallback(gWindow, mouseCallback);

    std::string sd = findShaderDir();
    if (sd.empty()) { std::cerr << "cannot find shaders/ directory\n"; glfwTerminate(); return 1; }
    Shader scene((sd + "/scene.vert").c_str(), (sd + "/scene.frag").c_str());
    Shader hud((sd + "/hud.vert").c_str(), (sd + "/hud.frag").c_str());
    if (!linkOk(scene, "scene") || !linkOk(hud, "hud")) { glfwTerminate(); return 1; }

    GLResources res;
    setupVertexArrays(res, world);

    Camera camera(world.spawnPosition(), glm::vec3(0.0f, 1.0f, 0.0f), world.spawnYaw(), 0.0f);
    gCamera = &camera;
    int fbW = 0, fbH = 0;
    glfwGetFramebufferSize(gWindow, &fbW, &fbH);

    if (!tourDir.empty()) {
        std::filesystem::create_directories(tourDir);
        for (std::size_t i = 0; i < world.views().size(); ++i) {
            const View& v = world.views()[i];
            camera.Position = v.pos;
            camera.Yaw = v.yaw;
            camera.Pitch = v.pitch;
            camera.ProcessMouseMovement(0.0f, 0.0f);
            float time = static_cast<float>(glfwGetTime()) + static_cast<float>(i) * 0.7f;
            renderFrame(scene, hud, res, world, camera, fbW, fbH, time);
            std::string path = tourDir + "/" + v.label + ".png";
            if (!captureFrame(path, fbW, fbH)) {
                glfwSwapBuffers(gWindow);
                glfwPollEvents();
                std::cerr << "failed to write " << path << "\n";
                glfwTerminate();
                return 1;
            }
            glfwSwapBuffers(gWindow);
            glfwPollEvents();
            updateTitle(60.0, camera, seed);
            std::cout << "capture " << (i + 1) << "/" << world.views().size()
                      << " -> " << path << std::endl;
        }
        glfwTerminate();
        return 0;
    }

    double last = glfwGetTime();
    double acc = 0.0;
    int frames = 0;
    bool fPrev = false;
    int manualIndex = 0;
    while (!glfwWindowShouldClose(gWindow)) {
        double now = glfwGetTime();
        float dt = static_cast<float>(std::min(now - last, 0.05));
        last = now;
        if (glfwGetKey(gWindow, GLFW_KEY_ESCAPE) == GLFW_PRESS)
            glfwSetWindowShouldClose(gWindow, true);
        moveWithCollision(camera, world, dt);
        camera.Position.y = world.groundHeight(camera.Position.x, camera.Position.z) + World::EYE_H;

        glfwGetFramebufferSize(gWindow, &fbW, &fbH);
        renderFrame(scene, hud, res, world, camera, fbW, fbH, static_cast<float>(now));

        bool fNow = glfwGetKey(gWindow, GLFW_KEY_F) == GLFW_PRESS;
        if (fNow && !fPrev) {
            std::filesystem::create_directories("screenshots");
            std::string path = "screenshots/manual_" + std::to_string(seed) + "_" +
                               std::to_string(manualIndex++) + ".png";
            if (captureFrame(path, fbW, fbH))
                std::cout << "saved " << path << std::endl;
        }
        fPrev = fNow;

        ++frames;
        acc += dt;
        if (acc >= 0.25) {
            updateTitle(frames / acc, camera, seed);
            frames = 0;
            acc = 0.0;
        }
        glfwSwapBuffers(gWindow);
        glfwPollEvents();
    }

    glDeleteVertexArrays(1, &res.sceneVAO);
    glDeleteBuffers(1, &res.sceneVBO);
    glDeleteVertexArrays(1, &res.hudVAO);
    glDeleteBuffers(1, &res.hudVBO);
    glfwTerminate();
    return 0;
}
