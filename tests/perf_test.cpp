// A loose performance guard for the two costs that used to follow the whole
// document instead of the screen: adding a face (which searched every face for
// a coplanar container) and picking one (which scanned every face, allocating a
// loop per face on the way).
//
// The ceilings are several times the measured Debug figures on purpose. The
// point is to notice a return to scanning the whole model per call, not to
// police a few percent on a loaded CI runner. The measured value is printed for
// every check, so a trend is visible in the log even when it passes.
//
// A sanitizer build runs this same code several times slower, so its timings
// say nothing about the model and the ceilings are not applied there; the
// measured values are still printed, and the correctness checks still run.

#include <chrono>
#include <cstdio>
#include <vector>

#include "infer/infer.h"
#include "kernel/mesh.h"
#include "model/document.h"
#include "render/Camera.h"

namespace {

using Clock = std::chrono::steady_clock;

double milliseconds(Clock::time_point from, Clock::time_point to)
{
    return std::chrono::duration<double, std::milli>(to - from).count();
}

int g_failures = 0;

// True in the ASan/UBSan job, where every timing is inflated by instrumentation.
#if defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(undefined_behavior_sanitizer)
#define WB_INSTRUMENTED 1
#endif
#endif
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_UNDEFINED__)
#define WB_INSTRUMENTED 1
#endif

void checkTime(const char* what, double measured, double ceiling)
{
    std::printf("perf_test: %-34s %8.1f ms (ceiling %.0f ms)\n", what, measured, ceiling);
#ifdef WB_INSTRUMENTED
    (void)what;
    (void)measured;
    (void)ceiling;
    return;
#else
    if (!(measured < ceiling)) {
        std::printf("perf_test: FAIL - %s took %.1f ms, over %.0f ms\n", what, measured, ceiling);
        ++g_failures;
    }
#endif
}

void check(bool condition, const char* what)
{
    if (!condition) {
        std::printf("perf_test: FAIL - %s\n", what);
        ++g_failures;
    }
}

}  // namespace

int main()
{
#ifdef WB_INSTRUMENTED
    std::printf("perf_test: note - instrumented build, timings are reported but not "
                "checked against the ceilings\n");
#endif

    // 600 coplanar quads drawn one at a time. Every add searches the faces
    // already there for one that contains or overlaps it, which is the path
    // that was thought to be quadratic in the number of faces.
    double documentAddMs = 0.0;
    {
        wb::Document document;
        const auto start = Clock::now();
        int added = 0;
        for (int row = 0; row < 20; ++row) {
            for (int column = 0; column < 30; ++column) {
                const double x = column * 0.05;
                const double y = row * 0.05;
                if (document.addFace({{x, y, 0.0},
                                      {x + 0.04, y, 0.0},
                                      {x + 0.04, y + 0.04, 0.0},
                                      {x, y + 0.04, 0.0}}))
                    ++added;
            }
        }
        const double elapsed = milliseconds(start, Clock::now());
        documentAddMs = elapsed;
        check(added == 600, "all 600 quads were added");
        check(document.mesh().faceCount() == 600, "the document holds 600 faces");
        checkTime("600 faces added one at a time", elapsed, 15000.0);
    }

    // The same quads welded straight into a mesh, with no document behind it.
    // The gap between this and the run above is the whole-model undo snapshot
    // taken for every edit, not the containment search: the search was the
    // recorded explanation for `addFace` being quadratic, and it is not where
    // the time goes.
    {
        wb::Mesh mesh;
        const auto start = Clock::now();
        for (int row = 0; row < 20; ++row) {
            for (int column = 0; column < 30; ++column) {
                const double x = column * 0.05;
                const double y = row * 0.05;
                mesh.addFaceWelded({{x, y, 0.0},
                                    {x + 0.04, y, 0.0},
                                    {x + 0.04, y + 0.04, 0.0},
                                    {x, y + 0.04, 0.0}});
            }
        }
        const double elapsed = milliseconds(start, Clock::now());
        check(mesh.faceCount() == 600, "the bare mesh holds 600 faces");
        checkTime("600 quads welded, no document", elapsed, 1000.0);
        std::printf("perf_test: note - the document run spends %.0f%% of its time on the "
                    "per-edit snapshot\n",
                    documentAddMs > 0.0 ? 100.0 * (1.0 - elapsed / documentAddMs) : 0.0);
    }

    // Picking: 4,000 quads, one screen point, 200 picks. The quads use their
    // own corners so the mesh stays a set of separate faces rather than one
    // welded surface; picking has to visit every face either way.
    {
        wb::Mesh mesh;
        for (int row = 0; row < 50; ++row) {
            for (int column = 0; column < 80; ++column) {
                const double x = column * 0.1;
                const double y = row * 0.1;
                const int a = mesh.addVertex({x, y, 0.0});
                const int b = mesh.addVertex({x + 0.1, y, 0.0});
                const int c = mesh.addVertex({x + 0.1, y + 0.1, 0.0});
                const int d = mesh.addVertex({x, y + 0.1, 0.0});
                mesh.addFace({a, b, c, d});
            }
        }
        check(mesh.faceCount() == 4000, "the picking grid has 4000 faces");

        Camera camera;
        camera.setViewport(1280, 800);
        camera.frame(glm::dvec3(4.0, 2.5, 0.0), 6.0);

        glm::dvec2 screen(0.0);
        check(camera.project(glm::dvec3(4.0, 2.5, 0.0), screen), "the grid centre projects");

        const auto start = Clock::now();
        int hits = 0;
        for (int i = 0; i < 200; ++i)
            if (wb::pickFace(mesh, camera, screen) >= 0) ++hits;
        const double elapsed = milliseconds(start, Clock::now());
        check(hits == 200, "every pick found the face under the centre");
        checkTime("200 picks over 4000 faces", elapsed, 6000.0);
    }

    if (g_failures == 0) {
        std::printf("perf_test: PASS\n");
        return 0;
    }
    std::printf("perf_test: %d failure(s)\n", g_failures);
    return 1;
}
