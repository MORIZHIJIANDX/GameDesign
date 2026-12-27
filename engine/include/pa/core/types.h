#pragma once
#include <cstdint>
#include <cmath>
#include <algorithm>
#include <string>
#include <vector>
#include <DirectXMath.h>

namespace pa {

constexpr float PI = 3.14159265358979323846f;
constexpr float DEG2RAD = PI / 180.0f;
constexpr float RAD2DEG = 180.0f / PI;

struct Vec2 {
    float x = 0.0f, y = 0.0f;
    Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
};

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    float length() const { return std::sqrt(x * x + y * y + z * z); }
    float lengthSq() const { return x * x + y * y + z * z; }
    Vec3 normalized() const {
        float l = length();
        return l > 1e-6f ? Vec3{x / l, y / l, z / l} : Vec3{0.0f, 1.0f, 0.0f};
    }
};

struct Vec4 {
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;
};

struct Mat4 {
    float m[16] = {
        1,0,0,0,
        0,1,0,0,
        0,0,1,0,
        0,0,0,1
    };

    static Mat4 identity() { return Mat4{}; }

    static Mat4 fromXM(const DirectX::XMMATRIX& xm) {
        Mat4 out;
        DirectX::XMFLOAT4X4 f;
        DirectX::XMStoreFloat4x4(&f, xm);
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c)
                out.m[r * 4 + c] = f.m[r][c];
        return out;
    }

    DirectX::XMMATRIX toXM() const {
        DirectX::XMFLOAT4X4 f;
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c)
                f.m[r][c] = m[r * 4 + c];
        return DirectX::XMLoadFloat4x4(&f);
    }

    static Mat4 translation(const Vec3& t) {
        return fromXM(DirectX::XMMatrixTranslation(t.x, t.y, t.z));
    }

    static Mat4 scale(const Vec3& s) {
        return fromXM(DirectX::XMMatrixScaling(s.x, s.y, s.z));
    }

    static Mat4 rotationX(float rad) { return fromXM(DirectX::XMMatrixRotationX(rad)); }
    static Mat4 rotationY(float rad) { return fromXM(DirectX::XMMatrixRotationY(rad)); }
    static Mat4 rotationZ(float rad) { return fromXM(DirectX::XMMatrixRotationZ(rad)); }

    static Mat4 TRS(const Vec3& t, const Vec3& rotEulerRad, const Vec3& s) {
        using namespace DirectX;
        XMMATRIX ms = XMMatrixScaling(s.x, s.y, s.z);
        XMMATRIX mr = XMMatrixRotationRollPitchYaw(rotEulerRad.x, rotEulerRad.y, rotEulerRad.z);
        XMMATRIX mt = XMMatrixTranslation(t.x, t.y, t.z);
        return fromXM(ms * mr * mt);
    }

    Mat4 operator*(const Mat4& rhs) const {
        return fromXM(DirectX::XMMatrixMultiply(toXM(), rhs.toXM()));
    }

    Mat4 transposed() const {
        return fromXM(DirectX::XMMatrixTranspose(toXM()));
    }
};

inline Vec3 transformPoint(const Mat4& m, const Vec3& p) {
    using namespace DirectX;
    XMVECTOR v = XMVectorSet(p.x, p.y, p.z, 1.0f);
    XMVECTOR r = XMVector3TransformCoord(v, m.toXM());
    XMFLOAT3 f;
    XMStoreFloat3(&f, r);
    return {f.x, f.y, f.z};
}

inline float clampf(float v, float lo, float hi) {
    return std::max(lo, std::min(hi, v));
}

inline float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

} // namespace pa
