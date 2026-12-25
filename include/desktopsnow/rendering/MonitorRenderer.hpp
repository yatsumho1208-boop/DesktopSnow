#pragma once

#include "desktopsnow/core/ComPtr.hpp"
#include "desktopsnow/core/Types.hpp"
#include "desktopsnow/settings/Settings.hpp"

#include <array>
#include <d2d1_1.h>
#include <dwrite.h>
#include <unordered_map>
#include <vector>

namespace desktopsnow {

class D3DDeviceContext;
class SnowParticlePool;
class SnowAccumulation;
class PhysicsWorld;
class InputController;

class MonitorRenderer {
public:
    MonitorRenderer() = default;
    ~MonitorRenderer() = default;

    bool Initialize(D3DDeviceContext& device, ID2D1DeviceContext* dc, float scaleFactor);
    void ReleaseResources();

    void Render(
        ID2D1DeviceContext* dc,
        const MonitorInfo& monitor,
        const Settings& settings,
        const SnowParticlePool& particles,
        SnowAccumulation& accumulation,
        const PhysicsWorld& physics,
        const InputController& input,
        float interpAlpha);

private:
    bool BuildSnowflakeSprites(ID2D1DeviceContext* dc);
    void RenderAccumulation(ID2D1DeviceContext* dc, SnowAccumulation& accumulation, float scale);
    void RenderSnowballs(ID2D1DeviceContext* dc, const PhysicsWorld& physics, const InputController& input, const Settings& settings, float alpha, float scale);
    void RenderSnowmenDecorations(ID2D1DeviceContext* dc, const PhysicsWorld& physics, float alpha, float scale);
    void RenderFireplaces(ID2D1DeviceContext* dc, const PhysicsWorld& physics, const InputController& input, const Settings& settings, float scale);
    void RenderShovelCursor(ID2D1DeviceContext* dc, const InputController& input, const Settings& settings, float scale);
    void RenderAimTrajectory(ID2D1DeviceContext* dc, const PhysicsWorld& physics, const InputController& input, const Settings& settings, float scale);
    void RenderParticles(ID2D1DeviceContext* dc, const SnowParticlePool& particles, float alpha);
    void RenderSplash(ID2D1DeviceContext* dc, const PhysicsWorld& physics);

    struct CachedStripGeometry {
        std::vector<ComPtr<ID2D1PathGeometry>> fills;
        std::vector<ComPtr<ID2D1PathGeometry>> highlights;
        float topY = 0.0f;
        float bottomY = 0.0f;
    };

    D3DDeviceContext* device_ = nullptr;
    std::array<ComPtr<ID2D1Bitmap1>, 4> flakeSprites_;
    ComPtr<ID2D1SolidColorBrush> whiteBrush_;
    ComPtr<ID2D1SolidColorBrush> shadowBrush_;
    ComPtr<ID2D1SolidColorBrush> iceHighlightBrush_;
    ComPtr<ID2D1SolidColorBrush> accentBrush_;
    ComPtr<ID2D1SolidColorBrush> darkBrush_;
    ComPtr<ID2D1SolidColorBrush> pillBgBrush_;
    ComPtr<ID2D1SolidColorBrush> orangeBrush_;
    ComPtr<ID2D1SolidColorBrush> woodBrush_;
    ComPtr<ID2D1SolidColorBrush> brickBrush_;
    ComPtr<ID2D1SolidColorBrush> flameOuterBrush_;
    ComPtr<ID2D1SolidColorBrush> flameInnerBrush_;
    ComPtr<ID2D1SolidColorBrush> flameCoreBrush_;
    ComPtr<ID2D1SolidColorBrush> metalBrush_;
    ComPtr<ID2D1SolidColorBrush> dangerBrush_;
    ComPtr<ID2D1SolidColorBrush> scarfBrushes_[4];
    ComPtr<IDWriteTextFormat> hintTextFormat_;
    ComPtr<IDWriteTextFormat> badgeTextFormat_;

    std::unordered_map<uint64_t, CachedStripGeometry> stripGeometries_;
};

} // namespace desktopsnow
