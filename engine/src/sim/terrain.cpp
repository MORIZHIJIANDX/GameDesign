#include <pa/sim/terrain.h>
#include <cmath>

namespace pa {

static float evaluateSurfaceY(const WalkableSurface& s, float x, float z) {
    switch (s.kind) {
        case SurfaceKind::Flat:
            return s.y0;
        case SurfaceKind::SlopeZ: {
            float t = clampf((z - s.minZ) / std::max(0.001f, s.maxZ - s.minZ), 0.0f, 1.0f);
            return lerpf(s.y0, s.y1, t);
        }
        case SurfaceKind::BridgeArchX: {
            float mid = (s.minX + s.maxX) * 0.5f;
            float half = std::max(0.001f, (s.maxX - s.minX) * 0.5f);
            float u = clampf((x - mid) / half, -1.0f, 1.0f);
            return s.y0 + (1.0f - u * u) * (s.y1 - s.y0);
        }
    }
    return s.y0;
}

bool TerrainCollider::queryGroundY(float x, float z, float currentY, float& outY) const {
    bool found = false;
    float bestY = -1e9f;
    for (const auto& s : surfaces) {
        if (x >= s.minX && x <= s.maxX && z >= s.minZ && z <= s.maxZ) {
            float sy = evaluateSurfaceY(s, x, z);
            if (sy <= currentY + maxStepUp && sy > bestY) {
                bestY = sy;
                found = true;
            }
        }
    }
    if (found) outY = bestY;
    return found;
}

Vec3 TerrainCollider::resolveHorizontalMove(const Vec3& pos, float dx, float dz, float radius) const {
    auto blocked = [&](float tx, float tz) -> bool {
        if (tx < worldMinX + radius || tx > worldMaxX - radius ||
            tz < worldMinZ + radius || tz > worldMaxZ - radius) {
            return true;
        }
        for (const auto& w : walls) {
            if (pos.y + 1.5f > w.minY && pos.y + 0.1f < w.maxY) {
                if (tx + radius > w.minX && tx - radius < w.maxX &&
                    tz + radius > w.minZ && tz - radius < w.maxZ) {
                    return true;
                }
            }
        }
        float gy = 0.0f;
        if (!queryGroundY(tx, tz, pos.y, gy)) {
            return true;
        }
        if (gy - pos.y > maxStepUp) {
            return true;
        }
        return false;
    };

    Vec3 out = pos;
    if (!blocked(out.x + dx, out.z)) out.x += dx;
    if (!blocked(out.x, out.z + dz)) out.z += dz;
    return out;
}

} // namespace pa
