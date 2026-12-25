#include "desktopsnow/core/Math.hpp"
#include "desktopsnow/core/Types.hpp"
#include "desktopsnow/input/InputController.hpp"
#include "desktopsnow/physics/PhysicsWorld.hpp"
#include "desktopsnow/settings/Settings.hpp"
#include "desktopsnow/settings/SettingsStorage.hpp"
#include "desktopsnow/snow/SnowAccumulation.hpp"
#include "desktopsnow/snow/SnowParticlePool.hpp"
#include "desktopsnow/windows/SurfaceExtractor.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace desktopsnow;

namespace {

int g_passed = 0;
int g_failed = 0;

void Check(bool cond, const char* name, const char* detail = "") {
    if (cond) {
        ++g_passed;
        std::printf("  [PASS] %s\n", name);
    } else {
        ++g_failed;
        std::printf("  [FAIL] %s %s\n", name, detail);
    }
}

bool Near(float a, float b, float eps = 1e-2f) {
    return std::abs(a - b) <= eps;
}

MonitorInfo MakePortraitMonitor() {
    MonitorInfo m;
    m.deviceName = L"\\\\.\\DISPLAY2";
    m.bounds = {2560, -476, 3640, 1444};
    m.workArea = {2560, -476, 3640, 1396};
    m.dpiX = 96;
    m.dpiY = 96;
    m.scaleFactor = 1.0f;
    m.isPrimary = false;
    m.isPortrait = true;
    return m;
}

void TestMultiMonitorNegativeCoords() {
    MonitorInfo m = MakePortraitMonitor();
    Vec2 local = m.GlobalToLocal(2700.0f, -200.0f);
    Vec2 back = m.LocalToGlobal(local.x, local.y);
    Check(Near(local.x, 140.0f) && Near(local.y, 276.0f), "MultiMonitor negative Y GlobalToLocal");
    Check(Near(back.x, 2700.0f) && Near(back.y, -200.0f), "MultiMonitor LocalToGlobal round-trip");
    Check(m.isPortrait && m.Width() == 1080 && m.Height() == 1920, "Portrait dimensions detected");
}

void TestSurfaceOcclusion() {
    MonitorInfo m;
    m.deviceName = L"\\\\.\\DISPLAY1";
    m.bounds = {0, 0, 1920, 1080};
    m.workArea = {0, 0, 1920, 1032};
    m.scaleFactor = 1.0f;

    TrackedWindow tb;
    tb.hwnd = reinterpret_cast<HWND>(1);
    tb.rect = {0, 1032, 1920, 1080};
    tb.isTaskbar = true;

    // Front window covers middle [600, 900] of back window [300, 1200] top edge (y=200)
    TrackedWindow front;
    front.hwnd = reinterpret_cast<HWND>(100);
    front.rect = {600, 150, 900, 500};

    TrackedWindow back;
    back.hwnd = reinterpret_cast<HWND>(200);
    back.rect = {300, 200, 1200, 600};

    // Completely hidden window behind back window
    TrackedWindow hidden;
    hidden.hwnd = reinterpret_cast<HWND>(300);
    hidden.rect = {350, 220, 1100, 550};

    auto surfaces = ExtractMonitorSurfaces(m, {front, back, hidden}, {tb});

    // Find back window surface
    const SurfaceSegment* backSeg = nullptr;
    const SurfaceSegment* hiddenSeg = nullptr;
    for (const auto& s : surfaces) {
        if (s.hwnd == back.hwnd) backSeg = &s;
        if (s.hwnd == hidden.hwnd) hiddenSeg = &s;
    }

    Check(backSeg != nullptr && backSeg->visibleIntervals.size() == 2,
          "Occlusion splits back window top edge into 2 visible intervals");
    if (backSeg && backSeg->visibleIntervals.size() == 2) {
        Check(backSeg->visibleIntervals[0].right < 601.0f && backSeg->visibleIntervals[1].left > 899.0f,
              "Occlusion leaves exact left/right gaps around front window");
    }
    Check(hiddenSeg == nullptr, "Fully occluded window generates no snow surface");
}

void TestSnowAccumulationAndCarving() {
    MonitorInfo m;
    m.bounds = {0, 0, 800, 600};
    m.scaleFactor = 1.0f;

    SurfaceSegment floor;
    floor.id = 0;
    floor.kind = SurfaceKind::Taskbar;
    floor.localLeft = 0.0f;
    floor.localRight = 800.0f;
    floor.localY = 550.0f;
    floor.visibleIntervals.push_back({0.0f, 800.0f});

    AccumulationSettings as;
    as.enabled = true;
    as.maxSnowDepth = 40.0f;
    as.windowMaxSnowDepth = 20.0f;

    SnowAccumulation acc;
    acc.SyncSurfaces({floor}, 1.0f, as);

    // Deposit a narrow spire at x=400
    for (int i = 0; i < 30; ++i) {
        acc.Deposit(0, 400.0f, 2.0f, 1.5f);
    }
    float peakBefore = acc.FindStrip(0)->SampleHeight(400.0f);
    float volBefore = acc.TotalVolume();
    Check(peakBefore > 15.0f && peakBefore <= 40.01f, "Snow accumulates and clamps to maxDepth");

    // Relax slope
    for (int i = 0; i < 20; ++i) acc.RelaxStep(0.1f);
    float peakAfterRelax = acc.FindStrip(0)->SampleHeight(400.0f);
    float neighborAfterRelax = acc.FindStrip(0)->SampleHeight(416.0f);
    Check(peakAfterRelax <= peakBefore && neighborAfterRelax > 0.5f, "Angle-of-repose relaxation spreads steep pile");

    // Carve snow out of the pile
    float carved = acc.CarveSnow(400.0f, 540.0f, 28.0f, 1.0f, 0);
    float volAfter = acc.TotalVolume();
    Check(carved > 10.0f && volAfter < volBefore, "Carving removes visible snow volume");

    // Impact displacement creates spray
    std::vector<SplashParticle> splash;
    Rng rng(42);
    acc.DisplaceImpact(400.0f, 550.0f, 24.0f, 500.0f, splash, rng);
    Check(!splash.empty(), "Impact displacement emits snow spray particles");

    // Unlimited snow depth exceeds old 80px cap up to top of monitor
    AccumulationSettings unlim = as;
    unlim.unlimitedDepth = true;
    SnowAccumulation accUnlim;
    accUnlim.SyncSurfaces({floor}, 1.0f, unlim);
    for (int i = 0; i < 160; ++i) {
        accUnlim.Deposit(0, 400.0f, 2.0f, 1.0f);
    }
    Check(accUnlim.FindStrip(0)->SampleHeight(400.0f) > 100.0f, "Unlimited snow depth allows piling past 100px");
}

void TestSnowballRollingAndThrowing() {
    MonitorInfo m;
    m.bounds = {0, 0, 1000, 600};
    m.scaleFactor = 1.0f;

    SurfaceSegment floor;
    floor.id = 0;
    floor.kind = SurfaceKind::Taskbar;
    floor.localLeft = 0.0f;
    floor.localRight = 1000.0f;
    floor.localY = 550.0f;
    floor.visibleIntervals.push_back({0.0f, 1000.0f});

    Settings settings;
    SnowAccumulation acc;
    acc.SyncSurfaces({floor}, 1.0f, settings.accumulation);
    for (float x = 50.0f; x <= 750.0f; x += 6.0f) {
        acc.Deposit(0, x, 10.0f, 2.5f);
    }

    PhysicsWorld world(123);
    uint64_t bid = world.SpawnSnowball({120.0f, 530.0f}, 12.0f, {240.0f, 0.0f}, 1.0f);
    float startR = world.FindSnowball(bid)->radius;

    std::vector<CrossMonitorBall> xfer;
    for (int i = 0; i < 60; ++i) {
        world.Step(PhysicsWorld::kFixedDt, m, settings, &acc, {floor}, nullptr, xfer);
    }
    Snowball* b = world.FindSnowball(bid);
    Check(b != nullptr && b->radius > startR + 1.5f, "Rolling snowball over snow increases radius");
    Check(b != nullptr && std::abs(b->angle) > 1.0f, "Rolling snowball rotates proportionally");

    // Trajectory prediction matches real physics simulation
    PhysicsWorld trajWorld(999);
    Vec2 start{100.0f, 400.0f};
    Vec2 launchVel{420.0f, -480.0f};
    auto pred = PhysicsWorld::PredictTrajectory(start, launchVel, settings.physics, 10, 0.05f);
    uint64_t tid = trajWorld.SpawnSnowball(start, 10.0f, launchVel, 1.0f);
    // 10 * 0.05s = 0.5s = 30 ticks at 60Hz
    for (int i = 0; i < 30; ++i) {
        trajWorld.Step(PhysicsWorld::kFixedDt, m, settings, nullptr, {floor}, nullptr, xfer);
    }
    Snowball* tb = trajWorld.FindSnowball(tid);
    float err = tb ? (tb->pos - pred.back()).Length() : 9999.0f;
    Check(err < 8.0f, "Trajectory prediction matches real thrown snowball physics");
}

void TestSnowballShattering() {
    MonitorInfo m;
    m.bounds = {0, 0, 1000, 600};
    m.scaleFactor = 1.0f;

    SurfaceSegment floor;
    floor.id = 0;
    floor.kind = SurfaceKind::Taskbar;
    floor.localLeft = 0.0f;
    floor.localRight = 1000.0f;
    floor.localY = 550.0f;
    floor.visibleIntervals.push_back({0.0f, 1000.0f});

    Settings settings;
    settings.physics.breakThreshold = 600.0f;
    std::vector<CrossMonitorBall> xfer;

    // 1. Floor impact shatter
    {
        PhysicsWorld world(7);
        world.SpawnSnowball({500.0f, 500.0f}, 14.0f, {0.0f, 1200.0f}, 1.0f);
        for (int i = 0; i < 15; ++i) {
            world.Step(PhysicsWorld::kFixedDt, m, settings, nullptr, {floor}, nullptr, xfer);
        }
        Check(world.Snowballs().empty() && !world.SplashParticles().empty(),
              "High-speed floor impact shatters snowball into burst particles");
    }

    // 2. Window side-wall impact shatter
    {
        SurfaceSegment win;
        win.id = 42;
        win.kind = SurfaceKind::WindowTop;
        win.localLeft = 400.0f;
        win.localRight = 700.0f;
        win.localY = 200.0f;
        win.windowLeft = 400.0f;
        win.windowTop = 200.0f;
        win.windowWidth = 300.0f;
        win.windowHeight = 250.0f;
        win.visibleIntervals.push_back({400.0f, 700.0f});

        PhysicsWorld world(19);
        world.SpawnSnowball({340.0f, 320.0f}, 16.0f, {900.0f, 0.0f}, 1.0f);
        for (int i = 0; i < 20; ++i) {
            world.Step(PhysicsWorld::kFixedDt, m, settings, nullptr, {floor, win}, nullptr, xfer);
        }
        Check(world.Snowballs().empty() && !world.SplashParticles().empty(),
              "High-speed window side-wall impact shatters snowball");
    }

    // 3. Monitor screen-edge wall shatter
    {
        PhysicsWorld world(23);
        world.SpawnSnowball({930.0f, 300.0f}, 15.0f, {950.0f, 0.0f}, 1.0f);
        for (int i = 0; i < 20; ++i) {
            world.Step(PhysicsWorld::kFixedDt, m, settings, nullptr, {floor}, nullptr, xfer);
        }
        Check(world.Snowballs().empty() && !world.SplashParticles().empty(),
              "High-speed monitor edge impact shatters snowball");
    }

    // 4. Snowball-vs-snowball impact transfers momentum AND shatters projectile
    {
        PhysicsWorld world(31);
        uint64_t targetId = world.SpawnSnowball({500.0f, 520.0f}, 28.0f, {0.0f, 0.0f}, 1.0f);
        world.SpawnSnowball({410.0f, 520.0f}, 14.0f, {900.0f, 0.0f}, 1.0f);
        for (int i = 0; i < 20; ++i) {
            world.Step(PhysicsWorld::kFixedDt, m, settings, nullptr, {floor}, nullptr, xfer);
        }
        Snowball* target = world.FindSnowball(targetId);
        Check(world.Snowballs().size() == 1 && target != nullptr && target->pos.x > 505.0f && !world.SplashParticles().empty(),
              "High-speed snowball-vs-snowball impact transfers momentum and shatters projectile");
    }
}

void TestSnowmanStackingAndKnockdown() {
    MonitorInfo m;
    m.bounds = {0, 0, 1000, 600};
    m.scaleFactor = 1.0f;

    SurfaceSegment floor;
    floor.id = 0;
    floor.kind = SurfaceKind::Taskbar;
    floor.localLeft = 0.0f;
    floor.localRight = 1000.0f;
    floor.localY = 550.0f;
    floor.visibleIntervals.push_back({0.0f, 1000.0f});

    Settings settings;
    PhysicsWorld world(55);

    // 1. Balanced 3-ball snowman
    float r1 = 30.0f, r2 = 22.0f, r3 = 15.0f;
    uint64_t b1 = world.SpawnSnowball({500.0f, 550.0f - r1}, r1, {}, 1.0f);
    uint64_t b2 = world.SpawnSnowball({501.0f, 550.0f - 2 * r1 - r2 + 2.0f}, r2, {}, 1.0f);
    uint64_t b3 = world.SpawnSnowball({499.5f, 550.0f - 2 * r1 - 2 * r2 - r3 + 4.0f}, r3, {}, 1.0f);

    std::vector<CrossMonitorBall> xfer;
    for (int i = 0; i < 300; ++i) {
        world.Step(PhysicsWorld::kFixedDt, m, settings, nullptr, {floor}, nullptr, xfer);
    }
    Check(world.Snowmen().size() == 1 && world.Snowmen()[0].ballIds.size() == 3 && world.Snowmen()[0].decorated,
          "Well-balanced 3-ball snowman remains stable & decorated for 300 ticks");

    // 2. Knock it down with a fast thrown snowball (blasts middle ball away, breaks 3-ball snowman)
    world.SpawnSnowball({320.0f, 550.0f - 2 * r1 - r2}, 16.0f, {780.0f, -20.0f}, 1.0f);
    for (int i = 0; i < 60; ++i) {
        world.Step(PhysicsWorld::kFixedDt, m, settings, nullptr, {floor}, nullptr, xfer);
    }
    bool intactDecorated = (!world.Snowmen().empty() && world.Snowmen()[0].ballIds.size() == 3);
    Check(!intactDecorated, "Fast thrown snowball knocks down decorated 3-ball snowman");
    (void)b1; (void)b2; (void)b3;

    // 3. Poorly balanced 2-ball stack topples naturally
    PhysicsWorld unsteady(88);
    float u1 = 26.0f, u2 = 20.0f;
    unsteady.SpawnSnowball({500.0f, 550.0f - u1}, u1, {}, 1.0f);
    uint64_t topId = unsteady.SpawnSnowball({500.0f + u1 * 0.85f, 550.0f - u1 - u2 * 1.45f}, u2, {}, 1.0f);
    for (int i = 0; i < 120; ++i) {
        unsteady.Step(PhysicsWorld::kFixedDt, m, settings, nullptr, {floor}, nullptr, xfer);
    }
    Snowball* topBall = unsteady.FindSnowball(topId);
    Check(topBall != nullptr && topBall->pos.y > 550.0f - u2 - 12.0f,
          "Poorly balanced stack naturally topples to the floor");
}

void TestMinimizedWindowSnowFalls() {
    AccumulationSettings as;
    as.enabled = true;
    as.maxSnowDepth = 40.0f;
    as.windowMaxSnowDepth = 22.0f;

    SurfaceSegment floor;
    floor.id = 0;
    floor.kind = SurfaceKind::Taskbar;
    floor.localLeft = 0.0f;
    floor.localRight = 1000.0f;
    floor.localY = 600.0f;
    floor.visibleIntervals.push_back({0.0f, 1000.0f});

    SurfaceSegment win;
    win.id = 777;
    win.kind = SurfaceKind::WindowTop;
    win.localLeft = 200.0f;
    win.localRight = 600.0f;
    win.localY = 200.0f;
    win.windowLeft = 200.0f;
    win.windowTop = 200.0f;
    win.windowWidth = 400.0f;
    win.windowHeight = 250.0f;
    win.visibleIntervals.push_back({200.0f, 600.0f});

    SnowAccumulation acc;
    acc.SyncSurfaces({floor, win}, 1.0f, as);
    for (float x = 220.0f; x <= 580.0f; x += 8.0f) {
        acc.Deposit(777, x, 12.0f, 2.0f);
    }

    // Now minimize the window (remove from surfaces)
    std::vector<FallingSnowClump> falling;
    acc.SyncSurfaces({floor}, 1.0f, as, &falling);
    Check(!falling.empty(), "Minimizing window with accumulated snow emits falling snow clumps");
}

void TestDraggingWindowShedsSnow() {
    AccumulationSettings as;
    as.enabled = true;
    as.maxSnowDepth = 40.0f;
    as.windowMaxSnowDepth = 22.0f;

    SurfaceSegment floor;
    floor.id = 0;
    floor.kind = SurfaceKind::Taskbar;
    floor.localLeft = 0.0f;
    floor.localRight = 1000.0f;
    floor.localY = 600.0f;
    floor.visibleIntervals.push_back({0.0f, 1000.0f});

    SurfaceSegment win;
    win.id = 888;
    win.kind = SurfaceKind::WindowTop;
    win.localLeft = 200.0f;
    win.localRight = 600.0f;
    win.localY = 200.0f;
    win.windowLeft = 200.0f;
    win.windowTop = 200.0f;
    win.windowWidth = 400.0f;
    win.windowHeight = 250.0f;
    win.visibleIntervals.push_back({200.0f, 600.0f});

    SnowAccumulation acc;
    acc.SyncSurfaces({floor, win}, 1.0f, as);
    for (float x = 220.0f; x <= 580.0f; x += 8.0f) {
        acc.Deposit(888, x, 14.0f, 2.0f);
    }
    float volBefore = acc.TotalVolume();

    // Drag the window briskly right and downward
    win.localLeft += 35.0f;
    win.localRight += 35.0f;
    win.windowLeft += 35.0f;
    win.localY += 28.0f;
    win.windowTop += 28.0f;
    win.visibleIntervals = {{win.localLeft, win.localRight}};

    std::vector<FallingSnowClump> falling;
    acc.SyncSurfaces({floor, win}, 1.0f, as, &falling);
    float volAfter = acc.TotalVolume();

    Check(!falling.empty() && volAfter < volBefore,
          "Dragging window horizontally and downward sheds falling snow clumps and thins pile");
}

void TestCrossMonitorSnowballTransfer() {
    MonitorInfo primary;
    primary.deviceName = L"\\\\.\\DISPLAY1";
    primary.bounds = {0, 0, 2560, 1440};
    primary.workArea = {0, 0, 2560, 1392};
    primary.scaleFactor = 1.0f;

    MonitorInfo portrait = MakePortraitMonitor(); // (2560, -476) 1080x1920

    auto canTransfer = [&](float gx, float gy) -> bool {
        return primary.bounds.Contains(static_cast<int32_t>(gx), static_cast<int32_t>(gy)) ||
               portrait.bounds.Contains(static_cast<int32_t>(gx), static_cast<int32_t>(gy));
    };

    Settings settings;
    settings.physics.breakThreshold = 1500.0f;
    std::vector<CrossMonitorBall> xfer;

    // 1. Ball rolling right off DISPLAY1 at Y=500 transfers into DISPLAY2
    {
        SurfaceSegment floor1;
        floor1.id = 0;
        floor1.kind = SurfaceKind::Taskbar;
        floor1.localLeft = 0.0f;
        floor1.localRight = 2560.0f;
        floor1.localY = 1392.0f;
        floor1.visibleIntervals.push_back({0.0f, 2560.0f});

        PhysicsWorld w1(11);
        w1.SpawnSnowball({2530.0f, 500.0f}, 16.0f, {240.0f, 0.0f}, 1.0f);
        for (int i = 0; i < 30; ++i) {
            w1.Step(PhysicsWorld::kFixedDt, primary, settings, nullptr, {floor1}, canTransfer, xfer);
        }
        Check(xfer.size() == 1 && xfer[0].globalX >= 2560.0f,
              "Snowball transfers smoothly across shared monitor edge");
    }

    // 2. Ball hitting left edge of portrait DISPLAY2 at Y=-200 (dead space above DISPLAY1) bounces safely
    {
        xfer.clear();
        SurfaceSegment floor2;
        floor2.id = 0;
        floor2.kind = SurfaceKind::Taskbar;
        floor2.localLeft = 0.0f;
        floor2.localRight = 1080.0f;
        floor2.localY = 1872.0f;
        floor2.visibleIntervals.push_back({0.0f, 1080.0f});

        PhysicsWorld w2(13);
        w2.SpawnSnowball({40.0f, 276.0f}, 16.0f, {-260.0f, 0.0f}, 1.0f); // globalY = -476 + 276 = -200
        for (int i = 0; i < 20; ++i) {
            w2.Step(PhysicsWorld::kFixedDt, portrait, settings, nullptr, {floor2}, canTransfer, xfer);
        }
        Check(xfer.empty() && w2.Snowballs().size() == 1 && w2.Snowballs()[0].pos.x >= 15.0f,
              "Snowball bounces off dead-space border above adjacent monitor");
    }
}

void TestInputThrowing() {
    Settings settings;
    SnowAccumulation acc;

    // 1. Right-click drag backwards slingshot throw
    {
        PhysicsWorld world(101);
        uint64_t bid = world.SpawnSnowball({400.0f, 300.0f}, 18.0f, {}, 1.0f);
        InputController input;
        input.OnRightDown({400.0f, 300.0f}, 1.0f, world);
        input.OnMouseMove({300.0f, 360.0f}, 0.016f, 1.0f, world, acc, settings);
        input.OnRightUp({300.0f, 360.0f}, 1.0f, world, settings);
        Snowball* b = world.FindSnowball(bid);
        Check(b != nullptr && !b->grabbed && b->vel.x > 300.0f && b->vel.y < -180.0f,
              "Right-click slingshot drag launches snowball forward and upward");
    }

    // 2. Left-click brisk flick throws cleanly; slow release drops gently for stacking
    {
        PhysicsWorld world(102);
        uint64_t bid = world.SpawnSnowball({400.0f, 300.0f}, 18.0f, {}, 1.0f);
        InputController input;
        input.OnLeftDown({400.0f, 300.0f}, false, 1.0f, world, acc, settings);
        input.OnMouseMove({420.0f, 290.0f}, 0.016f, 1.0f, world, acc, settings);
        input.OnMouseMove({445.0f, 275.0f}, 0.016f, 1.0f, world, acc, settings);
        input.OnMouseMove({470.0f, 260.0f}, 0.016f, 1.0f, world, acc, settings);
        input.OnLeftUp({470.0f, 260.0f}, 1.0f, world, acc, settings);
        Snowball* b = world.FindSnowball(bid);
        Check(b != nullptr && !b->grabbed && b->vel.Length() > 700.0f,
              "Left-click brisk flick throws snowball at high speed");

        uint64_t bid2 = world.SpawnSnowball({500.0f, 300.0f}, 18.0f, {}, 1.0f);
        input.OnLeftDown({500.0f, 300.0f}, false, 1.0f, world, acc, settings);
        input.OnMouseMove({502.0f, 301.0f}, 0.05f, 1.0f, world, acc, settings);
        input.OnLeftUp({502.0f, 301.0f}, 1.0f, world, acc, settings);
        Snowball* b2 = world.FindSnowball(bid2);
        Check(b2 != nullptr && !b2->grabbed && b2->vel.Length() < 40.0f,
              "Left-click gentle release places snowball softly for stacking");
    }
}

void TestCrushedSnowballDropsProportionalSnow() {
    MonitorInfo m;
    m.bounds = {0, 0, 1000, 600};
    m.scaleFactor = 1.0f;

    SurfaceSegment floor;
    floor.id = 0;
    floor.kind = SurfaceKind::Taskbar;
    floor.localLeft = 0.0f;
    floor.localRight = 1000.0f;
    floor.localY = 550.0f;
    floor.visibleIntervals.push_back({0.0f, 1000.0f});

    SurfaceSegment win;
    win.id = 99;
    win.kind = SurfaceKind::WindowTop;
    win.localLeft = 500.0f;
    win.localRight = 800.0f;
    win.localY = 180.0f;
    win.windowLeft = 500.0f;
    win.windowTop = 180.0f;
    win.windowWidth = 300.0f;
    win.windowHeight = 250.0f;
    win.visibleIntervals.push_back({500.0f, 800.0f});

    Settings settings;
    settings.physics.breakThreshold = 600.0f;
    std::vector<CrossMonitorBall> xfer;

    auto crushBall = [&](float radius) -> std::vector<ShatteredSnowClump> {
        PhysicsWorld world(77);
        world.SpawnSnowball({420.0f, 300.0f}, radius, {950.0f, 0.0f}, 1.0f);
        std::vector<ShatteredSnowClump> clumps;
        for (int i = 0; i < 20; ++i) {
            world.Step(PhysicsWorld::kFixedDt, m, settings, nullptr, {floor, win}, nullptr, xfer, &clumps);
        }
        return clumps;
    };

    auto smallClumps = crushBall(12.0f);
    auto largeClumps = crushBall(42.0f);

    float smallMass = 0.0f, largeMass = 0.0f;
    for (const auto& c : smallClumps) smallMass += c.radius * c.radius * c.depositMultiplier;
    for (const auto& c : largeClumps) largeMass += c.radius * c.radius * c.depositMultiplier;

    Check(!smallClumps.empty() && largeClumps.size() > smallClumps.size() && largeMass > smallMass * 3.0f,
          "Large crushed snowball drops strictly more falling snow than small snowball");

    // Verify falling clumps actually land and accumulate on the taskbar below
    SnowAccumulation acc;
    acc.SyncSurfaces({floor}, 1.0f, settings.accumulation);
    SnowParticlePool pool(55);
    pool.ResizeViewport(1000.0f, 600.0f, 1.0f);
    for (const auto& c : largeClumps) {
        pool.InjectClump(c.x, c.y, c.vx, c.vy, c.radius, c.depositMultiplier);
    }
    std::vector<CrossMonitorParticle> pxfer;
    for (int i = 0; i < 120; ++i) {
        pool.Update(PhysicsWorld::kFixedDt, static_cast<float>(i) * PhysicsWorld::kFixedDt, m, settings, &acc, {floor}, pxfer);
    }
    Check(acc.TotalVolume() > 25.0f, "Falling snow clumps from crushed snowball land and build pile on taskbar");
}

void TestDeepSnowNestingHitboxAndRelaxConservation() {
    MonitorInfo m;
    m.bounds = {0, 0, 1000, 800};
    m.scaleFactor = 1.0f;

    SurfaceSegment floor;
    floor.id = 0;
    floor.kind = SurfaceKind::Taskbar;
    floor.localLeft = 0.0f;
    floor.localRight = 1000.0f;
    floor.localY = 750.0f;
    floor.visibleIntervals.push_back({0.0f, 1000.0f});

    Settings settings;
    settings.accumulation.unlimitedDepth = true;
    SnowAccumulation acc;
    acc.SyncSurfaces({floor}, 1.0f, settings.accumulation);

    // Build a tall 180px snow bank
    for (float x = 300.0f; x <= 700.0f; x += 4.0f) {
        acc.Deposit(0, x, 180.0f, 1.0f);
    }
    float depthAt500 = acc.FindStrip(0)->SampleHeight(500.0f);
    float snowTopY = floor.localY - depthAt500;

    // 1. Snowball rests ON TOP of the tall snow bank instead of sinking deep underground
    PhysicsWorld world(201);
    uint64_t bid = world.SpawnSnowball({500.0f, snowTopY - 25.0f}, 20.0f, {}, 1.0f);
    std::vector<CrossMonitorBall> xfer;
    for (int i = 0; i < 60; ++i) {
        world.Step(PhysicsWorld::kFixedDt, m, settings, &acc, {floor}, nullptr, xfer);
    }
    Snowball* b = world.FindSnowball(bid);
    float sinkDepth = (b->pos.y + b->radius) - snowTopY;
    Check(b != nullptr && sinkDepth <= 12.0f && sinkDepth >= -4.0f,
          "Snowball rests near top of deep 180px snow drift without sinking");

    // 2. HitTestSnowball picks closest overlapping snowball reliably
    PhysicsWorld stackWorld(202);
    uint64_t baseId = stackWorld.SpawnSnowball({500.0f, 700.0f}, 30.0f, {}, 1.0f);
    uint64_t headId = stackWorld.SpawnSnowball({500.0f, 655.0f}, 16.0f, {}, 1.0f);
    const Snowball* hitHead = stackWorld.HitTestSnowball(500.0f, 656.0f, 1.0f);
    const Snowball* hitBase = stackWorld.HitTestSnowball(500.0f, 710.0f, 1.0f);
    Check(hitHead && hitHead->id == headId && hitBase && hitBase->id == baseId,
          "HitTestSnowball selects closest overlapping ball in stacked snowman");

    // 3. RelaxStep conserves snow volume on a window strip
    SurfaceSegment win;
    win.id = 555;
    win.kind = SurfaceKind::WindowTop;
    win.localLeft = 200.0f;
    win.localRight = 600.0f;
    win.localY = 250.0f;
    win.windowLeft = 200.0f;
    win.windowTop = 250.0f;
    win.windowWidth = 400.0f;
    win.windowHeight = 200.0f;
    win.visibleIntervals.push_back({200.0f, 600.0f});

    SnowAccumulation winAcc;
    winAcc.SyncSurfaces({win}, 1.0f, settings.accumulation);
    for (int i = 0; i < 40; ++i) {
        winAcc.Deposit(555, 400.0f, 3.0f, 1.5f);
    }
    float volBefore = winAcc.TotalVolume();
    for (int i = 0; i < 60; ++i) {
        winAcc.RelaxStep(0.1f);
    }
    float volAfter = winAcc.TotalVolume();
    Check(std::abs(volAfter - volBefore) < 0.5f,
          "RelaxStep conserves total snow volume on window title bars");
}

void TestInfiniteRadiusAndWindowSideBlocking() {
    MonitorInfo m;
    m.bounds = {0, 0, 1200, 900};
    m.scaleFactor = 1.0f;

    SurfaceSegment floor;
    floor.id = 0;
    floor.kind = SurfaceKind::Taskbar;
    floor.localLeft = 0.0f;
    floor.localRight = 1200.0f;
    floor.localY = 850.0f;
    floor.visibleIntervals.push_back({0.0f, 1200.0f});

    // 1. Snowball grows past 150px radius (no upper cap) and collides accurately via dynamic grid query
    PhysicsWorld world(301);
    uint64_t hugeId = world.SpawnSnowball({300.0f, 500.0f}, 110.0f, {}, 1.0f);
    world.FindSnowball(hugeId)->AddVolume(kPi * (160.0f * 160.0f - 110.0f * 110.0f), 1.0f);
    Snowball* huge = world.FindSnowball(hugeId);
    Check(huge != nullptr && huge->radius > 155.0f, "Snowball grows past 150px radius with no cap");

    uint64_t smallId = world.SpawnSnowball({465.0f, 500.0f}, 20.0f, {-120.0f, 0.0f}, 1.0f);
    Settings settings;
    settings.physics.breakThreshold = 2000.0f;
    std::vector<CrossMonitorBall> xfer;
    world.Step(PhysicsWorld::kFixedDt, m, settings, nullptr, {floor}, nullptr, xfer);
    Snowball* smallB = world.FindSnowball(smallId);
    Check(smallB != nullptr && smallB->pos.x >= huge->pos.x + huge->radius + smallB->radius - 6.0f,
          "Dynamic spatial grid detects collision with >155px snowball");

    // 2. Wind-blown snowflakes hitting the left/right side of a window do NOT cross its border
    SurfaceSegment win;
    win.id = 909;
    win.kind = SurfaceKind::WindowTop;
    win.localLeft = 400.0f;
    win.localRight = 800.0f;
    win.localY = 200.0f;
    win.windowLeft = 400.0f;
    win.windowTop = 200.0f;
    win.windowWidth = 400.0f;
    win.windowHeight = 400.0f;
    win.visibleIntervals.push_back({400.0f, 800.0f});

    SnowParticlePool pool(404);
    pool.ResizeViewport(1200.0f, 900.0f, 1.0f);
    Settings windRight;
    windRight.display.randomWind = false;
    windRight.display.windStrength = 2.0f; // Strong wind blowing right into window left wall
    windRight.accumulation.enabled = false;

    SnowParticle leftFlake;
    leftFlake.x = 392.0f; leftFlake.prevX = 392.0f;
    leftFlake.y = 320.0f; leftFlake.prevY = 320.0f;
    leftFlake.vx = 180.0f; leftFlake.vy = 60.0f;
    leftFlake.radius = 3.0f;
    pool.InjectParticle(leftFlake);

    std::vector<CrossMonitorParticle> pxfer;
    for (int i = 0; i < 30; ++i) {
        pool.Update(PhysicsWorld::kFixedDt, static_cast<float>(i) * PhysicsWorld::kFixedDt, m, windRight, nullptr, {floor, win}, pxfer, true, 2.0f);
    }
    bool crossedLeft = false;
    for (size_t i = 0; i < pool.ActiveCount(); ++i) {
        const auto& p = pool.Particles()[i];
        if (p.y > 202.0f && p.y < 600.0f && p.x > 400.0f && p.x < 800.0f) {
            crossedLeft = true;
        }
    }
    Check(!crossedLeft, "Wind-blown snow does not cross left side border of windowed app");
}

void TestGradualRollingAndCleanPlacementOnSnow() {
    SurfaceSegment floor;
    floor.id = 0;
    floor.kind = SurfaceKind::Taskbar;
    floor.localLeft = 0.0f;
    floor.localRight = 1000.0f;
    floor.localY = 700.0f;
    floor.visibleIntervals.push_back({0.0f, 1000.0f});

    Settings settings;
    settings.accumulation.maxSnowDepth = 60.0f;
    SnowAccumulation acc;
    acc.SyncSurfaces({floor}, 1.0f, settings.accumulation);
    for (float x = 200.0f; x <= 600.0f; x += 4.0f) {
        acc.Deposit(0, x, 30.0f, 1.0f);
    }
    float volInitial = acc.TotalVolume();
    float snowTop = floor.localY - acc.FindStrip(0)->SampleHeight(400.0f);

    // 1. RollCarveSnow shaves only a thin layer gradually — never eats the whole pile!
    float stillCarved = acc.RollCarveSnow(400.0f, snowTop, 28.0f, 0.2f, 1.0f, 0);
    Check(stillCarved == 0.0f, "RollCarveSnow carves zero snow when stationary");

    float rollCarved = 0.0f;
    for (float x = 320.0f; x <= 480.0f; x += 8.0f) {
        rollCarved += acc.RollCarveSnow(x, floor.localY - acc.FindStrip(0)->SampleHeight(x), 28.0f, 8.0f, 1.0f, 0);
    }
    float volAfterRoll = acc.TotalVolume();
    Check(rollCarved > 5.0f && volAfterRoll > volInitial * 0.70f,
          "Gradual rolling shaves a thin layer while leaving >70% of snowbank intact");

    // 2. Placing a snowball gently downward onto snow does NOT eat the snow and clamps above taskbar!
    PhysicsWorld world(505);
    uint64_t bid = world.SpawnSnowball({400.0f, snowTop - 60.0f}, 24.0f, {}, 1.0f);
    InputController input;
    input.OnLeftDown({400.0f, snowTop - 60.0f}, false, 1.0f, world, acc, settings);
    float volBeforePlace = acc.TotalVolume();
    float topBeforePlace = floor.localY - acc.FindStrip(0)->SampleHeight(400.0f);

    input.OnMouseMove({400.0f, floor.localY + 50.0f}, 0.08f, 1.0f, world, acc, settings);
    input.OnMouseMove({400.0f, floor.localY + 50.0f}, 0.08f, 1.0f, world, acc, settings);
    input.OnLeftUp({400.0f, floor.localY + 50.0f}, 1.0f, world, acc, settings);

    float volAfterPlace = acc.TotalVolume();
    Snowball* placed = world.FindSnowball(bid);
    Check(std::abs(volAfterPlace - volBeforePlace) < 0.01f,
          "Gently placing snowball onto snow pile eats zero snow");
    Check(placed != nullptr && placed->pos.y + placed->radius <= floor.localY &&
          placed->pos.y + placed->radius <= topBeforePlace + 10.5f && placed->grounded,
          "Placed snowball rests cleanly on top of snow pile without hanging over taskbar");
}

void TestShovelAndFireplace() {
    MonitorInfo m;
    m.bounds = {0, 0, 1000, 700};
    m.scaleFactor = 1.0f;

    SurfaceSegment floor;
    floor.id = 0;
    floor.kind = SurfaceKind::Taskbar;
    floor.localLeft = 0.0f;
    floor.localRight = 1000.0f;
    floor.localY = 650.0f;
    floor.visibleIntervals.push_back({0.0f, 1000.0f});

    Settings settings;
    settings.accumulation.maxSnowDepth = 60.0f;
    settings.accumulation.fireplaceHeatRadius = 220.0f;
    settings.accumulation.fireplaceMeltSpeed = 1.5f;

    // 1. ShovelClearSnow deletes snow completely down to 0px inside swath, preserves outside
    {
        SnowAccumulation acc;
        acc.SyncSurfaces({floor}, 1.0f, settings.accumulation);
        for (float x = 200.0f; x <= 800.0f; x += 4.0f) acc.Deposit(0, x, 30.0f, 1.0f);

        float removed = acc.ShovelClearSnow(500.0f, 640.0f, 30.0f, 0);
        float insideH = acc.FindStrip(0)->SampleHeight(500.0f);
        float outsideH = acc.FindStrip(0)->SampleHeight(300.0f);
        Check(removed > 100.0f && insideH <= 0.01f && outsideH > 10.0f,
              "ShovelClearSnow deletes snow to 0px in swath while preserving outside snow");
    }

    // 2. Fireplace MeltInRadius melts fastest near hearth center and slower at edge
    {
        SnowAccumulation acc;
        acc.SyncSurfaces({floor}, 1.0f, settings.accumulation);
        for (float x = 200.0f; x <= 800.0f; x += 4.0f) acc.Deposit(0, x, 40.0f, 1.0f);

        float beforeCenter = acc.FindStrip(0)->SampleHeight(500.0f);
        float beforeEdge = acc.FindStrip(0)->SampleHeight(680.0f);
        for (int i = 0; i < 30; ++i) {
            acc.MeltInRadius(500.0f, 622.0f, 220.0f, 30.0f, PhysicsWorld::kFixedDt);
        }
        float meltCenter = beforeCenter - acc.FindStrip(0)->SampleHeight(500.0f);
        float meltEdge = beforeEdge - acc.FindStrip(0)->SampleHeight(680.0f);
        Check(meltCenter > meltEdge * 2.0f && meltCenter > 5.0f,
              "Fireplace MeltInRadius melts fastest near hearth with distance falloff");
    }

    // 3. Fireplace shrinks/melts snowballs and evaporates snowflakes inside heat aura
    {
        SnowAccumulation acc;
        acc.SyncSurfaces({floor}, 1.0f, settings.accumulation);
        PhysicsWorld world(606);
        world.SpawnFireplace({500.0f, 622.0f}, 220.0f, 1.0f);
        uint64_t bid = world.SpawnSnowball({560.0f, 635.0f}, 16.0f, {}, 1.0f);
        float startR = world.FindSnowball(bid)->radius;

        std::vector<CrossMonitorBall> xfer;
        for (int i = 0; i < 180; ++i) {
            world.Step(PhysicsWorld::kFixedDt, m, settings, &acc, {floor}, nullptr, xfer);
        }
        Snowball* b = world.FindSnowball(bid);
        Check(b == nullptr || b->radius < startR - 4.0f,
              "Fireplace shrinks and melts away nearby snowball");

        SnowParticlePool pool(707);
        pool.ResizeViewport(1000.0f, 700.0f, 1.0f);
        Settings noSpawn = settings;
        noSpawn.display.enabled = false;
        SnowParticle nearFlake;
        nearFlake.x = 500.0f; nearFlake.prevX = 500.0f;
        nearFlake.y = 580.0f; nearFlake.prevY = 580.0f;
        nearFlake.vy = 20.0f; nearFlake.radius = 3.0f; nearFlake.opacity = 0.9f;
        pool.InjectParticle(nearFlake);
        std::vector<CrossMonitorParticle> pxfer;
        for (int i = 0; i < 30; ++i) {
            pool.Update(PhysicsWorld::kFixedDt, static_cast<float>(i) * PhysicsWorld::kFixedDt,
                m, noSpawn, &acc, {floor}, pxfer, true, 0.0f, &world.Fireplaces());
        }
        Check(pool.ActiveCount() == 0, "Fireplace evaporates falling snowflakes inside its heat aura");
    }
}

} // namespace

int main() {
    std::printf("Running DesktopSnow unit tests...\n");
    TestMultiMonitorNegativeCoords();
    TestSurfaceOcclusion();
    TestSnowAccumulationAndCarving();
    TestSnowballRollingAndThrowing();
    TestSnowballShattering();
    TestSnowmanStackingAndKnockdown();
    TestMinimizedWindowSnowFalls();
    TestDraggingWindowShedsSnow();
    TestCrossMonitorSnowballTransfer();
    TestInputThrowing();
    TestCrushedSnowballDropsProportionalSnow();
    TestDeepSnowNestingHitboxAndRelaxConservation();
    TestInfiniteRadiusAndWindowSideBlocking();
    TestGradualRollingAndCleanPlacementOnSnow();
    TestShovelAndFireplace();

    // Settings & Scene JSON round-trip
    {
        Settings orig;
        orig.display.snowfallDensity = 1.75f;
        orig.display.windStrength = -0.85f;
        orig.display.randomWind = false;
        orig.display.monitorMode = MonitorMode::Selected;
        orig.display.monitorEnabled[L"\\\\.\\DISPLAY1"] = true;
        orig.display.monitorEnabled[L"\\\\.\\DISPLAY2"] = false;
        orig.accumulation.maxSnowDepth = 350.0f;
        orig.accumulation.windowMaxSnowDepth = 140.0f;
        orig.accumulation.unlimitedDepth = true;
        orig.physics.gravity = 920.0f;
        orig.performance.fpsLimit = 75;

        std::string json = SettingsStorage::SerializeSettings(orig);
        Settings loaded;
        Check(SettingsStorage::DeserializeSettings(json, loaded), "Settings JSON deserializes cleanly");
        Check(Near(loaded.display.snowfallDensity, 1.75f) &&
              Near(loaded.display.windStrength, -0.85f) &&
              !loaded.display.randomWind &&
              loaded.display.monitorMode == MonitorMode::Selected &&
              loaded.IsMonitorEnabled(L"\\\\.\\DISPLAY1") &&
              !loaded.IsMonitorEnabled(L"\\\\.\\DISPLAY2") &&
              Near(loaded.accumulation.maxSnowDepth, 350.0f) &&
              Near(loaded.accumulation.windowMaxSnowDepth, 140.0f) &&
              loaded.accumulation.unlimitedDepth &&
              Near(loaded.physics.gravity, 920.0f) &&
              loaded.performance.fpsLimit == 75,
              "Settings JSON round-trip preserves all fields");

        SavedSceneState scene;
        SavedMonitorScene ms;
        ms.deviceName = L"\\\\.\\DISPLAY2";
        ms.taskbarCellSize = 4.0f;
        ms.taskbarHeights = {0.0f, 5.5f, 12.25f, 8.0f};
        ms.snowballs.push_back({1, 200.0f, 1800.0f, 180.5f, 1.2f, 999});
        ms.snowmen.push_back({{1}, true, -0.1f, 2});
        ms.fireplaces.push_back({5, 512.0f, 1844.0f, 240.0f});
        scene.monitors.push_back(ms);

        std::string sjson = SettingsStorage::SerializeSceneState(scene);
        SavedSceneState loadedScene;
        Check(SettingsStorage::DeserializeSceneState(sjson, loadedScene) &&
              loadedScene.monitors.size() == 1 &&
              loadedScene.monitors[0].deviceName == L"\\\\.\\DISPLAY2" &&
              loadedScene.monitors[0].taskbarHeights.size() == 4 &&
              Near(loadedScene.monitors[0].taskbarHeights[2], 12.25f) &&
              loadedScene.monitors[0].snowballs.size() == 1 &&
              Near(loadedScene.monitors[0].snowballs[0].radius, 180.5f) &&
              loadedScene.monitors[0].snowmen.size() == 1 &&
              loadedScene.monitors[0].snowmen[0].scarfColorIndex == 2 &&
              loadedScene.monitors[0].fireplaces.size() == 1 &&
              Near(loadedScene.monitors[0].fireplaces[0].heatRadius, 240.0f),
              "Persistent Scene JSON round-trip preserves snow, snowballs, snowmen & fireplaces");
    }

    std::printf("\nSummary: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
