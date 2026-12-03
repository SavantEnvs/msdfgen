// Fuzz the msdfgen command-line program (main.cpp, compiled with -Dmain=msdfgen_main) on its
// -varfont input: "<font file>?<axis>=<value>&..." <char>. This is the only route into main.cpp's
// loadVarFont (axis-string parsing, setFontVariationAxis by tag and by name) and the CLI's full
// load -> color -> generate -> error-correct -> write pipeline.
// Input: bytes up to the first '\n' = the axis query after '?'; the remaining bytes = the font file.
// The output image goes to a scratch file under $TMPDIR.
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <unistd.h>
#include "tmpfile.h"

int msdfgen_main(int argc, const char *const *argv);

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    const uint8_t *nl = (const uint8_t *) memchr(data, '\n', size);
    size_t qlen = nl ? (size_t) (nl - data) : 0;
    const uint8_t *font = nl ? nl + 1 : data;
    size_t fontLen = size - (font - data);

    std::string fontPath = fuzztmp::write(font, fontLen);
    if (fontPath.empty())
        return 0;
    std::string outPath = fontPath + ".bmp";
    std::string spec = fontPath + "?" + std::string((const char *) data, qlen);

    const char *argv[] = {
        "msdfgen", "mtsdf", "-varfont", spec.c_str(), "65",
        "-size", "16", "16", "-autoframe", "-pxrange", "2",
        "-o", outPath.c_str(), "-format", "bmp", NULL
    };
    msdfgen_main((int) (sizeof(argv) / sizeof(*argv)) - 1, argv);

    unlink(outPath.c_str());
    unlink(fontPath.c_str());
    return 0;
}
