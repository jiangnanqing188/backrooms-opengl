#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <random>
#include <utility>
#include <vector>

// 一个顶点：位置、法线、表面类型（0 墙纸 / 1 地毯 / 2 天花板 / 3 灯管 / 4 道具 / 5 门缝微光）
struct Vertex {
    glm::vec3 pos;
    glm::vec3 normal;
    float type;
};

struct Light {
    glm::vec3 pos;
    float phase;     // 慢速明暗脉动的相位
    float strength;  // 基准强度
    float flicker;   // 0 稳定；1 缓慢下探再恢复（无全屏强闪）
};

struct View {
    glm::vec3 pos;
    float yaw;
    float pitch;
    const char* label;
};

class World {
public:
    static constexpr int GRID = 17;
    static constexpr float CELL = 4.0f;
    static constexpr float WALL_H = 3.05f;
    static constexpr float EYE_H = 1.62f;
    static constexpr float RADIUS = 0.32f;

    void generate(std::uint32_t seed);

    float groundHeight(float x, float z) const;
    bool canStand(float x, float z) const;
    bool walkable(int ix, int iz) const;
    glm::vec3 cellCenter(int ix, int iz) const;
    glm::vec3 spawnPosition() const;
    float spawnYaw() const;

    const std::vector<Vertex>& vertices() const { return verts_; }
    const std::vector<Light>& lights() const { return lights_; }
    const std::vector<View>& views() const { return views_; }
    int corridorCount() const { return corridorCount_; }
    std::uint32_t seed() const { return seed_; }

private:
    struct Cell {
        bool walk = false;
        bool lamp = false;
        bool lampDead = false;
        float centerH = 0.0f;
    };
    struct Segment {
        int x0, z0, x1, z1;
        int dir;
    };

    std::uint32_t seed_ = 0;
    Cell cells_[GRID][GRID];
    float heights_[(GRID + 1) * (GRID + 1)];
    std::vector<Vertex> verts_;
    std::vector<Light> lights_;
    std::vector<View> views_;
    std::vector<Segment> segments_;
    std::vector<std::pair<int, int>> path_;
    int corridorCount_ = 0;
    int spawnX_ = 0, spawnZ_ = 0;
    float spawnYaw_ = 0.0f;
    int slopeA_ = 0, slopeB_ = 0;
    int branchIndex_ = 0, branchDir_ = 0;
    int deadLampX_ = -1, deadLampZ_ = -1;
    bool hasChair_ = false;
    int chairX_ = 0, chairZ_ = 0;
    float chairWX_ = 0.0f, chairWZ_ = 0.0f;
    bool hasDoor_ = false;
    int doorX_ = 0, doorZ_ = 0, doorDir_ = 0;

    float h(int vx, int vz) const;
    void setH(int vx, int vz, float v);
    void buildHeights();
    void buildGeometry();
    void buildLights();
    void buildViews(std::mt19937& rng);
    void addQuad(std::vector<Vertex>& out, const glm::vec3& a, const glm::vec3& b,
                 const glm::vec3& c, const glm::vec3& d, const glm::vec3& n, float type);
    void addBox(std::vector<Vertex>& out, const glm::vec3& c, const glm::vec3& s, float type);
};
