#include "desktopsnow/rendering/MonitorRenderer.hpp"
#include "desktopsnow/input/InputController.hpp"
#include "desktopsnow/physics/PhysicsWorld.hpp"
#include "desktopsnow/rendering/D3DDeviceContext.hpp"
#include "desktopsnow/snow/SnowAccumulation.hpp"
#include "desktopsnow/snow/SnowParticlePool.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unordered_set>

namespace desktopsnow {

bool MonitorRenderer::Initialize(D3DDeviceContext& device, ID2D1DeviceContext* dc, float scaleFactor) {
    ReleaseResources();
    device_ = &device;
    if (!dc) return false;

    dc->CreateSolidColorBrush(D2D1::ColorF(0.98f, 0.99f, 1.0f, 1.0f), whiteBrush_.ReleaseAndGetAddressOf());
    dc->CreateSolidColorBrush(D2D1::ColorF(0.08f, 0.14f, 0.24f, 0.24f), shadowBrush_.ReleaseAndGetAddressOf());
    dc->CreateSolidColorBrush(D2D1::ColorF(0.84f, 0.93f, 1.0f, 0.85f), iceHighlightBrush_.ReleaseAndGetAddressOf());
    dc->CreateSolidColorBrush(D2D1::ColorF(0.55f, 0.85f, 1.0f, 0.72f), accentBrush_.ReleaseAndGetAddressOf());
    dc->CreateSolidColorBrush(D2D1::ColorF(0.11f, 0.12f, 0.15f, 0.96f), darkBrush_.ReleaseAndGetAddressOf());
    dc->CreateSolidColorBrush(D2D1::ColorF(0.06f, 0.10f, 0.18f, 0.80f), pillBgBrush_.ReleaseAndGetAddressOf());
    dc->CreateSolidColorBrush(D2D1::ColorF(0.96f, 0.48f, 0.10f, 0.98f), orangeBrush_.ReleaseAndGetAddressOf());
    dc->CreateSolidColorBrush(D2D1::ColorF(0.42f, 0.26f, 0.14f, 0.96f), woodBrush_.ReleaseAndGetAddressOf());
    dc->CreateSolidColorBrush(D2D1::ColorF(0.56f, 0.24f, 0.18f, 0.98f), brickBrush_.ReleaseAndGetAddressOf());
    dc->CreateSolidColorBrush(D2D1::ColorF(0.98f, 0.42f, 0.08f, 0.95f), flameOuterBrush_.ReleaseAndGetAddressOf());
    dc->CreateSolidColorBrush(D2D1::ColorF(1.00f, 0.72f, 0.14f, 0.95f), flameInnerBrush_.ReleaseAndGetAddressOf());
    dc->CreateSolidColorBrush(D2D1::ColorF(1.00f, 0.96f, 0.65f, 0.96f), flameCoreBrush_.ReleaseAndGetAddressOf());
    dc->CreateSolidColorBrush(D2D1::ColorF(0.66f, 0.72f, 0.78f, 0.96f), metalBrush_.ReleaseAndGetAddressOf());
    dc->CreateSolidColorBrush(D2D1::ColorF(0.86f, 0.20f, 0.22f, 0.95f), dangerBrush_.ReleaseAndGetAddressOf());

    dc->CreateSolidColorBrush(D2D1::ColorF(0.82f, 0.14f, 0.18f, 0.96f), scarfBrushes_[0].ReleaseAndGetAddressOf());
    dc->CreateSolidColorBrush(D2D1::ColorF(0.14f, 0.56f, 0.30f, 0.96f), scarfBrushes_[1].ReleaseAndGetAddressOf());
    dc->CreateSolidColorBrush(D2D1::ColorF(0.16f, 0.42f, 0.78f, 0.96f), scarfBrushes_[2].ReleaseAndGetAddressOf());
    dc->CreateSolidColorBrush(D2D1::ColorF(0.68f, 0.22f, 0.62f, 0.96f), scarfBrushes_[3].ReleaseAndGetAddressOf());

    if (device.DWriteFactory()) {
        device.DWriteFactory()->CreateTextFormat(
            L"Segoe UI",
            nullptr,
            DWRITE_FONT_WEIGHT_SEMI_BOLD,
            DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,
            12.0f * scaleFactor,
            L"en-us",
            hintTextFormat_.ReleaseAndGetAddressOf());
        if (SUCCEEDED(device.DWriteFactory()->CreateTextFormat(
                L"Segoe UI",
                nullptr,
                DWRITE_FONT_WEIGHT_SEMI_BOLD,
                DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL,
                11.0f * scaleFactor,
                L"en-us",
                badgeTextFormat_.ReleaseAndGetAddressOf()))) {
            badgeTextFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            badgeTextFormat_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
    }

    return BuildSnowflakeSprites(dc);
}

void MonitorRenderer::ReleaseResources() {
    stripGeometries_.clear();
    for (auto& s : flakeSprites_) s.Reset();
    whiteBrush_.Reset();
    shadowBrush_.Reset();
    iceHighlightBrush_.Reset();
    accentBrush_.Reset();
    darkBrush_.Reset();
    pillBgBrush_.Reset();
    orangeBrush_.Reset();
    woodBrush_.Reset();
    brickBrush_.Reset();
    flameOuterBrush_.Reset();
    flameInnerBrush_.Reset();
    flameCoreBrush_.Reset();
    metalBrush_.Reset();
    dangerBrush_.Reset();
    for (auto& b : scarfBrushes_) b.Reset();
    hintTextFormat_.Reset();
    badgeTextFormat_.Reset();
    device_ = nullptr;
}

bool MonitorRenderer::BuildSnowflakeSprites(ID2D1DeviceContext* dc) {
    constexpr UINT kSpriteSize = 32;
    const float c = 16.0f;

    ComPtr<ID2D1Image> prevTarget;
    dc->GetTarget(prevTarget.ReleaseAndGetAddressOf());

    D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        96.0f, 96.0f);

    ComPtr<ID2D1SolidColorBrush> crispWhite;
    dc->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f), crispWhite.ReleaseAndGetAddressOf());

    for (int shape = 0; shape < 4; ++shape) {
        HRESULT hr = dc->CreateBitmap(D2D1::SizeU(kSpriteSize, kSpriteSize), nullptr, 0, &props,
            flakeSprites_[static_cast<size_t>(shape)].ReleaseAndGetAddressOf());
        if (FAILED(hr)) {
            dc->SetTarget(prevTarget.Get());
            return false;
        }

        dc->SetTarget(flakeSprites_[static_cast<size_t>(shape)].Get());
        dc->BeginDraw();
        dc->Clear(D2D1::ColorF(0, 0, 0, 0));

        if (shape == 0) {
            D2D1_GRADIENT_STOP stops[3] = {
                {0.0f, D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f)},
                {0.55f, D2D1::ColorF(0.95f, 0.98f, 1.0f, 0.85f)},
                {1.0f, D2D1::ColorF(0.90f, 0.96f, 1.0f, 0.0f)}
            };
            ComPtr<ID2D1GradientStopCollection> coll;
            dc->CreateGradientStopCollection(stops, 3, coll.ReleaseAndGetAddressOf());
            ComPtr<ID2D1RadialGradientBrush> rad;
            dc->CreateRadialGradientBrush(
                D2D1::RadialGradientBrushProperties(D2D1::Point2F(c, c), D2D1::Point2F(0, 0), 14.0f, 14.0f),
                coll.Get(), rad.ReleaseAndGetAddressOf());
            dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(c, c), 14.0f, 14.0f), rad.Get());
        } else if (shape == 1) {
            for (int k = 0; k < 6; ++k) {
                float a = k * (kPi / 3.0f);
                float ca = std::cos(a);
                float sa = std::sin(a);
                dc->DrawLine(D2D1::Point2F(c, c), D2D1::Point2F(c + ca * 13.0f, c + sa * 13.0f), crispWhite.Get(), 1.9f);
                float bx = c + ca * 7.5f;
                float by = c + sa * 7.5f;
                for (float side : {-1.0f, 1.0f}) {
                    float ba = a + side * 0.92f;
                    dc->DrawLine(D2D1::Point2F(bx, by), D2D1::Point2F(bx + std::cos(ba) * 4.8f, by + std::sin(ba) * 4.8f), crispWhite.Get(), 1.3f);
                }
            }
            dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(c, c), 2.5f, 2.5f), crispWhite.Get());
        } else if (shape == 2) {
            ComPtr<ID2D1PathGeometry> hex;
            device_->D2DFactory()->CreatePathGeometry(hex.ReleaseAndGetAddressOf());
            ComPtr<ID2D1GeometrySink> sink;
            hex->Open(sink.ReleaseAndGetAddressOf());
            for (int k = 0; k < 6; ++k) {
                float a = k * (kPi / 3.0f);
                D2D1_POINT_2F pt = D2D1::Point2F(c + std::cos(a) * 11.5f, c + std::sin(a) * 11.5f);
                if (k == 0) sink->BeginFigure(pt, D2D1_FIGURE_BEGIN_FILLED);
                else sink->AddLine(pt);
            }
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();

            ComPtr<ID2D1SolidColorBrush> softFill;
            dc->CreateSolidColorBrush(D2D1::ColorF(0.92f, 0.97f, 1.0f, 0.55f), softFill.ReleaseAndGetAddressOf());
            dc->FillGeometry(hex.Get(), softFill.Get());
            dc->DrawGeometry(hex.Get(), crispWhite.Get(), 1.6f);
            for (int k = 0; k < 3; ++k) {
                float a = k * (kPi / 3.0f);
                dc->DrawLine(
                    D2D1::Point2F(c - std::cos(a) * 11.0f, c - std::sin(a) * 11.0f),
                    D2D1::Point2F(c + std::cos(a) * 11.0f, c + std::sin(a) * 11.0f),
                    crispWhite.Get(), 1.1f);
            }
        } else {
            for (int k = 0; k < 6; ++k) {
                float a = k * (kPi / 3.0f);
                float ca = std::cos(a);
                float sa = std::sin(a);
                dc->DrawLine(D2D1::Point2F(c, c), D2D1::Point2F(c + ca * 13.5f, c + sa * 13.5f), crispWhite.Get(), 1.6f);
                for (float d : {5.2f, 9.4f}) {
                    float bx = c + ca * d;
                    float by = c + sa * d;
                    float len = (d < 7.0f) ? 4.4f : 3.2f;
                    for (float side : {-1.0f, 1.0f}) {
                        float ba = a + side * 0.85f;
                        dc->DrawLine(D2D1::Point2F(bx, by), D2D1::Point2F(bx + std::cos(ba) * len, by + std::sin(ba) * len), crispWhite.Get(), 1.15f);
                    }
                }
            }
            dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(c, c), 2.0f, 2.0f), crispWhite.Get());
        }

        dc->EndDraw();
    }

    dc->SetTarget(prevTarget.Get());
    return true;
}

void MonitorRenderer::Render(
    ID2D1DeviceContext* dc,
    const MonitorInfo& monitor,
    const Settings& settings,
    const SnowParticlePool& particles,
    SnowAccumulation& accumulation,
    const PhysicsWorld& physics,
    const InputController& input,
    float interpAlpha) {

    const float scale = monitor.scaleFactor;

    if (settings.accumulation.enabled) {
        RenderAccumulation(dc, accumulation, scale);
    }

    // Placeable desktop fireplaces (behind snowballs/flakes so flames glow warmly)
    RenderFireplaces(dc, physics, input, settings, scale);

    RenderSnowballs(dc, physics, input, settings, interpAlpha, scale);

    if (settings.physics.snowmanDecorations) {
        RenderSnowmenDecorations(dc, physics, interpAlpha, scale);
    }

    if (input.State() == InteractionState::AimingThrow) {
        RenderAimTrajectory(dc, physics, input, settings, scale);
    }

    RenderSplash(dc, physics);

    if (settings.display.enabled) {
        RenderParticles(dc, particles, interpAlpha);
    }

    if (settings.accumulation.shovelMode) {
        RenderShovelCursor(dc, input, settings, scale);
    }

    if (input.State() == InteractionState::AimingThrow && hintTextFormat_ && whiteBrush_) {
        Vec2 anchor = input.AimAnchor();
        const wchar_t* hint = L"Release to throw (Esc to cancel)";
        D2D1_RECT_F rc = D2D1::RectF(anchor.x - 120.0f * scale, anchor.y + 34.0f * scale,
                                      anchor.x + 120.0f * scale, anchor.y + 58.0f * scale);
        dc->DrawTextW(hint, static_cast<UINT32>(wcslen(hint)), hintTextFormat_.Get(), rc, shadowBrush_.Get());
        rc.left -= 1.0f;
        rc.top -= 1.0f;
        dc->DrawTextW(hint, static_cast<UINT32>(wcslen(hint)), hintTextFormat_.Get(), rc, whiteBrush_.Get());
    }
}

void MonitorRenderer::RenderAccumulation(ID2D1DeviceContext* dc, SnowAccumulation& accumulation, float scale) {
    auto& strips = accumulation.MutableStrips();

    for (auto it = stripGeometries_.begin(); it != stripGeometries_.end();) {
        if (strips.find(it->first) == strips.end()) {
            it = stripGeometries_.erase(it);
        } else {
            ++it;
        }
    }

    for (auto& kv : strips) {
        SnowStrip& strip = kv.second;
        auto& cached = stripGeometries_[kv.first];

        if (strip.dirty) {
            cached.fills.clear();
            cached.highlights.clear();
            cached.topY = strip.localY;
            cached.bottomY = strip.localY + 2.0f * scale;

            const size_t n = strip.height.size();
            size_t i = 0;
            while (i < n) {
                while (i < n && (!strip.visibleMask[i] || strip.height[i] < 0.25f)) {
                    ++i;
                }
                if (i >= n) break;

                size_t start = i;
                while (i < n && strip.visibleMask[i] && strip.height[i] >= 0.25f) {
                    ++i;
                }
                size_t end = i;
                if (end - start < 1) continue;

                ComPtr<ID2D1PathGeometry> fillGeom;
                ComPtr<ID2D1PathGeometry> rimGeom;
                device_->D2DFactory()->CreatePathGeometry(fillGeom.ReleaseAndGetAddressOf());
                device_->D2DFactory()->CreatePathGeometry(rimGeom.ReleaseAndGetAddressOf());

                ComPtr<ID2D1GeometrySink> fillSink;
                ComPtr<ID2D1GeometrySink> rimSink;
                fillGeom->Open(fillSink.ReleaseAndGetAddressOf());
                rimGeom->Open(rimSink.ReleaseAndGetAddressOf());

                float baseY = strip.localY + 1.5f;
                float startX = strip.localX + static_cast<float>(start) * strip.cellSize;
                float endX = strip.localX + static_cast<float>(end) * strip.cellSize;

                fillSink->BeginFigure(D2D1::Point2F(startX, baseY), D2D1_FIGURE_BEGIN_FILLED);
                rimSink->BeginFigure(D2D1::Point2F(startX, strip.localY), D2D1_FIGURE_BEGIN_HOLLOW);

                D2D1_POINT_2F prevPt = D2D1::Point2F(startX, strip.localY);
                for (size_t k = start; k < end; ++k) {
                    float cx = strip.localX + (static_cast<float>(k) + 0.5f) * strip.cellSize;
                    float cy = strip.localY - strip.height[k];
                    if (cy < cached.topY) cached.topY = cy;
                    D2D1_POINT_2F currPt = D2D1::Point2F(cx, cy);
                    D2D1_POINT_2F midPt = D2D1::Point2F((prevPt.x + currPt.x) * 0.5f, (prevPt.y + currPt.y) * 0.5f);
                    fillSink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(prevPt, midPt));
                    rimSink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(prevPt, midPt));
                    prevPt = currPt;
                }

                D2D1_POINT_2F tailPt = D2D1::Point2F(endX, strip.localY);
                fillSink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(prevPt, tailPt));
                rimSink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(prevPt, tailPt));
                fillSink->AddLine(D2D1::Point2F(endX, baseY));
                fillSink->EndFigure(D2D1_FIGURE_END_CLOSED);
                rimSink->EndFigure(D2D1_FIGURE_END_OPEN);

                fillSink->Close();
                rimSink->Close();

                cached.fills.push_back(std::move(fillGeom));
                cached.highlights.push_back(std::move(rimGeom));
            }

            strip.dirty = false;
        }

        if (cached.fills.empty()) continue;

        D2D1_GRADIENT_STOP stops[3] = {
            {0.0f, D2D1::ColorF(0.99f, 1.0f, 1.0f, 0.98f)},
            {0.62f, D2D1::ColorF(0.92f, 0.96f, 1.0f, 0.96f)},
            {1.0f, D2D1::ColorF(0.80f, 0.88f, 0.97f, 0.94f)}
        };
        ComPtr<ID2D1GradientStopCollection> coll;
        dc->CreateGradientStopCollection(stops, 3, coll.ReleaseAndGetAddressOf());
        ComPtr<ID2D1LinearGradientBrush> grad;
        dc->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(
                D2D1::Point2F(0.0f, cached.topY),
                D2D1::Point2F(0.0f, cached.bottomY)),
            coll.Get(), grad.ReleaseAndGetAddressOf());

        for (size_t idx = 0; idx < cached.fills.size(); ++idx) {
            dc->SetTransform(D2D1::Matrix3x2F::Translation(0.0f, 1.5f * scale));
            dc->FillGeometry(cached.fills[idx].Get(), shadowBrush_.Get());
            dc->SetTransform(D2D1::Matrix3x2F::Identity());

            dc->FillGeometry(cached.fills[idx].Get(), grad.Get());
            dc->DrawGeometry(cached.highlights[idx].Get(), whiteBrush_.Get(), 1.2f * scale);
        }
    }
}

void MonitorRenderer::RenderSnowballs(
    ID2D1DeviceContext* dc,
    const PhysicsWorld& physics,
    const InputController& input,
    const Settings& settings,
    float alpha,
    float scale) {

    for (const auto& b : physics.Snowballs()) {
        Vec2 p = b.InterpolatedPos(alpha);
        float ang = b.InterpolatedAngle(alpha);
        float r = b.radius;

        dc->FillEllipse(
            D2D1::Ellipse(D2D1::Point2F(p.x + 1.5f * scale, p.y + r * 0.88f), r * 0.85f, r * 0.22f),
            shadowBrush_.Get());

        D2D1_GRADIENT_STOP stops[3] = {
            {0.0f, D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f)},
            {0.68f, D2D1::ColorF(0.92f, 0.96f, 1.0f, 0.99f)},
            {1.0f, D2D1::ColorF(0.74f, 0.84f, 0.95f, 0.98f)}
        };
        ComPtr<ID2D1GradientStopCollection> coll;
        dc->CreateGradientStopCollection(stops, 3, coll.ReleaseAndGetAddressOf());
        ComPtr<ID2D1RadialGradientBrush> rad;
        dc->CreateRadialGradientBrush(
            D2D1::RadialGradientBrushProperties(
                D2D1::Point2F(p.x, p.y),
                D2D1::Point2F(-r * 0.28f, -r * 0.30f),
                r, r),
            coll.Get(), rad.ReleaseAndGetAddressOf());

        dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(p.x, p.y), r, r), rad.Get());
        dc->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(p.x, p.y), r, r), iceHighlightBrush_.Get(), 1.1f * scale);

        uint32_t s = b.speckleSeed;
        for (int k = 0; k < 5; ++k) {
            s = s * 1664525u + 1013904223u;
            float distFrac = 0.24f + 0.54f * static_cast<float>((s >> 8) & 0xFF) / 255.0f;
            s = s * 1664525u + 1013904223u;
            float baseAng = kTwoPi * static_cast<float>((s >> 8) & 0xFF) / 255.0f;
            float a = baseAng + ang;
            float sx = p.x + std::cos(a) * r * distFrac;
            float sy = p.y + std::sin(a) * r * distFrac;
            float sr = std::max(1.1f, r * 0.085f);
            dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(sx, sy), sr, sr), iceHighlightBrush_.Get());
        }

        // Subtle hover/selection ring + clear size pill showing tier & diameter
        bool isFocused = (b.id == input.HoveredBallId() || b.id == input.ActiveBallId());
        if (isFocused) {
            dc->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(p.x, p.y), r + 3.0f * scale, r + 3.0f * scale),
                accentBrush_.Get(), 1.8f * scale);

            // Size progress ring while actively rolling/collecting snow
            if (b.id == input.ActiveBallId() && input.State() == InteractionState::CollectingRoll && device_->D2DFactory()) {
                float minR = Snowball::kMinRadius * scale;
                float refR = Snowball::kSizeRingRefRadius * scale;
                float frac = Clamp((r - minR) / std::max(1.0f, refR - minR), 0.0f, 1.0f);
                if (frac > 0.02f) {
                    float ringR = r + 7.0f * scale;
                    float endAng = -kPi * 0.5f + frac * kTwoPi;
                    ComPtr<ID2D1PathGeometry> arcGeom;
                    ComPtr<ID2D1GeometrySink> sink;
                    if (SUCCEEDED(device_->D2DFactory()->CreatePathGeometry(arcGeom.ReleaseAndGetAddressOf())) &&
                        SUCCEEDED(arcGeom->Open(sink.ReleaseAndGetAddressOf()))) {
                        sink->BeginFigure(D2D1::Point2F(p.x, p.y - ringR), D2D1_FIGURE_BEGIN_HOLLOW);
                        if (frac >= 0.995f) {
                            sink->AddArc(D2D1::ArcSegment(D2D1::Point2F(p.x, p.y + ringR),
                                D2D1::SizeF(ringR, ringR), 0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL));
                            sink->AddArc(D2D1::ArcSegment(D2D1::Point2F(p.x, p.y - ringR),
                                D2D1::SizeF(ringR, ringR), 0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE, D2D1_ARC_SIZE_SMALL));
                        } else {
                            D2D1_POINT_2F endPt = D2D1::Point2F(p.x + std::cos(endAng) * ringR, p.y + std::sin(endAng) * ringR);
                            sink->AddArc(D2D1::ArcSegment(endPt,
                                D2D1::SizeF(ringR, ringR), 0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE,
                                frac > 0.5f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
                        }
                        sink->EndFigure(D2D1_FIGURE_END_OPEN);
                        sink->Close();
                        dc->DrawGeometry(arcGeom.Get(), whiteBrush_.Get(), 2.2f * scale);
                    }
                }
            }

            // Crisp translucent size badge above snowball
            if (badgeTextFormat_ && pillBgBrush_ && whiteBrush_) {
                int diamPx = static_cast<int>(std::round((2.0f * r) / std::max(0.5f, scale)));
                wchar_t label[64];
                std::swprintf(label, std::size(label), L"%s  •  %d px", b.SizeTierLabel(scale), diamPx);

                float pillW = 136.0f * scale;
                float pillH = 22.0f * scale;
                float pillY = std::max(6.0f * scale, p.y - r - 34.0f * scale);
                D2D1_RECT_F pillRc = D2D1::RectF(p.x - pillW * 0.5f, pillY, p.x + pillW * 0.5f, pillY + pillH);
                dc->FillRoundedRectangle(D2D1::RoundedRect(pillRc, 6.0f * scale, 6.0f * scale), pillBgBrush_.Get());
                dc->DrawRoundedRectangle(D2D1::RoundedRect(pillRc, 6.0f * scale, 6.0f * scale), accentBrush_.Get(), 1.0f * scale);
                dc->DrawTextW(label, static_cast<UINT32>(wcslen(label)), badgeTextFormat_.Get(), pillRc, whiteBrush_.Get());
            }
        }
    }

    // Subtle scoop indicator when hovering grabbable accumulated snow (Normal mode only)
    if (!settings.accumulation.shovelMode && input.State() == InteractionState::Idle &&
        input.IsHoveringSnow() && input.HoveredBallId() == 0 && input.HoveredFireplaceId() == 0 && accentBrush_) {
        Vec2 cur = input.CurrentCursor();
        dc->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cur.x, cur.y), 9.0f * scale, 9.0f * scale),
            accentBrush_.Get(), 1.5f * scale);
    }
}

void MonitorRenderer::RenderSnowmenDecorations(ID2D1DeviceContext* dc, const PhysicsWorld& physics, float alpha, float scale) {
    for (const auto& sm : physics.Snowmen()) {
        if (!sm.decorated || sm.ballIds.size() < 3) continue;

        const Snowball* base = physics.FindSnowball(sm.ballIds[0]);
        const Snowball* mid = physics.FindSnowball(sm.ballIds[1]);
        const Snowball* head = physics.FindSnowball(sm.ballIds[2]);
        if (!base || !mid || !head) continue;

        Vec2 midPos = mid->InterpolatedPos(alpha);
        Vec2 headPos = head->InterpolatedPos(alpha);
        float mr = mid->radius;
        float hr = head->radius;

        float armLen = mr * 1.45f;
        for (float side : {-1.0f, 1.0f}) {
            D2D1_POINT_2F start = D2D1::Point2F(midPos.x + side * mr * 0.82f, midPos.y - mr * 0.10f);
            D2D1_POINT_2F end = D2D1::Point2F(midPos.x + side * (mr * 0.82f + armLen), midPos.y - mr * 0.65f);
            dc->DrawLine(start, end, woodBrush_.Get(), std::max(1.8f, 2.4f * scale));
            D2D1_POINT_2F forkBase = D2D1::Point2F(Lerp(start.x, end.x, 0.72f), Lerp(start.y, end.y, 0.72f));
            D2D1_POINT_2F forkTip = D2D1::Point2F(forkBase.x + side * armLen * 0.28f, forkBase.y - armLen * 0.34f);
            dc->DrawLine(forkBase, forkTip, woodBrush_.Get(), std::max(1.3f, 1.7f * scale));
        }

        float btnR = std::max(1.6f, mr * 0.11f);
        for (int k = -1; k <= 1; ++k) {
            dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(midPos.x, midPos.y + k * mr * 0.34f), btnR, btnR), darkBrush_.Get());
        }

        ID2D1SolidColorBrush* scarfBrush = scarfBrushes_[static_cast<size_t>(sm.scarfColorIndex % 4)].Get();
        float neckY = (headPos.y + hr * 0.78f + midPos.y - mr * 0.78f) * 0.5f;
        float scarfW = hr * 1.85f;
        float scarfH = std::max(4.5f, hr * 0.32f);
        dc->FillRoundedRectangle(
            D2D1::RoundedRect(
                D2D1::RectF(headPos.x - scarfW * 0.5f, neckY - scarfH * 0.5f,
                            headPos.x + scarfW * 0.5f, neckY + scarfH * 0.5f),
                scarfH * 0.4f, scarfH * 0.4f),
            scarfBrush);
        dc->FillRoundedRectangle(
            D2D1::RoundedRect(
                D2D1::RectF(headPos.x + scarfW * 0.14f, neckY,
                            headPos.x + scarfW * 0.14f + scarfH * 0.95f, neckY + mr * 0.85f),
                scarfH * 0.3f, scarfH * 0.3f),
            scarfBrush);

        float eyeR = std::max(1.5f, hr * 0.11f);
        dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(headPos.x - hr * 0.30f, headPos.y - hr * 0.18f), eyeR, eyeR), darkBrush_.Get());
        dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(headPos.x + hr * 0.30f, headPos.y - hr * 0.18f), eyeR, eyeR), darkBrush_.Get());

        float smileR = std::max(1.0f, hr * 0.065f);
        for (int k = -2; k <= 2; ++k) {
            float sx = headPos.x + k * hr * 0.14f;
            float sy = headPos.y + hr * 0.34f - (k * k) * hr * 0.025f;
            dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(sx, sy), smileR, smileR), darkBrush_.Get());
        }

        ComPtr<ID2D1PathGeometry> nose;
        if (SUCCEEDED(device_->D2DFactory()->CreatePathGeometry(nose.ReleaseAndGetAddressOf()))) {
            ComPtr<ID2D1GeometrySink> sink;
            if (SUCCEEDED(nose->Open(sink.ReleaseAndGetAddressOf()))) {
                sink->BeginFigure(D2D1::Point2F(headPos.x, headPos.y - hr * 0.05f), D2D1_FIGURE_BEGIN_FILLED);
                sink->AddLine(D2D1::Point2F(headPos.x + hr * 0.72f, headPos.y + hr * 0.08f));
                sink->AddLine(D2D1::Point2F(headPos.x, headPos.y + hr * 0.16f));
                sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                sink->Close();
                dc->FillGeometry(nose.Get(), orangeBrush_.Get());
            }
        }

        float hatY = headPos.y - hr * 0.85f;
        float brimW = hr * 2.15f;
        float brimH = std::max(3.5f, hr * 0.22f);
        float crownW = hr * 1.35f;
        float crownH = hr * 1.10f;

        D2D1::Matrix3x2F hatXf = D2D1::Matrix3x2F::Rotation(sm.hatTilt * (180.0f / kPi), D2D1::Point2F(headPos.x, hatY));
        dc->SetTransform(hatXf);
        dc->FillRoundedRectangle(
            D2D1::RoundedRect(
                D2D1::RectF(headPos.x - brimW * 0.5f, hatY - brimH * 0.5f,
                            headPos.x + brimW * 0.5f, hatY + brimH * 0.5f),
                2.0f, 2.0f),
            darkBrush_.Get());
        dc->FillRoundedRectangle(
            D2D1::RoundedRect(
                D2D1::RectF(headPos.x - crownW * 0.5f, hatY - crownH,
                            headPos.x + crownW * 0.5f, hatY),
                2.5f, 2.5f),
            darkBrush_.Get());
        dc->FillRectangle(
            D2D1::RectF(headPos.x - crownW * 0.5f, hatY - crownH * 0.28f,
                        headPos.x + crownW * 0.5f, hatY - crownH * 0.06f),
            scarfBrush);
        dc->SetTransform(D2D1::Matrix3x2F::Identity());
    }
}

void MonitorRenderer::RenderFireplaces(
    ID2D1DeviceContext* dc,
    const PhysicsWorld& physics,
    const InputController& input,
    const Settings&,
    float scale) {

    for (const auto& fp : physics.Fireplaces()) {
        float x = fp.pos.x;
        float y = fp.pos.y;
        float hw = fp.width * 0.5f;
        float hh = fp.height * 0.5f;
        float flicker = 0.90f + 0.12f * std::sin(fp.animPhase * 1.3f) + 0.06f * std::sin(fp.animPhase * 2.9f);

        // 1. Soft warm radial amber glow across the snow & desktop
        D2D1_GRADIENT_STOP glowStops[3] = {
            {0.0f, D2D1::ColorF(1.0f, 0.55f, 0.12f, 0.34f * flicker)},
            {0.45f, D2D1::ColorF(1.0f, 0.38f, 0.06f, 0.12f * flicker)},
            {1.0f, D2D1::ColorF(1.0f, 0.25f, 0.02f, 0.0f)}
        };
        ComPtr<ID2D1GradientStopCollection> glowColl;
        if (SUCCEEDED(dc->CreateGradientStopCollection(glowStops, 3, glowColl.ReleaseAndGetAddressOf()))) {
            ComPtr<ID2D1RadialGradientBrush> glow;
            if (SUCCEEDED(dc->CreateRadialGradientBrush(
                    D2D1::RadialGradientBrushProperties(D2D1::Point2F(x, y + hh * 0.15f), D2D1::Point2F(0, 0),
                        fp.heatRadius * 0.85f, fp.heatRadius * 0.65f),
                    glowColl.Get(), glow.ReleaseAndGetAddressOf()))) {
                dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x, y + hh * 0.15f),
                    fp.heatRadius * 0.85f, fp.heatRadius * 0.65f), glow.Get());
            }
        }

        // Hover heat-radius ring
        bool hovered = (fp.id == input.HoveredFireplaceId() || fp.id == input.ActiveFireplaceId());
        if (hovered && flameInnerBrush_) {
            flameInnerBrush_->SetOpacity(0.35f);
            dc->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(x, y), fp.heatRadius, fp.heatRadius),
                flameInnerBrush_.Get(), 1.4f * scale);
            flameInnerBrush_->SetOpacity(0.95f);
        }

        // 2. Contact shadow
        dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x, y + hh), hw * 1.1f, 4.0f * scale), shadowBrush_.Get());

        // 3. Stone/brick chimney & hearth frame
        dc->FillRoundedRectangle(D2D1::RoundedRect(
            D2D1::RectF(x - hw * 0.42f, y - hh - 10.0f * scale, x + hw * 0.42f, y - hh + 4.0f * scale),
            2.0f * scale, 2.0f * scale), brickBrush_.Get());
        dc->FillRoundedRectangle(D2D1::RoundedRect(
            D2D1::RectF(x - hw * 0.56f, y - hh - 13.0f * scale, x + hw * 0.56f, y - hh - 7.0f * scale),
            2.0f * scale, 2.0f * scale), darkBrush_.Get());
        dc->FillRoundedRectangle(D2D1::RoundedRect(
            D2D1::RectF(x - hw, y - hh, x + hw, y + hh),
            4.0f * scale, 4.0f * scale), brickBrush_.Get());
        // Mantel ledge
        dc->FillRoundedRectangle(D2D1::RoundedRect(
            D2D1::RectF(x - hw - 4.0f * scale, y - hh - 2.0f * scale, x + hw + 4.0f * scale, y - hh + 7.0f * scale),
            2.5f * scale, 2.5f * scale), darkBrush_.Get());

        // 4. Dark firebox arch opening
        float boxW = hw * 0.72f;
        float boxTop = y - hh * 0.42f;
        float boxBot = y + hh - 3.0f * scale;
        dc->FillRoundedRectangle(D2D1::RoundedRect(
            D2D1::RectF(x - boxW, boxTop, x + boxW, boxBot),
            8.0f * scale, 8.0f * scale), darkBrush_.Get());

        // 5. Crossed wooden logs
        dc->DrawLine(D2D1::Point2F(x - boxW * 0.72f, boxBot - 3.0f * scale),
                     D2D1::Point2F(x + boxW * 0.72f, boxBot - 11.0f * scale), woodBrush_.Get(), 5.0f * scale);
        dc->DrawLine(D2D1::Point2F(x + boxW * 0.72f, boxBot - 3.0f * scale),
                     D2D1::Point2F(x - boxW * 0.72f, boxBot - 11.0f * scale), woodBrush_.Get(), 5.0f * scale);

        // 6. Animated flickering multi-layer flames
        auto drawFlame = [&](float wFrac, float hScale, float phaseOff, ID2D1SolidColorBrush* brush) {
            float sway = std::sin(fp.animPhase * 1.6f + phaseOff) * 4.0f * scale;
            float tipY = boxBot - (boxBot - boxTop) * hScale * flicker;
            float baseY = boxBot - 4.0f * scale;
            float fw = boxW * wFrac;

            ComPtr<ID2D1PathGeometry> g;
            ComPtr<ID2D1GeometrySink> s;
            if (SUCCEEDED(device_->D2DFactory()->CreatePathGeometry(g.ReleaseAndGetAddressOf())) &&
                SUCCEEDED(g->Open(s.ReleaseAndGetAddressOf()))) {
                s->BeginFigure(D2D1::Point2F(x - fw, baseY), D2D1_FIGURE_BEGIN_FILLED);
                s->AddQuadraticBezier(D2D1::QuadraticBezierSegment(
                    D2D1::Point2F(x - fw * 1.15f, Lerp(baseY, tipY, 0.55f)),
                    D2D1::Point2F(x + sway, tipY)));
                s->AddQuadraticBezier(D2D1::QuadraticBezierSegment(
                    D2D1::Point2F(x + fw * 1.15f, Lerp(baseY, tipY, 0.55f)),
                    D2D1::Point2F(x + fw, baseY)));
                s->EndFigure(D2D1_FIGURE_END_CLOSED);
                s->Close();
                dc->FillGeometry(g.Get(), brush);
            }
        };

        drawFlame(0.62f, 0.88f, 0.0f, flameOuterBrush_.Get());
        drawFlame(0.42f, 0.68f, 1.4f, flameInnerBrush_.Get());
        drawFlame(0.22f, 0.44f, 2.7f, flameCoreBrush_.Get());

        // 7. Subtle hover remove (×) badge at top-right corner
        if (hovered && dangerBrush_ && whiteBrush_) {
            Vec2 cc = fp.CloseButtonCenter(scale);
            float cr = fp.CloseButtonRadius(scale);
            dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cc.x, cc.y), cr, cr), dangerBrush_.Get());
            dc->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cc.x, cc.y), cr, cr), whiteBrush_.Get(), 1.2f * scale);
            float d = cr * 0.45f;
            dc->DrawLine(D2D1::Point2F(cc.x - d, cc.y - d), D2D1::Point2F(cc.x + d, cc.y + d), whiteBrush_.Get(), 1.8f * scale);
            dc->DrawLine(D2D1::Point2F(cc.x + d, cc.y - d), D2D1::Point2F(cc.x - d, cc.y + d), whiteBrush_.Get(), 1.8f * scale);
        }
    }

    // Rising embers & gentle steam wisps
    for (const auto& em : physics.Embers()) {
        float t = Clamp(em.life / std::max(0.01f, em.maxLife), 0.0f, 1.0f);
        if (em.isSteam) {
            whiteBrush_->SetOpacity(0.45f * (1.0f - t));
            dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(em.x, em.y), em.radius, em.radius), whiteBrush_.Get());
        } else {
            flameInnerBrush_->SetOpacity(0.95f * (1.0f - t));
            dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(em.x, em.y), em.radius, em.radius), flameInnerBrush_.Get());
        }
    }
    whiteBrush_->SetOpacity(1.0f);
    flameInnerBrush_->SetOpacity(0.95f);
}

void MonitorRenderer::RenderShovelCursor(
    ID2D1DeviceContext* dc,
    const InputController& input,
    const Settings& settings,
    float scale) {

    bool active = (input.State() == InteractionState::Shoveling ||
                   input.IsHoveringSnow() ||
                   input.HoveredBallId() != 0);
    if (!active || input.HoveredFireplaceId() != 0) return;

    Vec2 cur = input.CurrentCursor();
    float halfW = settings.accumulation.shovelWidth * 0.5f * scale;
    float bladeH = halfW * 0.72f;

    // Subtle clear-width indicator ring
    if (dangerBrush_) {
        dangerBrush_->SetOpacity(input.State() == InteractionState::Shoveling ? 0.55f : 0.30f);
        dc->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cur.x, cur.y), halfW, halfW * 0.55f),
            dangerBrush_.Get(), 1.5f * scale);
        dangerBrush_->SetOpacity(0.95f);
    }

    float tilt = (input.State() == InteractionState::Shoveling) ? -48.0f : -32.0f;
    dc->SetTransform(D2D1::Matrix3x2F::Rotation(tilt, D2D1::Point2F(cur.x, cur.y)));

    // Wooden handle extending upward-right
    dc->DrawLine(D2D1::Point2F(cur.x, cur.y - bladeH * 0.3f),
                 D2D1::Point2F(cur.x, cur.y - bladeH - 28.0f * scale),
                 woodBrush_.Get(), 4.5f * scale);
    // D-grip handle cap
    dc->DrawLine(D2D1::Point2F(cur.x - 6.0f * scale, cur.y - bladeH - 28.0f * scale),
                 D2D1::Point2F(cur.x + 6.0f * scale, cur.y - bladeH - 28.0f * scale),
                 darkBrush_.Get(), 3.2f * scale);
    // Brushed metal scoop blade centered at cursor
    dc->FillRoundedRectangle(D2D1::RoundedRect(
        D2D1::RectF(cur.x - halfW * 0.55f, cur.y - bladeH * 0.55f, cur.x + halfW * 0.55f, cur.y + bladeH * 0.45f),
        3.0f * scale, 5.0f * scale), metalBrush_.Get());
    dc->DrawRoundedRectangle(D2D1::RoundedRect(
        D2D1::RectF(cur.x - halfW * 0.55f, cur.y - bladeH * 0.55f, cur.x + halfW * 0.55f, cur.y + bladeH * 0.45f),
        3.0f * scale, 5.0f * scale), darkBrush_.Get(), 1.4f * scale);

    dc->SetTransform(D2D1::Matrix3x2F::Identity());
}

void MonitorRenderer::RenderAimTrajectory(
    ID2D1DeviceContext* dc,
    const PhysicsWorld&,
    const InputController& input,
    const Settings& settings,
    float scale) {

    Vec2 anchor = input.AimAnchor();
    Vec2 cursor = input.CurrentCursor();
    Vec2 launchVel = input.AimLaunchVelocity(settings, scale);

    dc->DrawLine(D2D1::Point2F(anchor.x, anchor.y), D2D1::Point2F(cursor.x, cursor.y), accentBrush_.Get(), 1.5f * scale);

    if (launchVel.LengthSq() < 25.0f) return;

    PhysicsSettings scaledPhys = settings.physics;
    scaledPhys.gravity *= scale;
    auto pts = PhysicsWorld::PredictTrajectory(anchor, launchVel, scaledPhys, 18, 0.042f);

    for (size_t i = 0; i < pts.size(); ++i) {
        float t = static_cast<float>(i) / static_cast<float>(pts.size());
        float dotR = Lerp(4.2f, 1.6f, t) * scale;
        whiteBrush_->SetOpacity(Lerp(0.88f, 0.14f, t));
        dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(pts[i].x, pts[i].y), dotR, dotR), whiteBrush_.Get());
    }
    whiteBrush_->SetOpacity(1.0f);
}

void MonitorRenderer::RenderParticles(ID2D1DeviceContext* dc, const SnowParticlePool& particles, float alpha) {
    const auto& pool = particles.Particles();
    const size_t count = particles.ActiveCount();

    for (size_t i = 0; i < count; ++i) {
        const SnowParticle& p = pool[i];
        ID2D1Bitmap1* sprite = flakeSprites_[p.shape & 3].Get();
        if (!sprite) continue;

        float x = Lerp(p.prevX, p.x, alpha);
        float y = Lerp(p.prevY, p.y, alpha);
        float rot = Lerp(p.prevRotation, p.rotation, alpha);
        float r = p.radius;
        D2D1::Matrix3x2F xf = D2D1::Matrix3x2F::Rotation(rot * (180.0f / kPi), D2D1::Point2F(x, y));
        dc->SetTransform(xf);
        D2D1_RECT_F dst = D2D1::RectF(x - r * 1.4f, y - r * 1.4f, x + r * 1.4f, y + r * 1.4f);
        dc->DrawBitmap(sprite, dst, p.opacity, D2D1_INTERPOLATION_MODE_LINEAR);
    }

    dc->SetTransform(D2D1::Matrix3x2F::Identity());
}

void MonitorRenderer::RenderSplash(ID2D1DeviceContext* dc, const PhysicsWorld& physics) {
    for (const auto& sp : physics.SplashParticles()) {
        float t = Clamp(sp.life / std::max(0.01f, sp.maxLife), 0.0f, 1.0f);
        whiteBrush_->SetOpacity(sp.opacity * (1.0f - t));
        dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(sp.x, sp.y), sp.radius, sp.radius), whiteBrush_.Get());
    }
    whiteBrush_->SetOpacity(1.0f);
}

} // namespace desktopsnow
