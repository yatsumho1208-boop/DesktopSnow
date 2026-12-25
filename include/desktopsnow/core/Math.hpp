#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace desktopsnow {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;

    constexpr Vec2() = default;
    constexpr Vec2(float x_, float y_) : x(x_), y(y_) {}

    constexpr Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    constexpr Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    constexpr Vec2 operator*(float s) const { return {x * s, y * s}; }
    constexpr Vec2 operator/(float s) const { return {x / s, y / s}; }
    constexpr Vec2 operator-() const { return {-x, -y}; }

    Vec2& operator+=(const Vec2& o) { x += o.x; y += o.y; return *this; }
    Vec2& operator-=(const Vec2& o) { x -= o.x; y -= o.y; return *this; }
    Vec2& operator*=(float s) { x *= s; y *= s; return *this; }

    float LengthSq() const { return x * x + y * y; }
    float Length() const { return std::sqrt(x * x + y * y); }

    Vec2 Normalized() const {
        float len = Length();
        if (len > 1e-6f) return {x / len, y / len};
        return {0.0f, 0.0f};
    }

    static constexpr float Dot(const Vec2& a, const Vec2& b) {
        return a.x * b.x + a.y * b.y;
    }

    static constexpr float Cross(const Vec2& a, const Vec2& b) {
        return a.x * b.y - a.y * b.x;
    }
};

struct RectI {
    int32_t left = 0;
    int32_t top = 0;
    int32_t right = 0;
    int32_t bottom = 0;

    constexpr int32_t Width() const { return right - left; }
    constexpr int32_t Height() const { return bottom - top; }
    constexpr bool Contains(int32_t x, int32_t y) const {
        return x >= left && x < right && y >= top && y < bottom;
    }
    constexpr bool Intersects(const RectI& o) const {
        return left < o.right && right > o.left && top < o.bottom && bottom > o.top;
    }
};

struct RectF {
    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;

    constexpr float Width() const { return right - left; }
    constexpr float Height() const { return bottom - top; }
    constexpr bool Contains(float x, float y) const {
        return x >= left && x < right && y >= top && y < bottom;
    }
    constexpr bool Intersects(const RectF& o) const {
        return left < o.right && right > o.left && top < o.bottom && bottom > o.top;
    }
};

struct ColorF {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;
};

template <typename T>
constexpr T Clamp(T v, T lo, T hi) {
    return (v < lo) ? lo : (v > hi) ? hi : v;
}

constexpr float Lerp(float a, float b, float t) {
    return a + (b - a) * t;
}

inline Vec2 Lerp(const Vec2& a, const Vec2& b, float t) {
    return {Lerp(a.x, b.x, t), Lerp(a.y, b.y, t)};
}

inline float SmoothStep(float edge0, float edge1, float x) {
    float t = Clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Fast deterministic PRNG (xoshiro128++ variant) for zero-overhead simulation randomness.
class Rng {
public:
    explicit Rng(uint64_t seed = 0x5EED123456789ABFULL) {
        Seed(seed);
    }

    void Seed(uint64_t seed) {
        uint64_t z = seed + 0x9E3779B97F4A7C15ULL;
        auto splitmix = [&]() -> uint32_t {
            z += 0x9E3779B97F4A7C15ULL;
            uint64_t r = z;
            r = (r ^ (r >> 30)) * 0xBF58476D1CE4E5B9ULL;
            r = (r ^ (r >> 27)) * 0x94D049BB133111EBULL;
            return static_cast<uint32_t>(r ^ (r >> 31));
        };
        s_[0] = splitmix();
        s_[1] = splitmix();
        s_[2] = splitmix();
        s_[3] = splitmix();
    }

    uint32_t NextU32() {
        const uint32_t result = Rotl(s_[0] + s_[3], 7) + s_[0];
        const uint32_t t = s_[1] << 9;
        s_[2] ^= s_[0];
        s_[3] ^= s_[1];
        s_[1] ^= s_[2];
        s_[0] ^= s_[3];
        s_[2] ^= t;
        s_[3] = Rotl(s_[3], 11);
        return result;
    }

    float NextFloat01() {
        return static_cast<float>(NextU32() >> 8) * (1.0f / 16777216.0f);
    }

    float Range(float lo, float hi) {
        return lo + (hi - lo) * NextFloat01();
    }

    int RangeInt(int lo, int hiInclusive) {
        if (hiInclusive <= lo) return lo;
        uint32_t span = static_cast<uint32_t>(hiInclusive - lo + 1);
        return lo + static_cast<int>(NextU32() % span);
    }

private:
    static constexpr uint32_t Rotl(uint32_t x, int k) {
        return (x << k) | (x >> (32 - k));
    }

    uint32_t s_[4]{1, 2, 3, 4};
};

} // namespace desktopsnow
