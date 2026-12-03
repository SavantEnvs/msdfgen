// Shared downstream pipeline for the msdfgen harnesses: drive a parsed Shape through the same
// steps the msdfgen CLI (main.cpp) applies — validate, normalize, orient, edge coloring,
// SDF/PSDF/MSDF/MTSDF generation with error correction, sign correction, rendering and the
// shape-description / SVG writers. The bitmap is kept tiny (16x16) so iterations stay fast.
#pragma once
#include <cmath>
#include <cstdio>
#include <cstdint>
#include "msdfgen.h"

namespace fuzzpipe {

using namespace msdfgen;

static Projection autoframe(const Shape &shape, int w, int h) {
    Shape::Bounds b = shape.getBounds();
    double dw = b.r - b.l, dh = b.t - b.b;
    // Same fallback as main.cpp's -autoframe: an empty / degenerate frame keeps the unit projection.
    if (!(std::isfinite(dw) && std::isfinite(dh)) || dw <= 0 || dh <= 0)
        return Projection(Vector2(1), Vector2(0));
    double scale = (w - 2) / (dw > dh ? dw : dh);
    if (!std::isfinite(scale) || scale <= 0)
        return Projection(Vector2(1), Vector2(0));
    Vector2 translate(.5 * (w / scale - dw) - b.l, .5 * (h / scale - dh) - b.b);
    return Projection(Vector2(scale), translate);
}

// selector: one input-derived byte that picks the coloring / generator / correction variant.
static void run(Shape &shape, bool colorsSpecified, uint8_t selector) {
    if (!shape.validate())
        return;
    shape.normalize();
    if (selector & 0x40)
        shape.orientContours();
    const int W = 16, H = 16;
    Projection projection = autoframe(shape, W, H);
    // 4 px distance range, expressed in shape units (main.cpp's default -pxrange 2 is similar).
    Range range(4.0 / projection.projectVector(Vector2(1)).x);
    if (!colorsSpecified) {
        switch (selector & 3) {
            case 0: edgeColoringSimple(shape, 3.0, selector); break;
            case 1: edgeColoringInkTrap(shape, 3.0, selector); break;
            default: edgeColoringByDistance(shape, 3.0, selector); break;
        }
    }
    MSDFGeneratorConfig config;
    config.overlapSupport = (selector & 0x80) == 0;
    switch ((selector >> 2) & 3) {
        case 0: config.errorCorrection.mode = ErrorCorrectionConfig::EDGE_PRIORITY; break;
        case 1: config.errorCorrection.mode = ErrorCorrectionConfig::INDISCRIMINATE; break;
        case 2: config.errorCorrection.mode = ErrorCorrectionConfig::EDGE_ONLY; break;
        default: config.errorCorrection.mode = ErrorCorrectionConfig::DISABLED; break;
    }
    config.errorCorrection.distanceCheckMode = (selector & 0x20) ? ErrorCorrectionConfig::ALWAYS_CHECK_DISTANCE : ErrorCorrectionConfig::CHECK_DISTANCE_AT_EDGE;

    Bitmap<float, 1> sdf(W, H);
    Bitmap<float, 4> mtsdf(W, H);
    Bitmap<float, 1> render(2 * W, 2 * H);
    switch ((selector >> 4) & 1) {
        case 0: {
            Bitmap<float, 3> msdf(W, H);
            generateMSDF(msdf, shape, projection, range, config);
            distanceSignCorrection(msdf, shape, projection, .5f, FILL_NONZERO);
            renderSDF(render, msdf, 4.0);
            break;
        }
        default: {
            generateMTSDF(mtsdf, shape, projection, range, config);
            distanceSignCorrection(mtsdf, shape, projection, .5f, FILL_ODD);
            renderSDF(render, mtsdf, 4.0);
            break;
        }
    }
    generateSDF(sdf, shape, projection, range, config);
    generatePSDF(sdf, shape, projection, range, config);
    renderSDF(render, sdf, 4.0);
    // Shape exporters (main.cpp -exportshape / -exportsvg).
    FILE *devnull = fopen("/dev/null", "w");
    if (devnull) {
        writeShapeDescription(devnull, shape);
        fclose(devnull);
    }
}

} // namespace fuzzpipe
