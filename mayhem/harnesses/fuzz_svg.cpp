// Fuzz msdfgen's SVG import (ext/import-svg.cpp: tinyxml2 document walk, viewBox parsing and the
// path "d" parser buildShapeFromSvgPath), through both public loadSvgShape overloads, then drive the
// imported Shape through the generator pipeline. loadSvgShape only takes a file name, so the input
// is written to a scratch file.
#include <cstdint>
#include <string>
#include <unistd.h>
#include "msdfgen.h"
#include "msdfgen-ext.h"
#include "pipeline.h"
#include "tmpfile.h"

using namespace msdfgen;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    std::string path = fuzztmp::write(data, size);
    if (path.empty())
        return 0;
    uint8_t selector = fuzztmp::hash(data, size);

    Shape shape;
    Shape::Bounds viewBox = { 0, 0, 0, 0 };
    int flags = loadSvgShape(shape, viewBox, path.c_str());
    if (flags & SVG_IMPORT_SUCCESS_FLAG)
        fuzzpipe::run(shape, false, selector);

    // Legacy overload: picks one <path> by index and reports the document dimensions.
    Shape shape2;
    Vector2 dims;
    if (loadSvgShape(shape2, path.c_str(), selector & 1, &dims))
        shape2.validate();

    unlink(path.c_str());
    return 0;
}
