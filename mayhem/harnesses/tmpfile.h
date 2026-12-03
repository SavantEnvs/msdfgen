// Scratch-file helper: libraries that only accept a path (tinyxml2 LoadFile, FreeType FT_New_Face,
// the msdfgen CLI) get the fuzz input written to a fresh mkstemp() file under $TMPDIR (default /tmp).
#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <unistd.h>

namespace fuzztmp {

static std::string tmpdir() {
    const char *d = getenv("TMPDIR");
    return std::string(d && *d ? d : "/tmp");
}

// Returns the path of a new file holding [data, data+size), or "" on failure.
static std::string write(const uint8_t *data, size_t size) {
    std::string path = tmpdir() + "/msdfgen-fuzz-XXXXXX";
    int fd = mkstemp(&path[0]);
    if (fd < 0)
        return std::string();
    size_t off = 0;
    while (off < size) {
        ssize_t n = ::write(fd, data + off, size - off);
        if (n <= 0) {
            close(fd);
            unlink(path.c_str());
            return std::string();
        }
        off += (size_t) n;
    }
    close(fd);
    return path;
}

static uint8_t hash(const uint8_t *data, size_t size) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < size; ++i)
        h = (h ^ data[i]) * 16777619u;
    return (uint8_t) (h ^ (h >> 8) ^ (h >> 16) ^ (h >> 24));
}

} // namespace fuzztmp
