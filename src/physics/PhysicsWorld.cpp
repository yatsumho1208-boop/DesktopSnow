#include "desktopsnow/physics/PhysicsWorld.hpp"
#include "desktopsnow/snow/SnowAccumulation.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace desktopsnow {

PhysicsWorld::PhysicsWorld(uint64_t seed) : rng_(seed) {}

void PhysicsWorld::Clear() {
    snowballs_.clear();
    snowmen_.clear();
    splash_.clear();
    embers_.clear();
    prevSurfacePos_.clear();
}

uint64_t PhysicsWorld::SpawnFireplace(Vec2 pos, float heatRadius, float scaleFactor, uint64_t forcedId) {
    Fireplace fp;
    fp.id = (forcedId != 0) ? forcedId : nextFireplaceId_++;
    if (fp.id >= nextFireplaceId_) nextFireplaceId_ = fp.id + 1;
    fp.pos = pos;
    fp.width = 64.0f * scaleFactor;
    fp.height = 56.0f * scaleFactor;
    fp.heatRadius = Clamp(heatRadius, 100.0f, 500.0f) * scaleFactor;
    fp.animPhase = rng_.Range(0.0f, kTwoPi);
    fireplaces_.push_back(fp);
    return fp.id;
}

bool PhysicsWorld::RemoveFireplace(uint64_t id) {
    for (size_t i = 0; i < fireplaces_.size(); ++i) {
        if (fireplaces_[i].id == id) {
            fireplaces_.erase(fireplaces_.begin() + static_cast<ptrdiff_t>(i));
            return true;
        }
    }
    return false;
}

void PhysicsWorld::ClearFireplaces() {
    fireplaces_.clear();
    embers_.clear();
}

Fireplace* PhysicsWorld::FindFireplace(uint64_t id) {
    for (auto& fp : fireplaces_) {
        if (fp.id == id) return &fp;
    }
    return nullptr;
}

const Fireplace* PhysicsWorld::FindFireplace(uint64_t id) const {
    for (const auto& fp : fireplaces_) {
        if (fp.id == id) return &fp;
    }
    return nullptr;
}

Fireplace* PhysicsWorld::HitTestFireplace(float x, float y, float scaleFactor) {
    float pad = 4.0f * scaleFactor;
    for (auto it = fireplaces_.rbegin(); it != fireplaces_.rend(); ++it) {
        float hw = it->width * 0.5f + pad;
        float hh = it->height * 0.5f + pad;
        if (x >= it->pos.x - hw && x <= it->pos.x + hw &&
            y >= it->pos.y - hh && y <= it->pos.y + hh) {
            return &(*it);
        }
    }
    return nullptr;
}

const Fireplace* PhysicsWorld::HitTestFireplace(float x, float y, float scaleFactor) const {
    float pad = 4.0f * scaleFactor;
    for (auto it = fireplaces_.rbegin(); it != fireplaces_.rend(); ++it) {
        float hw = it->width * 0.5f + pad;
        float hh = it->height * 0.5f + pad;
        if (x >= it->pos.x - hw && x <= it->pos.x + hw &&
            y >= it->pos.y - hh && y <= it->pos.y + hh) {
            return &(*it);
        }
    }
    return nullptr;
}

Fireplace* PhysicsWorld::HitTestFireplaceCloseButton(float x, float y, float scaleFactor) {
    for (auto it = fireplaces_.rbegin(); it != fireplaces_.rend(); ++it) {
        Vec2 c = it->CloseButtonCenter(scaleFactor);
        float r = it->CloseButtonRadius(scaleFactor) + 2.0f * scaleFactor;
        float dx = x - c.x;
        float dy = y - c.y;
        if (dx * dx + dy * dy <= r * r) {
            return &(*it);
        }
    }
    return nullptr;
}

const Fireplace* PhysicsWorld::HitTestFireplaceCloseButton(float x, float y, float scaleFactor) const {
    for (auto it = fireplaces_.rbegin(); it != fireplaces_.rend(); ++it) {
        Vec2 c = it->CloseButtonCenter(scaleFactor);
        float r = it->CloseButtonRadius(scaleFactor) + 2.0f * scaleFactor;
        float dx = x - c.x;
        float dy = y - c.y;
        if (dx * dx + dy * dy <= r * r) {
            return &(*it);
        }
    }
    return nullptr;
}

uint64_t PhysicsWorld::SpawnSnowball(Vec2 pos, float radius, Vec2 vel, float scaleFactor, uint64_t forcedId, uint32_t speckleSeed) {
    Snowball b;
    b.id = (forcedId != 0) ? forcedId : nextBallId_++;
    if (b.id >= nextBallId_) nextBallId_ = b.id + 1;
    b.pos = pos;
    b.prevPos = pos;
    b.vel = vel;
    b.radius = std::max(Snowball::kMinRadius * scaleFactor * 0.7f, radius);
    b.UpdateMass();
    b.speckleSeed = (speckleSeed != 0) ? speckleSeed : rng_.NextU32();
    snowballs_.push_back(b);
    return b.id;
}

bool PhysicsWorld::RemoveSnowball(uint64_t id) {
    for (size_t i = 0; i < snowballs_.size(); ++i) {
        if (snowballs_[i].id == id) {
            snowballs_.erase(snowballs_.begin() + static_cast<ptrdiff_t>(i));
            return true;
        }
    }
    return false;
}

Snowball* PhysicsWorld::FindSnowball(uint64_t id) {
    for (auto& b : snowballs_) {
        if (b.id == id) return &b;
    }
    return nullptr;
}

const Snowball* PhysicsWorld::FindSnowball(uint64_t id) const {
    for (const auto& b : snowballs_) {
        if (b.id == id) return &b;
    }
    return nullptr;
}

Snowball* PhysicsWorld::HitTestSnowball(float x, float y, float scaleFactor) {
    // Pick the snowball whose center is closest (normalized by radius+pad) so overlapping snowman balls feel razor-sharp.
    Snowball* best = nullptr;
    float bestScore = 1e9f;
    for (auto it = snowballs_.rbegin(); it != snowballs_.rend(); ++it) {
        float pad = (it->radius < 12.0f * scaleFactor ? 5.0f : 3.0f) * scaleFactor;
        float rHit = it->radius + pad;
        float dx = x - it->pos.x;
        float dy = y - it->pos.y;
        float distSq = dx * dx + dy * dy;
        if (distSq <= rHit * rHit) {
            float score = std::sqrt(distSq) / std::max(1.0f, rHit);
            if (score < bestScore) {
                bestScore = score;
                best = &(*it);
            }
        }
    }
    return best;
}

const Snowball* PhysicsWorld::HitTestSnowball(float x, float y, float scaleFactor) const {
    const Snowball* best = nullptr;
    float bestScore = 1e9f;
    for (auto it = snowballs_.rbegin(); it != snowballs_.rend(); ++it) {
        float pad = (it->radius < 12.0f * scaleFactor ? 5.0f : 3.0f) * scaleFactor;
        float rHit = it->radius + pad;
        float dx = x - it->pos.x;
        float dy = y - it->pos.y;
        float distSq = dx * dx + dy * dy;
        if (distSq <= rHit * rHit) {
            float score = std::sqrt(distSq) / std::max(1.0f, rHit);
            if (score < bestScore) {
                bestScore = score;
                best = &(*it);
            }
        }
    }
    return best;
}

void PhysicsWorld::SpawnBurst(Vec2 pos, float speed, int count, float radiusBase) {
    float norm = Clamp(speed / 350.0f, 0.35f, 2.2f);
    for (int i = 0; i < count; ++i) {
        SplashParticle sp;
        float ang = rng_.Range(0.0f, kTwoPi);
        float mag = rng_.Range(45.0f, 220.0f) * norm;
        sp.x = pos.x + std::cos(ang) * rng_.Range(0.0f, radiusBase * 1.4f);
        sp.y = pos.y + std::sin(ang) * rng_.Range(0.0f, radiusBase * 1.4f);
        sp.vx = std::cos(ang) * mag;
        sp.vy = std::sin(ang) * mag - rng_.Range(30.0f, 95.0f);
        sp.radius = rng_.Range(radiusBase * 0.55f, radiusBase * 1.45f);
        sp.life = 0.0f;
        sp.maxLife = rng_.Range(0.32f, 0.85f);
        sp.opacity = rng_.Range(0.65f, 0.96f);
        splash_.push_back(sp);
    }
    if (splash_.size() > 600) {
        splash_.erase(splash_.begin(), splash_.begin() + static_cast<ptrdiff_t>(splash_.size() - 600));
    }
}

void PhysicsWorld::TrackSurfaceDeltas(const std::vector<SurfaceSegment>& surfaces) {
    std::unordered_map<uint64_t, Vec2> current;
    current.reserve(surfaces.size());
    for (const auto& s : surfaces) {
        current[s.id] = {s.localLeft, s.localY};
    }

    for (auto& b : snowballs_) {
        if (b.grabbed || b.restingSurfaceId == 0) continue;
        auto curIt = current.find(b.restingSurfaceId);
        if (curIt == current.end()) {
            // Window closed / minimized — release ball so it falls naturally
            b.restingSurfaceId = 0;
            b.grounded = false;
            continue;
        }
        auto prevIt = prevSurfacePos_.find(b.restingSurfaceId);
        if (prevIt != prevSurfacePos_.end()) {
            Vec2 delta = curIt->second - prevIt->second;
            float deltaLen = delta.Length();
            if (deltaLen > 14.0f || delta.y > 10.0f) {
                // Rapid drag or downward pull knocks resting snowballs loose with partial inertia!
                b.restingSurfaceId = 0;
                b.grounded = false;
                b.snowmanId = 0;
                b.vel.x = Clamp(b.vel.x + delta.x * 4.5f, -320.0f, 320.0f);
                b.vel.y = Clamp(b.vel.y + delta.y * 2.2f, -140.0f, 220.0f);
                b.angularVel = -delta.x * 0.15f;
            } else if (deltaLen > 0.01f) {
                b.pos += delta;
                b.prevPos += delta;
            }
        }
    }

    for (auto& fp : fireplaces_) {
        if (fp.grabbed || fp.restingSurfaceId == 0) continue;
        auto curIt = current.find(fp.restingSurfaceId);
        if (curIt == current.end()) {
            fp.restingSurfaceId = 0;
            fp.grounded = false;
            continue;
        }
        auto prevIt = prevSurfacePos_.find(fp.restingSurfaceId);
        if (prevIt != prevSurfacePos_.end()) {
            Vec2 delta = curIt->second - prevIt->second;
            if (delta.LengthSq() > 0.01f) {
                fp.pos += delta;
            }
        }
    }

    prevSurfacePos_ = std::move(current);
}

void PhysicsWorld::EmitShatterClumps(
    Vec2 pos,
    Vec2 reboundNormal,
    float ballRadius,
    float impactSpeed,
    float volumeFraction,
    float scale,
    std::vector<ShatteredSnowClump>* outClumps) {

    if (!outClumps) return;
    float clampedFrac = Clamp(volumeFraction, 0.05f, 1.0f);
    float area = kPi * ballRadius * ballRadius * clampedFrac;
    if (area < 1.0f) return;

    // Clump count scales with snowball size (e.g., ~11 for r=10, ~28 for r=24, ~52 for r=45)
    int count = Clamp(static_cast<int>(std::sqrt(area) * 0.65f), 5, 64);
    float areaPerClump = area / static_cast<float>(count);
    float clumpRadiusBase = Clamp(std::sqrt(areaPerClump / kPi) * 0.58f, 2.2f * scale, 8.2f * scale);
    float depositBase = Clamp(1.1f + (areaPerClump / (18.0f * scale * scale)), 1.2f, 6.0f);

    float normSpd = Clamp(impactSpeed / (500.0f * scale), 0.45f, 1.85f);
    bool hasDir = (reboundNormal.LengthSq() > 0.01f);
    Vec2 dir = hasDir ? reboundNormal.Normalized() : Vec2{0.0f, -1.0f};
    float baseAng = std::atan2(dir.y, dir.x);

    for (int i = 0; i < count; ++i) {
        // Hemisphere bias along reboundNormal (or full 360 burst when no normal is given)
        float spread = hasDir ? rng_.Range(-1.25f, 1.25f) : rng_.Range(0.0f, kTwoPi);
        float ang = hasDir ? (baseAng + spread) : spread;
        float speed = rng_.Range(45.0f, 210.0f) * normSpd * scale;

        ShatteredSnowClump c;
        float spawnOff = rng_.Range(0.0f, ballRadius * 0.72f);
        c.x = pos.x + std::cos(ang) * spawnOff;
        c.y = pos.y + std::sin(ang) * spawnOff;
        c.vx = std::cos(ang) * speed;
        c.vy = std::sin(ang) * speed - rng_.Range(25.0f, 115.0f) * scale;
        c.radius = Clamp(clumpRadiusBase * rng_.Range(0.75f, 1.32f), 2.0f * scale, 8.8f * scale);
        c.depositMultiplier = Clamp(depositBase * rng_.Range(0.85f, 1.20f), 1.2f, 6.0f);
        outClumps->push_back(c);
    }
}

void PhysicsWorld::Step(
    float dt,
    const MonitorInfo& monitor,
    const Settings& settings,
    SnowAccumulation* accumulation,
    const std::vector<SurfaceSegment>& surfaces,
    const TransferPredicate& canTransferTo,
    std::vector<CrossMonitorBall>& outTransfers,
    std::vector<ShatteredSnowClump>* outClumps) {

    const float gravity = settings.physics.gravity * monitor.scaleFactor;

    // 1. Save previous state & integrate velocities/positions
    for (auto& b : snowballs_) {
        b.prevPos = b.pos;
        b.prevAngle = b.angle;
        b.restitution = settings.physics.restitution;

        if (b.grabbed) {
            b.grounded = false;
            continue;
        }

        // Gravity & linear air drag
        b.vel.y += gravity * dt;
        float dragFactor = std::max(0.0f, 1.0f - kAirDrag * dt);
        b.vel.x *= dragFactor;
        b.vel.y *= dragFactor;

        b.pos += b.vel * dt;
        b.angle += b.angularVel * dt;
        b.angularVel *= std::max(0.0f, 1.0f - 0.35f * dt);

        b.grounded = false;
    }

    std::vector<uint64_t> toRemove;

    // 2. Surface collisions, rolling resistance, snow carving & cross-monitor transfer
    ResolveSurfaceCollisions(dt, monitor, settings, accumulation, surfaces, canTransferTo, outTransfers, outClumps, toRemove);

    // 3. Snowball-snowball collisions & stacking stability (2 solver iterations for rock-solid stacks)
    for (int iter = 0; iter < 2; ++iter) {
        ResolveBallCollisions(settings, monitor.scaleFactor, outClumps, toRemove);
    }

    // 4. Remove shattered or transferred snowballs
    if (!toRemove.empty()) {
        std::sort(toRemove.begin(), toRemove.end());
        toRemove.erase(std::unique(toRemove.begin(), toRemove.end()), toRemove.end());
        for (uint64_t id : toRemove) {
            RemoveSnowball(id);
        }
    }

    // 5. Detect & update snowmen (stability + optional decorations)
    UpdateSnowmen(dt, settings.physics);

    // 6. Update fireplaces (gravity settling, melting snow & snowballs, embers/steam)
    UpdateFireplaces(dt, monitor, settings, accumulation, surfaces);

    // 7. Update spray/splash particles
    UpdateSplash(dt, gravity);
}

void PhysicsWorld::ResolveSurfaceCollisions(
    float dt,
    const MonitorInfo& monitor,
    const Settings& settings,
    SnowAccumulation* accumulation,
    const std::vector<SurfaceSegment>& surfaces,
    const TransferPredicate& canTransferTo,
    std::vector<CrossMonitorBall>& outTransfers,
    std::vector<ShatteredSnowClump>* outClumps,
    std::vector<uint64_t>& toRemove) {

    const float monW = static_cast<float>(monitor.Width());
    const float scale = monitor.scaleFactor;
    const float breakThreshold = settings.physics.breakThreshold * scale;

    auto effectiveImpact = [&](const Snowball& ball, float normalSpeed) -> float {
        float massScale = Clamp(0.85f + 0.15f * (ball.radius / (18.0f * scale)), 0.8f, 1.35f);
        return normalSpeed * massScale;
    };

    for (auto& b : snowballs_) {
        if (b.grabbed) continue;

        bool shattered = false;
        // Track if ball is resting on a valid surface
        uint64_t landedSurfaceId = 0;
        bool landed = false;

        for (const auto& seg : surfaces) {
            // Check horizontal coverage across unoccluded intervals (tight 25% overhang so balls roll off corners naturally)
            bool withinInterval = false;
            for (const auto& iv : seg.visibleIntervals) {
                if (b.pos.x + b.radius * 0.25f >= iv.left && b.pos.x - b.radius * 0.25f <= iv.right) {
                    withinInterval = true;
                    break;
                }
            }
            if (withinInterval) {
                // Surface visual height: realistic top-layer nesting (never sink deep underground on tall drifts!)
                float snowDepth = 0.0f;
                if (accumulation) {
                    if (const auto* strip = accumulation->FindStrip(seg.id)) {
                        snowDepth = strip->SampleHeight(b.pos.x);
                    }
                }
                float sink = std::min(snowDepth * 0.30f, std::min(b.radius * 0.35f, 10.0f * scale));
                float surfaceY = seg.localY - snowDepth + sink;

                // Floor/taskbar (id=0) always blocks from below so no snowball ever hangs over the taskbar!
                float penetration = (b.pos.y + b.radius) - surfaceY;
                bool isFloor = (seg.id == 0);
                bool wasAboveOrNear = isFloor || ((b.prevPos.y + b.radius) <= surfaceY + std::max(18.0f, b.radius * 0.9f));
                if (penetration >= 0.0f && wasAboveOrNear && (isFloor || b.vel.y >= -20.0f)) {
                    float impactSpeed = std::abs(b.vel.y);
                    float effImpact = effectiveImpact(b, impactSpeed);
                    b.pos.y = surfaceY - b.radius;

                    // Impact handling
                    if (impactSpeed > 135.0f * scale) {
                        if (accumulation) {
                            accumulation->DisplaceImpact(b.pos.x, seg.localY, b.radius * 1.15f, impactSpeed, splash_, rng_);
                        }
                        SpawnBurst(Vec2{b.pos.x, surfaceY}, impactSpeed, Clamp(static_cast<int>(impactSpeed / 85.0f), 3, 14), 2.8f * scale);

                        // High-speed snow shattering / mass loss
                        if (effImpact >= breakThreshold) {
                            SpawnBurst(b.pos, impactSpeed, 22, 3.4f * scale);
                            EmitShatterClumps(Vec2{b.pos.x, surfaceY - 2.0f}, Vec2{0.0f, -1.0f},
                                b.radius, impactSpeed, 1.0f, scale, outClumps);
                            toRemove.push_back(b.id);
                            landed = false;
                            shattered = true;
                            break;
                        } else if (effImpact >= breakThreshold * 0.65f) {
                            EmitShatterClumps(Vec2{b.pos.x, surfaceY - 2.0f}, Vec2{0.0f, -1.0f},
                                b.radius, impactSpeed, 0.22f, scale, outClumps);
                            b.RemoveVolume(kPi * b.radius * b.radius * 0.22f);
                            if (b.radius < Snowball::kMinRadius * scale * 0.85f) {
                                SpawnBurst(b.pos, impactSpeed, 14, 2.8f * scale);
                                EmitShatterClumps(Vec2{b.pos.x, surfaceY - 2.0f}, Vec2{0.0f, -1.0f},
                                    b.radius, impactSpeed, 1.0f, scale, outClumps);
                                toRemove.push_back(b.id);
                                shattered = true;
                                break;
                            }
                        }

                        // Damped bounce (snow absorbs extra energy when thick)
                        float snowDamp = Clamp(1.0f - snowDepth * 0.015f, 0.35f, 1.0f);
                        b.vel.y = -impactSpeed * b.restitution * snowDamp;
                        b.vel.x *= 0.86f;
                        b.angularVel = b.vel.x / std::max(1.0f, b.radius);
                    } else {
                        b.vel.y = 0.0f;
                        b.grounded = true;
                        landed = true;
                        landedSurfaceId = seg.id;

                        // Ground friction & rolling resistance
                        float decel = (b.rollingResistance * 140.0f + snowDepth * 4.5f) * scale * dt;
                        if (std::abs(b.vel.x) <= decel) {
                            b.vel.x = 0.0f;
                            b.angularVel = 0.0f;
                        } else {
                            b.vel.x -= (b.vel.x > 0.0f ? decel : -decel);
                            b.angularVel = b.vel.x / std::max(1.0f, b.radius);
                        }

                        // Gradually grow snowball when rolling across accumulated snow (thin top ribbon!)
                        if (accumulation && std::abs(b.vel.x) > 8.0f * scale && snowDepth > 1.5f) {
                            float dx = std::abs(b.pos.x - b.prevPos.x);
                            float carved = accumulation->RollCarveSnow(
                                b.pos.x, b.pos.y + b.radius, b.radius,
                                dx, settings.physics.collectionSensitivity, seg.id);
                            if (carved > 0.01f) {
                                b.AddVolume(carved * 1.0f * settings.physics.collectionSensitivity, scale);
                            }
                        }
                    }
                    continue;
                }
            }

            // Left, right, and bottom walls of normal windowed applications
            if (seg.kind == SurfaceKind::WindowTop && seg.windowWidth > 40.0f && seg.windowHeight > 24.0f) {
                float wl = seg.windowLeft;
                float wr = seg.windowLeft + seg.windowWidth;
                float wt = seg.windowTop;
                float wb = seg.windowTop + seg.windowHeight;

                // Only collide with side/bottom walls (avoid snagging top corners while rolling onto/off a window)
                if (b.pos.y > wt + b.radius * 0.35f) {
                    float closestX = Clamp(b.pos.x, wl, wr);
                    float closestY = Clamp(b.pos.y, wt, wb);
                    float dx = b.pos.x - closestX;
                    float dy = b.pos.y - closestY;
                    float distSq = dx * dx + dy * dy;

                    if (distSq < b.radius * b.radius) {
                        Vec2 n{};
                        float pen = 0.0f;
                        if (distSq > 1e-4f) {
                            float dist = std::sqrt(distSq);
                            n = {dx / dist, dy / dist};
                            pen = b.radius - dist;
                        } else {
                            // Ball center penetrated inside window rect: push to nearest side/bottom edge
                            float dL = std::abs(b.pos.x - wl);
                            float dR = std::abs(wr - b.pos.x);
                            float dB = std::abs(wb - b.pos.y);
                            if (dL <= dR && dL <= dB) {
                                n = {-1.0f, 0.0f};
                                pen = dL + b.radius;
                            } else if (dR <= dB) {
                                n = {1.0f, 0.0f};
                                pen = dR + b.radius;
                            } else {
                                n = {0.0f, 1.0f};
                                pen = dB + b.radius;
                            }
                        }

                        // Skip upward top-edge normal here (already handled by top surface collision)
                        if (n.y < -0.7f) continue;

                        b.pos += n * pen;
                        float vn = Vec2::Dot(b.vel, n);
                        if (vn < 0.0f) {
                            float impactSpeed = -vn;
                            float effImpact = effectiveImpact(b, impactSpeed);
                            if (effImpact >= breakThreshold) {
                                SpawnBurst(b.pos, impactSpeed, 22, 3.4f * scale);
                                EmitShatterClumps(b.pos - n * (b.radius * 0.4f), n,
                                    b.radius, impactSpeed, 1.0f, scale, outClumps);
                                toRemove.push_back(b.id);
                                shattered = true;
                                break;
                            } else if (effImpact >= breakThreshold * 0.65f) {
                                EmitShatterClumps(b.pos - n * (b.radius * 0.4f), n,
                                    b.radius, impactSpeed, 0.22f, scale, outClumps);
                                b.RemoveVolume(kPi * b.radius * b.radius * 0.22f);
                                SpawnBurst(b.pos - n * b.radius, impactSpeed, 10, 2.6f * scale);
                                if (b.radius < Snowball::kMinRadius * scale * 0.85f) {
                                    EmitShatterClumps(b.pos, n, b.radius, impactSpeed, 1.0f, scale, outClumps);
                                    toRemove.push_back(b.id);
                                    shattered = true;
                                    break;
                                }
                            } else if (impactSpeed > 140.0f * scale) {
                                SpawnBurst(b.pos - n * b.radius, impactSpeed, 6, 2.4f * scale);
                            }

                            b.vel -= n * ((1.0f + b.restitution) * vn);
                            b.vel *= 0.90f;
                            b.angularVel = b.vel.x / std::max(1.0f, b.radius);
                        }
                    }
                }
            }
        }

        if (shattered) continue;

        if (landed) {
            b.restingSurfaceId = landedSurfaceId;
        } else if (!b.grounded && b.vel.y > 10.0f) {
            b.restingSurfaceId = 0;
        }

        // Left / right monitor boundaries (bounce, shatter, or cross-monitor transfer)
        if (b.pos.x - b.radius < 0.0f && b.radius < monW * 0.48f) {
            float probeGlobalX = static_cast<float>(monitor.bounds.left) - 4.0f;
            float probeGlobalY = static_cast<float>(monitor.bounds.top) + b.pos.y;
            bool openLeft = canTransferTo && canTransferTo(probeGlobalX, probeGlobalY);
            if (openLeft) {
                if (b.pos.x < -1.0f && b.vel.x <= 5.0f) {
                    CrossMonitorBall tr;
                    tr.globalX = static_cast<float>(monitor.bounds.left) + b.pos.x;
                    tr.globalY = probeGlobalY;
                    tr.vx = b.vel.x;
                    tr.vy = b.vel.y;
                    tr.radius = b.radius;
                    tr.angle = b.angle;
                    tr.angularVel = b.angularVel;
                    tr.speckleSeed = b.speckleSeed;
                    outTransfers.push_back(tr);
                    toRemove.push_back(b.id);
                }
            } else {
                b.pos.x = b.radius;
                float spd = std::abs(b.vel.x);
                float effImpact = effectiveImpact(b, spd);
                if (effImpact >= breakThreshold) {
                    SpawnBurst(Vec2{2.0f, b.pos.y}, spd, 22, 3.4f * scale);
                    EmitShatterClumps(Vec2{b.radius * 0.6f, b.pos.y}, Vec2{1.0f, -0.35f},
                        b.radius, spd, 1.0f, scale, outClumps);
                    toRemove.push_back(b.id);
                    continue;
                } else if (effImpact >= breakThreshold * 0.65f) {
                    EmitShatterClumps(Vec2{b.radius * 0.6f, b.pos.y}, Vec2{1.0f, -0.35f},
                        b.radius, spd, 0.22f, scale, outClumps);
                    b.RemoveVolume(kPi * b.radius * b.radius * 0.22f);
                    SpawnBurst(Vec2{2.0f, b.pos.y}, spd, 10, 2.6f * scale);
                    if (b.radius < Snowball::kMinRadius * scale * 0.85f) {
                        EmitShatterClumps(Vec2{b.radius * 0.6f, b.pos.y}, Vec2{1.0f, -0.35f},
                            b.radius, spd, 1.0f, scale, outClumps);
                        toRemove.push_back(b.id);
                        continue;
                    }
                } else if (spd > 150.0f * scale) {
                    SpawnBurst(Vec2{2.0f, b.pos.y}, spd, 6, 2.5f * scale);
                }
                b.vel.x = spd * b.restitution;
                b.angularVel = b.vel.x / std::max(1.0f, b.radius);
            }
        } else if (b.pos.x + b.radius > monW && b.radius < monW * 0.48f) {
            float probeGlobalX = static_cast<float>(monitor.bounds.right) + 4.0f;
            float probeGlobalY = static_cast<float>(monitor.bounds.top) + b.pos.y;
            bool openRight = canTransferTo && canTransferTo(probeGlobalX, probeGlobalY);
            if (openRight) {
                if (b.pos.x > monW + 1.0f && b.vel.x >= -5.0f) {
                    CrossMonitorBall tr;
                    tr.globalX = static_cast<float>(monitor.bounds.left) + b.pos.x;
                    tr.globalY = probeGlobalY;
                    tr.vx = b.vel.x;
                    tr.vy = b.vel.y;
                    tr.radius = b.radius;
                    tr.angle = b.angle;
                    tr.angularVel = b.angularVel;
                    tr.speckleSeed = b.speckleSeed;
                    outTransfers.push_back(tr);
                    toRemove.push_back(b.id);
                }
            } else {
                b.pos.x = monW - b.radius;
                float spd = std::abs(b.vel.x);
                float effImpact = effectiveImpact(b, spd);
                if (effImpact >= breakThreshold) {
                    SpawnBurst(Vec2{monW - 2.0f, b.pos.y}, spd, 22, 3.4f * scale);
                    EmitShatterClumps(Vec2{monW - b.radius * 0.6f, b.pos.y}, Vec2{-1.0f, -0.35f},
                        b.radius, spd, 1.0f, scale, outClumps);
                    toRemove.push_back(b.id);
                    continue;
                } else if (effImpact >= breakThreshold * 0.65f) {
                    EmitShatterClumps(Vec2{monW - b.radius * 0.6f, b.pos.y}, Vec2{-1.0f, -0.35f},
                        b.radius, spd, 0.22f, scale, outClumps);
                    b.RemoveVolume(kPi * b.radius * b.radius * 0.22f);
                    SpawnBurst(Vec2{monW - 2.0f, b.pos.y}, spd, 10, 2.6f * scale);
                    if (b.radius < Snowball::kMinRadius * scale * 0.85f) {
                        EmitShatterClumps(Vec2{monW - b.radius * 0.6f, b.pos.y}, Vec2{-1.0f, -0.35f},
                            b.radius, spd, 1.0f, scale, outClumps);
                        toRemove.push_back(b.id);
                        continue;
                    }
                } else if (spd > 150.0f * scale) {
                    SpawnBurst(Vec2{monW - 2.0f, b.pos.y}, spd, 6, 2.5f * scale);
                }
                b.vel.x = -spd * b.restitution;
                b.angularVel = b.vel.x / std::max(1.0f, b.radius);
            }
        }
    }
}

void PhysicsWorld::ResolveBallCollisions(
    const Settings& settings,
    float scaleFactor,
    std::vector<ShatteredSnowClump>* outClumps,
    std::vector<uint64_t>& toRemove) {
    if (snowballs_.size() < 2) return;

    grid_.Clear();
    float maxBallRadius = 16.0f;
    for (uint32_t i = 0; i < static_cast<uint32_t>(snowballs_.size()); ++i) {
        const auto& b = snowballs_[i];
        if (b.radius > maxBallRadius) maxBallRadius = b.radius;
        grid_.Insert(i, b.pos.x, b.pos.y, b.radius);
    }

    const float breakThreshold = settings.physics.breakThreshold;

    for (uint32_t i = 0; i < static_cast<uint32_t>(snowballs_.size()); ++i) {
        Snowball& a = snowballs_[i];
        grid_.QueryRadius(a.pos.x, a.pos.y, a.radius + maxBallRadius, queryBuf_);

        for (uint32_t j : queryBuf_) {
            if (j <= i) continue;
            Snowball& b = snowballs_[j];

            if (a.grabbed && b.grabbed) continue;

            Vec2 delta = b.pos - a.pos;
            float distSq = delta.LengthSq();
            float minDist = a.radius + b.radius;

            if (distSq >= minDist * minDist) continue;

            float dist = std::sqrt(distSq);
            Vec2 normal = (dist > 1e-4f) ? (delta / dist) : Vec2{0.0f, -1.0f};

            // Determine upper/lower pair for snowman stacking behavior
            Snowball* lower = &a;
            Snowball* upper = &b;
            if (b.pos.y > a.pos.y) {
                lower = &b;
                upper = &a;
            }
            bool verticalStack = std::abs(upper->pos.x - lower->pos.x) < lower->radius * 0.95f &&
                                 (lower->pos.y - upper->pos.y) > (minDist * 0.55f);

            Vec2 relVel = b.vel - a.vel;
            float relSpeed = relVel.Length();

            // Allow a gentle snow-packing overlap (8% of smaller radius) when well-balanced
            float maxOffset = lower->radius * 0.50f * Clamp(lower->radius / std::max(upper->radius, 1.0f), 0.35f, 1.15f);
            bool wellBalanced = verticalStack &&
                                std::abs(upper->pos.x - lower->pos.x) < maxOffset &&
                                relSpeed < 105.0f &&
                                !upper->grabbed && !lower->grabbed;

            float allowedNest = wellBalanced ? std::min(a.radius, b.radius) * 0.08f : 0.0f;
            float overlap = (minDist - allowedNest) - dist;

            // Positional correction
            // For well-balanced packed-snow contacts, support along the vertical axis
            // so a 1-2px alignment offset doesn't wedge the upper ball sideways over time.
            Vec2 resolveNormal = wellBalanced
                ? Vec2{0.0f, (upper == &b) ? -1.0f : 1.0f}
                : normal;

            if (overlap > 0.0f) {
                float invMa = a.grabbed ? 0.0f : (1.0f / a.mass);
                float invMb = b.grabbed ? 0.0f : (1.0f / b.mass);
                if (wellBalanced) {
                    // Base ball rests on the surface; let the upper ball settle on top cleanly.
                    if (lower == &a && lower->grounded) invMa = 0.0f;
                    if (lower == &b && lower->grounded) invMb = 0.0f;
                }
                float invSum = invMa + invMb;
                if (invSum > 1e-6f) {
                    Vec2 corr = resolveNormal * (overlap * (wellBalanced ? 0.95f : 0.8f) / invSum);
                    a.pos -= corr * invMa;
                    b.pos += corr * invMb;
                }
            }

            // Record which ball was moving faster BEFORE impulse transfers momentum
            bool aWasFaster = (a.vel.LengthSq() >= b.vel.LengthSq());

            // Impulse resolution (run before shattering so momentum always transfers to target/snowman)
            float resolveVelAlongNormal = Vec2::Dot(relVel, resolveNormal);
            if (resolveVelAlongNormal < 0.0f) {
                float invMa = a.grabbed ? 0.0f : (1.0f / a.mass);
                float invMb = b.grabbed ? 0.0f : (1.0f / b.mass);
                if (wellBalanced) {
                    if (lower == &a && lower->grounded) invMa = 0.0f;
                    if (lower == &b && lower->grounded) invMb = 0.0f;
                }
                float invSum = invMa + invMb;
                if (invSum > 1e-6f) {
                    float e = wellBalanced ? 0.0f : std::min(a.restitution, b.restitution);
                    float impulseMag = -(1.0f + e) * resolveVelAlongNormal / invSum;
                    Vec2 impulse = resolveNormal * impulseMag;
                    a.vel -= impulse * invMa;
                    b.vel += impulse * invMb;

                    // Tangential friction + spin transfer
                    Vec2 tangent{-resolveNormal.y, resolveNormal.x};
                    float vt = Vec2::Dot(relVel, tangent);
                    float jt = -vt / invSum * (wellBalanced ? 0.85f : 0.45f);
                    float maxJt = impulseMag * (wellBalanced ? 0.98f : 0.55f);
                    jt = Clamp(jt, -maxJt, maxJt);
                    Vec2 frictionImpulse = tangent * jt;
                    a.vel -= frictionImpulse * invMa;
                    b.vel += frictionImpulse * invMb;

                    if (!a.grabbed) a.angularVel -= jt / std::max(4.0f, a.mass * a.radius);
                    if (!b.grabbed) b.angularVel += jt / std::max(4.0f, b.mass * b.radius);
                }
            }

            // High-speed impact knocks snowmen apart, chips snow, or shatters the projectile
            if (relSpeed >= breakThreshold * 0.72f) {
                Vec2 contact = a.pos + normal * a.radius;
                SpawnBurst(contact, relSpeed, Clamp(static_cast<int>(relSpeed / 80.0f), 6, 26), 3.4f);
                a.snowmanId = 0;
                b.snowmanId = 0;
                Snowball& fast = aWasFaster ? a : b;
                if (relSpeed >= breakThreshold) {
                    if (!fast.grabbed) {
                        SpawnBurst(fast.pos, relSpeed, 20, 3.4f * scaleFactor);
                        EmitShatterClumps(fast.pos, Vec2{}, fast.radius, relSpeed, 1.0f, scaleFactor, outClumps);
                        toRemove.push_back(fast.id);
                    }
                } else if (!fast.grabbed) {
                    EmitShatterClumps(fast.pos, Vec2{}, fast.radius, relSpeed, 0.18f, scaleFactor, outClumps);
                    fast.RemoveVolume(kPi * fast.radius * fast.radius * 0.18f);
                    if (fast.radius < Snowball::kMinRadius * 0.85f) {
                        EmitShatterClumps(fast.pos, Vec2{}, fast.radius, relSpeed, 1.0f, scaleFactor, outClumps);
                        toRemove.push_back(fast.id);
                    }
                }
            }

            // Stabilize balanced stacked snowballs via packed-snow adhesion/friction
            if (wellBalanced) {
                upper->grounded = true;
                upper->restingSurfaceId = lower->restingSurfaceId;
                float relX = upper->vel.x - lower->vel.x;
                upper->vel.x -= relX * 0.75f;
                upper->vel.y = Lerp(upper->vel.y, lower->vel.y, 0.85f);
                upper->angularVel *= 0.5f;
                if (std::abs(upper->vel.x - lower->vel.x) < 12.0f) {
                    upper->vel.x = lower->vel.x;
                }
                if (std::abs(upper->vel.y - lower->vel.y) < 12.0f) {
                    upper->vel.y = lower->vel.y;
                }
            }
        }
    }
}

void PhysicsWorld::UpdateSnowmen(float dt, const PhysicsSettings& physics) {
    // Remember existing snowmen by base ball id so decorations/scarf colors stay stable
    std::unordered_map<uint64_t, Snowman> prevByBase;
    for (const auto& sm : snowmen_) {
        if (!sm.ballIds.empty()) {
            prevByBase[sm.ballIds[0]] = sm;
        }
    }

    for (auto& b : snowballs_) b.snowmanId = 0;

    std::vector<Snowman> nextMen;

    // Helper: check if ball upper sits stably on ball lower
    auto isStackedOn = [&](const Snowball& lower, const Snowball& upper) -> bool {
        if (lower.id == upper.id || upper.grabbed || lower.grabbed) return false;
        if (upper.pos.y >= lower.pos.y) return false;
        float dist = (upper.pos - lower.pos).Length();
        float touchDist = lower.radius + upper.radius;
        if (dist > touchDist * 1.12f) return false;
        float maxOff = lower.radius * 0.58f;
        if (std::abs(upper.pos.x - lower.pos.x) > maxOff) return false;
        if ((upper.vel - lower.vel).Length() > 75.0f) return false;
        // Prefer smaller-on-larger (allow slight tolerance)
        return upper.radius <= lower.radius * 1.05f;
    };

    for (const auto& base : snowballs_) {
        if (!base.grounded || base.grabbed || base.radius < 14.0f) continue;

        // Ensure base isn't itself stacked on another ball
        bool sitsOnBall = false;
        for (const auto& other : snowballs_) {
            if (isStackedOn(other, base)) { sitsOnBall = true; break; }
        }
        if (sitsOnBall) continue;

        // Find middle ball
        const Snowball* mid = nullptr;
        for (const auto& cand : snowballs_) {
            if (isStackedOn(base, cand)) {
                mid = &cand;
                break;
            }
        }
        if (!mid) continue;

        // Optional head ball
        const Snowball* head = nullptr;
        for (const auto& cand : snowballs_) {
            if (cand.id != base.id && isStackedOn(*mid, cand)) {
                head = &cand;
                break;
            }
        }

        Snowman sm;
        auto prevIt = prevByBase.find(base.id);
        if (prevIt != prevByBase.end()) {
            sm.id = prevIt->second.id;
            sm.stableTimer = prevIt->second.stableTimer + dt;
            sm.hatTilt = prevIt->second.hatTilt;
            sm.scarfColorIndex = prevIt->second.scarfColorIndex;
        } else {
            sm.id = nextSnowmanId_++;
            sm.stableTimer = 0.0f;
            sm.hatTilt = rng_.Range(-0.14f, 0.14f);
            sm.scarfColorIndex = rng_.RangeInt(0, 3);
        }

        sm.ballIds.push_back(base.id);
        sm.ballIds.push_back(mid->id);
        if (head) sm.ballIds.push_back(head->id);
        sm.decorated = physics.snowmanDecorations && head != nullptr && sm.stableTimer >= 0.25f;

        if (auto* bm = FindSnowball(base.id)) bm->snowmanId = sm.id;
        if (auto* mm = FindSnowball(mid->id)) mm->snowmanId = sm.id;
        if (head) {
            if (auto* hm = FindSnowball(head->id)) hm->snowmanId = sm.id;
        }

        nextMen.push_back(std::move(sm));
    }

    snowmen_ = std::move(nextMen);
}

void PhysicsWorld::UpdateFireplaces(
    float dt,
    const MonitorInfo& monitor,
    const Settings& settings,
    SnowAccumulation* accumulation,
    const std::vector<SurfaceSegment>& surfaces) {

    const float scale = monitor.scaleFactor;
    const float gravity = settings.physics.gravity * scale;
    const float monW = static_cast<float>(monitor.Width());
    const float meltSpeed = settings.accumulation.fireplaceMeltSpeed;

    for (auto& fp : fireplaces_) {
        fp.animPhase += dt * 7.5f;
        fp.heatRadius = settings.accumulation.fireplaceHeatRadius * scale;

        if (!fp.grabbed) {
            fp.vel.y += gravity * dt;
            fp.pos.y += fp.vel.y * dt;
            fp.pos.x = Clamp(fp.pos.x, fp.width * 0.5f, std::max(fp.width * 0.5f, monW - fp.width * 0.5f));
            fp.grounded = false;

            float bottomY = fp.pos.y + fp.height * 0.5f;
            for (const auto& seg : surfaces) {
                bool within = false;
                for (const auto& iv : seg.visibleIntervals) {
                    if (fp.pos.x + fp.width * 0.25f >= iv.left && fp.pos.x - fp.width * 0.25f <= iv.right) {
                        within = true;
                        break;
                    }
                }
                if (!within) continue;
                bool isFloor = (seg.id == 0);
                if (bottomY >= seg.localY && (isFloor || (bottomY - fp.vel.y * dt) <= seg.localY + 20.0f)) {
                    fp.pos.y = seg.localY - fp.height * 0.5f;
                    fp.vel.y = 0.0f;
                    fp.grounded = true;
                    fp.restingSurfaceId = seg.id;
                    break;
                }
            }
        }

        // Melt accumulated snow inside heat radius
        if (accumulation && settings.accumulation.enabled) {
            accumulation->MeltInRadius(fp.pos.x, fp.pos.y, fp.heatRadius, 22.0f * meltSpeed * scale, dt);
        }

        // Shrink & melt snowballs inside heat radius
        const float rSq = fp.heatRadius * fp.heatRadius;
        for (size_t i = 0; i < snowballs_.size();) {
            Snowball& b = snowballs_[i];
            if (b.grabbed) { ++i; continue; }
            float dx = b.pos.x - fp.pos.x;
            float dy = b.pos.y - fp.pos.y;
            float dSq = dx * dx + dy * dy;
            if (dSq < rSq) {
                float norm = 1.0f - (dSq / rSq);
                float areaMelt = (280.0f + b.radius * 18.0f) * meltSpeed * (norm * 0.85f + 0.15f) * scale * scale * dt;
                b.RemoveVolume(areaMelt);

                if (rng_.NextFloat01() < 0.22f && embers_.size() < 160) {
                    EmberParticle st;
                    st.x = b.pos.x + rng_.Range(-b.radius * 0.5f, b.radius * 0.5f);
                    st.y = b.pos.y - b.radius * 0.4f;
                    st.vx = rng_.Range(-14.0f, 14.0f) * scale;
                    st.vy = rng_.Range(-48.0f, -20.0f) * scale;
                    st.radius = rng_.Range(2.2f, 4.8f) * scale;
                    st.life = 0.0f;
                    st.maxLife = rng_.Range(0.45f, 0.95f);
                    st.isSteam = true;
                    embers_.push_back(st);
                }

                if (b.radius < Snowball::kMinRadius * scale * 0.65f) {
                    snowballs_.erase(snowballs_.begin() + static_cast<ptrdiff_t>(i));
                    continue;
                }
            }
            ++i;
        }

        // Rising warm embers from the fireplace flames
        fp.emberAccum += dt * 11.0f;
        while (fp.emberAccum >= 1.0f) {
            fp.emberAccum -= 1.0f;
            if (embers_.size() >= 160) break;
            EmberParticle em;
            em.x = fp.pos.x + rng_.Range(-fp.width * 0.22f, fp.width * 0.22f);
            em.y = fp.pos.y + fp.height * 0.04f;
            em.vx = rng_.Range(-22.0f, 22.0f) * scale;
            em.vy = rng_.Range(-75.0f, -32.0f) * scale;
            em.radius = rng_.Range(1.2f, 2.6f) * scale;
            em.life = 0.0f;
            em.maxLife = rng_.Range(0.45f, 1.05f);
            em.isSteam = false;
            embers_.push_back(em);
        }
    }

    // Update embers & steam wisps
    size_t i = 0;
    while (i < embers_.size()) {
        EmberParticle& em = embers_[i];
        em.life += dt;
        if (em.life >= em.maxLife) {
            embers_[i] = embers_.back();
            embers_.pop_back();
            continue;
        }
        em.x += em.vx * dt;
        em.y += em.vy * dt;
        em.vx += rng_.Range(-25.0f, 25.0f) * dt;
        if (em.isSteam) {
            em.radius += dt * 3.5f * scale;
        }
        ++i;
    }
}

void PhysicsWorld::UpdateSplash(float dt, float gravity) {
    size_t i = 0;
    while (i < splash_.size()) {
        SplashParticle& sp = splash_[i];
        sp.life += dt;
        if (sp.life >= sp.maxLife) {
            splash_[i] = splash_.back();
            splash_.pop_back();
            continue;
        }
        sp.vy += gravity * 0.65f * dt;
        sp.x += sp.vx * dt;
        sp.y += sp.vy * dt;
        ++i;
    }
}

std::vector<Vec2> PhysicsWorld::PredictTrajectory(
    Vec2 startPos,
    Vec2 launchVel,
    const PhysicsSettings& physics,
    int numPoints,
    float dtStep) {

    std::vector<Vec2> pts;
    pts.reserve(static_cast<size_t>(std::max(0, numPoints)));

    Vec2 p = startPos;
    Vec2 v = launchVel;
    const int subSteps = 3;
    const float subDt = dtStep / static_cast<float>(subSteps);

    for (int i = 0; i < numPoints; ++i) {
        for (int s = 0; s < subSteps; ++s) {
            v.y += physics.gravity * subDt;
            float dragFactor = std::max(0.0f, 1.0f - kAirDrag * subDt);
            v.x *= dragFactor;
            v.y *= dragFactor;
            p += v * subDt;
        }
        pts.push_back(p);
    }
    return pts;
}

void PhysicsWorld::ExportState(std::vector<SavedSnowball>& outBalls, std::vector<SavedSnowman>& outMen, std::vector<SavedFireplace>& outFireplaces) const {
    outBalls.clear();
    outBalls.reserve(snowballs_.size());
    for (const auto& b : snowballs_) {
        SavedSnowball sb;
        sb.id = b.id;
        sb.localX = b.pos.x;
        sb.localY = b.pos.y;
        sb.radius = b.radius;
        sb.angle = b.angle;
        sb.speckleSeed = b.speckleSeed;
        outBalls.push_back(sb);
    }

    outMen.clear();
    outMen.reserve(snowmen_.size());
    for (const auto& sm : snowmen_) {
        SavedSnowman ssm;
        ssm.ballIds = sm.ballIds;
        ssm.decorated = sm.decorated;
        ssm.hatTilt = sm.hatTilt;
        ssm.scarfColorIndex = sm.scarfColorIndex;
        outMen.push_back(std::move(ssm));
    }

    outFireplaces.clear();
    outFireplaces.reserve(fireplaces_.size());
    for (const auto& fp : fireplaces_) {
        SavedFireplace sfp;
        sfp.id = fp.id;
        sfp.localX = fp.pos.x;
        sfp.localY = fp.pos.y;
        sfp.heatRadius = fp.heatRadius;
        outFireplaces.push_back(sfp);
    }
}

void PhysicsWorld::ImportState(const std::vector<SavedSnowball>& balls, const std::vector<SavedSnowman>& men, const std::vector<SavedFireplace>& fireplaces, float scaleFactor) {
    Clear();
    ClearFireplaces();
    for (const auto& sb : balls) {
        SpawnSnowball(Vec2{sb.localX, sb.localY}, sb.radius, Vec2{}, scaleFactor, sb.id, sb.speckleSeed);
        if (auto* b = FindSnowball(sb.id)) {
            b->angle = sb.angle;
            b->prevAngle = sb.angle;
        }
    }
    for (const auto& ssm : men) {
        Snowman sm;
        sm.id = nextSnowmanId_++;
        sm.ballIds = ssm.ballIds;
        sm.stableTimer = 1.0f;
        sm.decorated = ssm.decorated;
        sm.hatTilt = ssm.hatTilt;
        sm.scarfColorIndex = ssm.scarfColorIndex;
        snowmen_.push_back(std::move(sm));
    }
    for (const auto& sfp : fireplaces) {
        SpawnFireplace(Vec2{sfp.localX, sfp.localY}, sfp.heatRadius, scaleFactor, sfp.id);
    }
}

} // namespace desktopsnow
