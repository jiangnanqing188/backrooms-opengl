#include "World.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <random>

namespace {

constexpr float PI = 3.14159265358979323846f;
const int DX[4] = {1, 0, -1, 0};
const int DZ[4] = {0, 1, 0, -1};

bool inside(int x, int z) {
    return x >= 1 && z >= 1 && x < World::GRID - 1 && z < World::GRID - 1;
}

float degf(float r) { return r * 180.0f / PI; }

// Camera.h 中 front = (cos(yaw), 0, sin(yaw))，方向 (DX[d], DZ[d]) 对应此偏航角。
float yawOf(int d) {
    return degf(std::atan2(static_cast<float>(DZ[d]), static_cast<float>(DX[d])));
}

}  // namespace

void World::generate(std::uint32_t seed) {
    seed_ = seed;
    verts_.clear();
    lights_.clear();
    views_.clear();

    std::mt19937 rng(seed ^ 0x1a2b3c4du);
    bool ok = false;

    // 曲折主路径：每段 2~4 格，段间 90° 转角；重试直到走廊段数足够。
    for (int attempt = 0; attempt < 32 && !ok; ++attempt) {
        std::mt19937 r(seed + attempt * 7919u);
        for (auto& row : cells_)
            for (auto& c : row) c = Cell{};
        std::fill(std::begin(heights_), std::end(heights_), 0.0f);
        segments_.clear();
        path_.clear();
        hasChair_ = hasDoor_ = false;
        deadLampX_ = deadLampZ_ = -1;

        int x = 2 + static_cast<int>(r() % (GRID - 4));
        int z = 2 + static_cast<int>(r() % (GRID - 4));
        cells_[x][z].walk = true;
        path_.push_back({x, z});
        spawnX_ = x;
        spawnZ_ = z;
        int d = static_cast<int>(r() % 4);
        spawnYaw_ = yawOf(d);

        auto freeNext = [&](int cx, int cz, int dd) {
            int nx = cx + DX[dd], nz = cz + DZ[dd];
            return inside(nx, nz) && !cells_[nx][nz].walk;
        };

        for (int s = 0; s < 9; ++s) {
            int len = 3 + static_cast<int>(r() % 4);
            int sx = x, sz = z;
            bool moved = false;
            for (int k = 0; k < len; ++k) {
                if (!freeNext(x, z, d)) break;
                x += DX[d];
                z += DZ[d];
                cells_[x][z].walk = true;
                path_.push_back({x, z});
                moved = true;
            }
            if (moved) segments_.push_back({sx, sz, x, z, d});

            int turn = (r() % 2) ? 1 : 3;
            int nd = (d + turn) % 4;
            if (!freeNext(x, z, nd)) nd = (d + (turn == 1 ? 3 : 1)) % 4;
            if (!freeNext(x, z, nd)) {
                for (int k = 1; k < 4; ++k) {
                    int cand = (d + k) % 4;
                    if (freeNext(x, z, cand)) { nd = cand; break; }
                }
            }
            d = nd;
        }
        ok = segments_.size() >= 7;
    }

    // 分支：从主路径中段侧向再开两段走廊，末端放一把孤椅。
    branchIndex_ = static_cast<int>(path_.size() * 0.35f);
    int bx = path_[branchIndex_].first;
    int bz = path_[branchIndex_].second;
    auto freeNext = [&](int cx, int cz, int dd) {
        int nx = cx + DX[dd], nz = cz + DZ[dd];
        return inside(nx, nz) && !cells_[nx][nz].walk;
    };
    int bd = -1;
    for (int k = 0; k < 4; ++k) {
        int cand = (segments_.front().dir + 1 + k) % 4;
        if (freeNext(bx, bz, cand)) { bd = cand; break; }
    }
    if (bd < 0) {
        for (int k = 0; k < 4; ++k)
            if (freeNext(bx, bz, k)) { bd = k; break; }
    }
    branchDir_ = (bd < 0) ? 0 : bd;
    if (bd >= 0) {
        for (int seg = 0; seg < 2; ++seg) {
            int sx = bx, sz = bz;
            int len = 3 + static_cast<int>(rng() % 3);
            bool moved = false;
            for (int k = 0; k < len; ++k) {
                if (!freeNext(bx, bz, bd)) break;
                bx += DX[bd];
                bz += DZ[bd];
                cells_[bx][bz].walk = true;
                moved = true;
            }
            if (moved) segments_.push_back({sx, sz, bx, bz, bd});
            bd = (bd + ((rng() % 2) ? 1 : 3)) % 4;
        }
        chairX_ = bx;
        chairZ_ = bz;
        chairWX_ = (bx + 0.28f) * CELL;  // 靠墙角摆放，格中心仍可通行
        chairWZ_ = (bz + 0.28f) * CELL;
        hasChair_ = true;
    }

    // 高度：主路径中段先下坡再上坡，其余为平地；顶点高度由相邻可走格平均得到，
    // 地板四边形与 groundHeight() 共用同一组顶点，玩家不会穿地或穿顶。
    slopeA_ = static_cast<int>(path_.size() * 0.22f);
    slopeB_ = static_cast<int>(path_.size() * 0.58f);
    if (slopeB_ <= slopeA_) slopeB_ = slopeA_ + 1;
    for (int i = slopeA_; i < slopeB_ && i < static_cast<int>(path_.size()); ++i) {
        float t = static_cast<float>(i - slopeA_) / static_cast<float>(slopeB_ - slopeA_);
        cells_[path_[i].first][path_[i].second].centerH = -1.45f * std::sin(PI * t);
    }
    buildHeights();

    // 尽头墙上的半掩门龛：只是墙面装饰，不打开通道。
    const Segment& last = segments_.back();
    doorX_ = last.x1;
    doorZ_ = last.z1;
    doorDir_ = last.dir;
    hasDoor_ = !walkable(doorX_ + DX[doorDir_], doorZ_ + DZ[doorDir_]);

    buildLights();
    buildGeometry();
    buildViews(rng);
    corridorCount_ = static_cast<int>(segments_.size());
}

void World::buildHeights() {
    for (int vz = 0; vz <= GRID; ++vz) {
        for (int vx = 0; vx <= GRID; ++vx) {
            float sum = 0.0f;
            int cnt = 0;
            for (int dz = -1; dz <= 0; ++dz) {
                for (int dx = -1; dx <= 0; ++dx) {
                    int cx = vx + dx, cz = vz + dz;
                    if (cx >= 0 && cz >= 0 && cx < GRID && cz < GRID && cells_[cx][cz].walk) {
                        sum += cells_[cx][cz].centerH;
                        ++cnt;
                    }
                }
            }
            setH(vx, vz, cnt ? sum / cnt : 0.0f);
        }
    }
}

void World::buildLights() {
    std::mt19937 rng(seed_ ^ 0x5bf03635u);
    for (int z = 0; z < GRID; ++z) {
        for (int x = 0; x < GRID; ++x) {
            if (!cells_[x][z].walk) continue;
            bool want = ((x * 7 + z * 13) % 2 == 0) || (rng() % 4 == 0);
            if (!want) continue;
            if (lights_.size() >= 18) continue;  // 灯管与点光源严格一一对应
            bool dead = (rng() % 7 == 0);
            cells_[x][z].lamp = true;
            cells_[x][z].lampDead = dead;
            if (dead) {
                if (deadLampX_ < 0) { deadLampX_ = x; deadLampZ_ = z; }
                continue;
            }
            Light L;
            L.pos = cellCenter(x, z) + glm::vec3(0.0f, WALL_H - 0.18f, 0.0f);
            L.phase = (rng() % 1000) / 1000.0f * 2.0f * PI;
            L.strength = 0.85f + 0.15f * (rng() % 100) / 100.0f;
            L.flicker = (rng() % 6 == 0) ? 1.0f : 0.0f;
            lights_.push_back(L);
        }
    }
    // 硬性约束：至少 2 个与荧光灯管一一对应的点光源。
    for (int z = 0; z < GRID && lights_.size() < 2; ++z) {
        for (int x = 0; x < GRID && lights_.size() < 2; ++x) {
            if (!cells_[x][z].walk || cells_[x][z].lamp) continue;
            cells_[x][z].lamp = true;
            Light L;
            L.pos = cellCenter(x, z) + glm::vec3(0.0f, WALL_H - 0.18f, 0.0f);
            L.phase = 0.0f;
            L.strength = 1.0f;
            L.flicker = 0.0f;
            lights_.push_back(L);
        }
    }
    // 孤椅所在格保证有灯，让低恐道具在暗区截图里可辨
    if (hasChair_ && !cells_[chairX_][chairZ_].lamp && lights_.size() < 18) {
        cells_[chairX_][chairZ_].lamp = true;
        cells_[chairX_][chairZ_].lampDead = false;
        Light L;
        L.pos = cellCenter(chairX_, chairZ_) + glm::vec3(0.0f, WALL_H - 0.18f, 0.0f);
        L.phase = 1.7f;
        L.strength = 0.90f;
        L.flicker = 1.0f;
        lights_.push_back(L);
    }
}

void World::buildGeometry() {
    auto& out = verts_;
    out.reserve(80000);

    for (int z = 0; z < GRID; ++z) {
        for (int x = 0; x < GRID; ++x) {
            if (!cells_[x][z].walk) continue;
            float x0 = x * CELL, x1 = (x + 1) * CELL;
            float z0 = z * CELL, z1 = (z + 1) * CELL;
            float h00 = h(x, z), h10 = h(x + 1, z);
            float h01 = h(x, z + 1), h11 = h(x + 1, z + 1);

            // 地毯地板 / 吊顶天花板
            addQuad(out, {x0, h00, z0}, {x1, h10, z0}, {x1, h11, z1}, {x0, h01, z1},
                    {0, 1, 0}, 1.0f);
            addQuad(out, {x0, h00 + WALL_H, z0}, {x1, h10 + WALL_H, z0},
                    {x1, h11 + WALL_H, z1}, {x0, h01 + WALL_H, z1},
                    {0, -1, 0}, 2.0f);

            // 只在与不可走格相邻的一侧生成墙
            if (!walkable(x - 1, z))
                addQuad(out, {x0, h00, z0}, {x0, h01, z1},
                        {x0, h01 + WALL_H, z1}, {x0, h00 + WALL_H, z0},
                        {1, 0, 0}, 0.0f);
            if (!walkable(x + 1, z))
                addQuad(out, {x1, h10, z0}, {x1, h11, z1},
                        {x1, h11 + WALL_H, z1}, {x1, h10 + WALL_H, z0},
                        {-1, 0, 0}, 0.0f);
            if (!walkable(x, z - 1))
                addQuad(out, {x0, h00, z0}, {x1, h10, z0},
                        {x1, h10 + WALL_H, z0}, {x0, h00 + WALL_H, z0},
                        {0, 0, 1}, 0.0f);
            if (!walkable(x, z + 1))
                addQuad(out, {x0, h01, z1}, {x1, h11, z1},
                        {x1, h11 + WALL_H, z1}, {x0, h01 + WALL_H, z1},
                        {0, 0, -1}, 0.0f);

            // 天花板荧光灯管：亮管 / 坏灯留下的暗灯槽
            if (cells_[x][z].lamp) {
                float cx = (x + 0.5f) * CELL, cz = (z + 0.5f) * CELL;
                float ly = groundHeight(cx, cz) + WALL_H - 0.04f;
                float ax = 0.70f, az = 0.25f;
                if (cells_[x][z].lampDead) {
                    addQuad(out, {cx - ax, ly, cz - az}, {cx + ax, ly, cz - az},
                            {cx + ax, ly, cz + az}, {cx - ax, ly, cz + az},
                            {0, -1, 0}, 4.0f);
                } else {
                    float bx = ax + 0.07f, bz = az + 0.07f, fy = ly + 0.006f;
                    addQuad(out, {cx - bx, fy, cz - bz}, {cx + bx, fy, cz - bz},
                            {cx + bx, fy, cz + bz}, {cx - bx, fy, cz + bz},
                            {0, -1, 0}, 4.0f);
                    addQuad(out, {cx - ax, ly, cz - az}, {cx + ax, ly, cz - az},
                            {cx + ax, ly, cz + az}, {cx - ax, ly, cz + az},
                            {0, -1, 0}, 3.0f);
                }
            }
        }
    }

    // 低恐道具：分支尽头一把由盒子拼出的孤椅
    if (hasChair_) {
        float cx = chairWX_, cz = chairWZ_;
        float cy = groundHeight(cx, cz);
        glm::vec3 c(cx, cy, cz);
        addBox(out, c + glm::vec3(0.0f, 0.46f, 0.0f), glm::vec3(0.58f, 0.09f, 0.58f), 4.0f);
        addBox(out, c + glm::vec3(0.0f, 0.82f, -0.25f), glm::vec3(0.58f, 0.70f, 0.09f), 4.0f);
        for (float sx : {-0.23f, 0.23f})
            for (float sz : {-0.23f, 0.23f})
                addBox(out, c + glm::vec3(sx, 0.23f, sz), glm::vec3(0.08f, 0.46f, 0.08f), 4.0f);
    }

    // 半掩门龛：深色门板 + 一道微光门缝，墙面仍是不可穿越的实体
    if (hasDoor_) {
        float cx = (doorX_ + 0.5f) * CELL, cz = (doorZ_ + 0.5f) * CELL;
        float wx = cx, wz = cz;
        if (doorDir_ == 0) wx = (doorX_ + 1) * CELL - 0.02f;
        if (doorDir_ == 1) wz = (doorZ_ + 1) * CELL - 0.02f;
        if (doorDir_ == 2) wx = doorX_ * CELL + 0.02f;
        if (doorDir_ == 3) wz = doorZ_ * CELL + 0.02f;
        float wy = groundHeight(wx, wz);
        bool alongX = (doorDir_ == 1 || doorDir_ == 3);
        glm::vec3 n(-DX[doorDir_], 0.0f, -DZ[doorDir_]);
        auto wp = [&](float u, float y) {
            return alongX ? glm::vec3(wx + u, wy + y, wz)
                          : glm::vec3(wx, wy + y, wz + u);
        };
        addQuad(out, wp(-0.48f, 0.0f), wp(0.48f, 0.0f),
                wp(0.48f, 2.10f), wp(-0.48f, 2.10f), n, 4.0f);
        auto sp = [&](float u, float y) { return wp(u, y) + n * 0.012f; };
        addQuad(out, sp(0.40f, 0.08f), sp(0.45f, 0.08f),
                sp(0.45f, 2.00f), sp(0.40f, 2.00f), n, 5.0f);
    }
}

void World::buildViews(std::mt19937& rng) {
    (void)rng;
    auto put = [&](int x, int z, float yaw, float pitch, const char* label) {
        if (!walkable(x, z)) return;
        float cx = (x + 0.5f) * CELL, cz = (z + 0.5f) * CELL;
        View v;
        v.pos = glm::vec3(cx, groundHeight(cx, cz) + EYE_H, cz);
        v.yaw = yaw;
        v.pitch = pitch;
        v.label = label;
        views_.push_back(v);
    };
    auto pathDir = [&](int i) {
        if (i + 1 >= static_cast<int>(path_.size())) return segments_.back().dir;
        int dx = path_[i + 1].first - path_[i].first;
        int dz = path_[i + 1].second - path_[i].second;
        for (int d = 0; d < 4; ++d)
            if (DX[d] == dx && DZ[d] == dz) return d;
        return 0;
    };
    int n = static_cast<int>(segments_.size());
    auto midOf = [&](int i) {
        const Segment& s = segments_[i];
        return std::make_pair((s.x0 + s.x1) / 2, (s.z0 + s.z1) / 2);
    };

    // 视角一律朝向该格的可走邻居，避免正对墙面拍到一片墙纸
    auto bestYaw = [&](int x, int z, int prefer) {
        for (int k = 0; k < 4; ++k) {
            int d = (prefer + k) % 4;
            if (walkable(x + DX[d], z + DZ[d])) return yawOf(d);
        }
        return yawOf(prefer);
    };
    int spawnDir = 0;
    for (int d = 0; d < 4; ++d)
        if (std::abs(yawOf(d) - spawnYaw_) < 1.0f) { spawnDir = d; break; }

    put(spawnX_, spawnZ_, bestYaw(spawnX_, spawnZ_, spawnDir), 0.0f, "01_spawn_lit");
    if (n > 1) {
        auto p = midOf(1);
        put(p.first, p.second, bestYaw(p.first, p.second, segments_[1].dir), -1.0f,
            "02_corridor_lamps");
    }
    int a = std::clamp(slopeA_, 0, static_cast<int>(path_.size()) - 1);
    put(path_[a].first, path_[a].second,
        bestYaw(path_[a].first, path_[a].second, pathDir(a)), -2.0f, "03_downhill");
    int m = std::clamp((slopeA_ + slopeB_) / 2, 0, static_cast<int>(path_.size()) - 1);
    put(path_[m].first, path_[m].second,
        bestYaw(path_[m].first, path_[m].second, (pathDir(m) + 2) % 4), 1.0f, "04_slope_bottom");
    if (n > 4) {
        const Segment& s = segments_[4];
        put(s.x1, s.z1, bestYaw(s.x1, s.z1, segments_[std::min(5, n - 1)].dir), 0.0f,
            "05_corner");
    }
    int bi = std::clamp(branchIndex_, 0, static_cast<int>(path_.size()) - 1);
    put(path_[bi].first, path_[bi].second,
        bestYaw(path_[bi].first, path_[bi].second, branchDir_), 0.0f, "06_branch");
    if (hasChair_) {
        // 站在相邻格，朝向角落里的孤椅
        for (int d = 0; d < 4; ++d) {
            int sx = chairX_ - DX[d], sz = chairZ_ - DZ[d];
            if (!walkable(sx, sz)) continue;
            float cx0 = (sx + 0.5f) * CELL, cz0 = (sz + 0.5f) * CELL;
            float yaw = degf(std::atan2(chairWZ_ - cz0, chairWX_ - cx0));
            put(sx, sz, yaw, -8.0f, "07_chair_dim");
            break;
        }
    }
    if (hasDoor_) {
        int sx = doorX_ - DX[doorDir_], sz = doorZ_ - DZ[doorDir_];
        if (!walkable(sx, sz)) { sx = doorX_; sz = doorZ_; }
        put(sx, sz, yawOf(doorDir_), 0.0f, "08_door_glow");
    }
    if (deadLampX_ >= 0)
        put(deadLampX_, deadLampZ_, bestYaw(deadLampX_, deadLampZ_, (doorDir_ + 1) % 4),
            0.0f, "09_dark_zone");
    if (n > 0) {
        const Segment& s = segments_.back();
        put(s.x1, s.z1, bestYaw(s.x1, s.z1, s.dir), 0.0f, "10_fog_depth");
    }
}

void World::addQuad(std::vector<Vertex>& out, const glm::vec3& a, const glm::vec3& b,
                    const glm::vec3& c, const glm::vec3& d, const glm::vec3& n, float type) {
    Vertex v;
    v.normal = n;
    v.type = type;
    v.pos = a; out.push_back(v);
    v.pos = b; out.push_back(v);
    v.pos = c; out.push_back(v);
    v.pos = a; out.push_back(v);
    v.pos = c; out.push_back(v);
    v.pos = d; out.push_back(v);
}

void World::addBox(std::vector<Vertex>& out, const glm::vec3& c, const glm::vec3& s, float type) {
    glm::vec3 a = c - s * 0.5f, b = c + s * 0.5f;
    addQuad(out, {b.x, a.y, a.z}, {b.x, b.y, a.z}, {b.x, b.y, b.z}, {b.x, a.y, b.z}, {1, 0, 0}, type);
    addQuad(out, {a.x, a.y, a.z}, {a.x, a.y, b.z}, {a.x, b.y, b.z}, {a.x, b.y, a.z}, {-1, 0, 0}, type);
    addQuad(out, {a.x, b.y, a.z}, {a.x, b.y, b.z}, {b.x, b.y, b.z}, {b.x, b.y, a.z}, {0, 1, 0}, type);
    addQuad(out, {a.x, a.y, a.z}, {b.x, a.y, a.z}, {b.x, a.y, b.z}, {a.x, a.y, b.z}, {0, -1, 0}, type);
    addQuad(out, {a.x, a.y, b.z}, {b.x, a.y, b.z}, {b.x, b.y, b.z}, {a.x, b.y, b.z}, {0, 0, 1}, type);
    addQuad(out, {a.x, a.y, a.z}, {a.x, b.y, a.z}, {b.x, b.y, a.z}, {b.x, a.y, a.z}, {0, 0, -1}, type);
}

float World::h(int vx, int vz) const {
    vx = std::clamp(vx, 0, GRID);
    vz = std::clamp(vz, 0, GRID);
    return heights_[vz * (GRID + 1) + vx];
}

void World::setH(int vx, int vz, float v) {
    heights_[vz * (GRID + 1) + vx] = v;
}

float World::groundHeight(float x, float z) const {
    float gx = x / CELL, gz = z / CELL;
    int ix = std::clamp(static_cast<int>(std::floor(gx)), 0, GRID - 1);
    int iz = std::clamp(static_cast<int>(std::floor(gz)), 0, GRID - 1);
    float tx = std::clamp(gx - ix, 0.0f, 1.0f);
    float tz = std::clamp(gz - iz, 0.0f, 1.0f);
    float h00 = h(ix, iz), h10 = h(ix + 1, iz);
    float h01 = h(ix, iz + 1), h11 = h(ix + 1, iz + 1);
    float lo = h00 + (h10 - h00) * tx;
    float hi = h01 + (h11 - h01) * tx;
    return lo + (hi - lo) * tz;
}

bool World::walkable(int ix, int iz) const {
    return ix >= 0 && iz >= 0 && ix < GRID && iz < GRID && cells_[ix][iz].walk;
}

glm::vec3 World::cellCenter(int ix, int iz) const {
    float x = (ix + 0.5f) * CELL, z = (iz + 0.5f) * CELL;
    return glm::vec3(x, groundHeight(x, z), z);
}

glm::vec3 World::spawnPosition() const {
    float x = (spawnX_ + 0.5f) * CELL, z = (spawnZ_ + 0.5f) * CELL;
    return glm::vec3(x, groundHeight(x, z) + EYE_H, z);
}

float World::spawnYaw() const { return spawnYaw_; }

bool World::canStand(float x, float z) const {
    int ix = static_cast<int>(std::floor(x / CELL));
    int iz = static_cast<int>(std::floor(z / CELL));
    if (!walkable(ix, iz)) return false;
    float fx = x - ix * CELL, fz = z - iz * CELL;
    if (!walkable(ix - 1, iz) && fx < RADIUS) return false;
    if (!walkable(ix + 1, iz) && fx > CELL - RADIUS) return false;
    if (!walkable(ix, iz - 1) && fz < RADIUS) return false;
    if (!walkable(ix, iz + 1) && fz > CELL - RADIUS) return false;
    if (hasChair_) {
        float cx = chairWX_, cz = chairWZ_;
        float dx = x - cx, dz = z - cz;
        if (dx * dx + dz * dz < 0.85f * 0.85f) return false;
    }
    return true;
}
