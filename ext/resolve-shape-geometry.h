
#pragma once

#include "../core/Shape.h"

#ifdef MSDFGEN_USE_SKIA

namespace msdfgen {

/// Resolves any intersections within the shape by subdividing its contours using the Skia library and makes sure its contours have a consistent winding.
/// BEWARE: Currently, only FILL_NONZERO and FILL_ODD are supported as fillRule, fails returning false for the others!
bool resolveShapeGeometry(Shape &shape, FillRule fillRule = FILL_NONZERO);

}

#endif
