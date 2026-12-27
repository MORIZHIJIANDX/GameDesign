#pragma once
#include <pa/core/types.h>
#include <vector>
#include <string>

namespace pa {

enum class SurfaceKind {
    Flat,
    SlopeZ,      // Linearly interpolates yMin (at minZ) to yMax (at maxZ) — stairs & ramps!
    BridgeArchX  // Smooth parabolic arch along X from minX..maxX!
};

struct WalkableSurface {
    std::string name;
    SurfaceKind kind = SurfaceKind::Flat;
    float minX = -10.0f, maxX = 10.0f;
    float minZ = -10.0f, maxZ = 10.0f;
    float y0 = 0.0f;
    float y1 = 0.0f; // peak height for BridgeArchX or top height for SlopeZ
};

struct WallBox2D {
    std::string name;
    float minX = 0.0f, maxX = 0.0f;
    float minZ = 0.0f, maxZ = 0.0f;
    float minY = -10.0f, maxY = 10.0f;
};

class TerrainCollider {
public:
    float worldMinX = -15.0f, worldMaxX = 15.0f;
    float worldMinZ = -7.0f, worldMaxZ = 12.0f;
    float maxStepUp = 0.55f;

    std::vector<WalkableSurface> surfaces;
    std::vector<WallBox2D> walls;

    void clear() { surfaces.clear(); walls.clear(); }

    // Finds highest walkable surface at (x, z) reachable from currentY (supports multi-level bridges & cliffs!)
    bool queryGroundY(float x, float z, float currentY, float& outY) const;
    // Resolves XZ movement against walls, cliff drop-ups, and world bounds with smooth sliding
    Vec3 resolveHorizontalMove(const Vec3& pos, float dx, float dz, float radius) const;
};

} // namespace pa
