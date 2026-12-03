// Fuzz msdfgen's shape-description text parser (core/shape-description.cpp, the format the CLI reads
// with -shapedesc / -stdin / -defineshape), then drive the parsed Shape through the generator pipeline.
// Input: byte 0 = pipeline variant selector, the rest = the shape description (NUL-terminated copy:
// readShapeDescription(const char *) reads a C string).
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include "msdfgen.h"
#include "pipeline.h"

using namespace msdfgen;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 1)
        return 0;
    uint8_t selector = data[0];
    std::vector<char> text(data + 1, data + size);
    text.push_back('\0');

    Shape shape;
    bool colorsSpecified = false;
    if (readShapeDescription(text.data(), shape, &colorsSpecified))
        fuzzpipe::run(shape, colorsSpecified, selector);

    // The FILE * overload (used for -shapedesc files and -stdin) shares the grammar but reads via stdio.
    if (size > 1) {
        FILE *f = fmemopen((void *) (data + 1), size - 1, "r");
        if (f) {
            Shape shape2;
            bool colors2 = false;
            readShapeDescription(f, shape2, &colors2);
            fclose(f);
        }
    }
    return 0;
}
