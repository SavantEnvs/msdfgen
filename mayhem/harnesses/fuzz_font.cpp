// Fuzz msdfgen's font import (ext/import-font.cpp over FreeType): loadFontData, glyph count,
// metrics, whitespace widths, kerning, variable-font axis listing/setting and glyph outline
// decomposition into a Shape, which is then driven through the generator pipeline.
// The FreeType library handle is created once and is read-only across inputs; every font face is
// created from and destroyed with its own input.
#include <cstdint>
#include <vector>
#include "msdfgen.h"
#include "msdfgen-ext.h"
#include "pipeline.h"
#include "tmpfile.h"

using namespace msdfgen;

static FreetypeHandle *ft = NULL;

extern "C" int LLVMFuzzerInitialize(int *, char ***) {
    ft = initializeFreetype();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (!ft || size > 0x7fffffff)
        return 0;
    // loadFontData requires the buffer to outlive the font: keep a private copy.
    std::vector<byte> buf(data, data + size);
    FontHandle *font = loadFontData(ft, buf.data(), (int) buf.size());
    if (!font)
        return 0;
    uint8_t selector = fuzztmp::hash(data, size);

    FontMetrics metrics;
    getFontMetrics(metrics, font, FONT_SCALING_EM_NORMALIZED);
    double spaceAdv = 0, tabAdv = 0;
    getFontWhitespaceWidth(spaceAdv, tabAdv, font, FONT_SCALING_EM_NORMALIZED);
    unsigned glyphCount = 0;
    getGlyphCount(glyphCount, font);
    double kern = 0;
    getKerning(kern, font, 'A', 'V', FONT_SCALING_EM_NORMALIZED);

#ifndef MSDFGEN_DISABLE_VARIABLE_FONTS
    std::vector<FontVariationAxis> axes;
    if (listFontVariationAxes(axes, ft, font) && !axes.empty()) {
        const FontVariationAxis &axis = axes[selector % axes.size()];
        double t = (selector & 1) ? axis.minValue : axis.maxValue;
        setFontVariationAxis(ft, font, axis.tag, t);
        if (axis.name)
            setFontVariationAxis(ft, font, axis.name, .5 * (axis.minValue + axis.maxValue));
    }
#endif

    Shape shape;
    double advance = 0;
    bool loaded = loadGlyph(shape, font, (unicode_t) 'A', FONT_SCALING_EM_NORMALIZED, &advance);
    for (unsigned i = 0; !loaded && i < glyphCount && i < 4; ++i) {
        shape = Shape();
        loaded = loadGlyph(shape, font, GlyphIndex(i), FONT_SCALING_EM_NORMALIZED, &advance);
    }
    if (loaded)
        fuzzpipe::run(shape, false, selector);

    destroyFont(font);
    return 0;
}
