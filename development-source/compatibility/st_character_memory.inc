// Included in Rend2 tr_image.cpp after the renderer and GL declarations.
#include "st_character_memory.h"

static bool ST_CharacterImage(const char *name) {
    return !Q_stricmpn(name, "models/players/", 15) ||
           !Q_stricmpn(name, "models/cosmetics/", 17);
}

static unsigned long long ST_AvailableCommit() {
#if defined(_WIN32)
    MEMORYSTATUSEX status = {};
    status.dwLength = sizeof(status);
    if (GlobalMemoryStatusEx(&status))
        return status.ullAvailPageFile;
#endif
    return st_character_memory::unknown;
}

// Avoid entering the fatal zone allocator for another potentially huge
// source image when even the decode may no longer fit. Cache hits precede
// this check. A miss follows the renderer's usual missing-material path.
static bool ST_CanDecodeCharacter(const char *name) {
    if (!ST_CharacterImage(name)) return true;
    if (st_character_memory::edgeLimit(ST_AvailableCommit(), st_character_memory::unknown))
        return true;
    static bool warned = false;
    if (!warned) {
        ri.Printf(PRINT_WARNING, "Rend2: low system memory, skipping new character textures (%s)\n", name);
        warned = true;
    }
    return false;
}

static void ST_FitCharacterImage(const char *name, byte *pixels, int &width, int &height, bool normal) {
    if (!ST_CharacterImage(name) || (width <= 256 && height <= 256)) return;
    unsigned long long video = st_character_memory::unknown;
    GLint kb[4] = {};
    if (glRefConfig.memInfo == MI_NVX)
        qglGetIntegerv(GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX, kb);
    else if (glRefConfig.memInfo == MI_ATI)
        qglGetIntegerv(GL_TEXTURE_FREE_MEMORY_ATI, kb);
    if (kb[0] > 0) video = 1024ull * kb[0];
    const auto commit = ST_AvailableCommit();
    int limit = st_character_memory::edgeLimit(commit, video);
    // A decode can cross the last threshold. Use the buffer we already own.
    if (!limit) limit = 256;
    if (width <= limit && height <= limit) return;
    static int lastLimit = 0;
    if (lastLimit != limit) {
        ri.Printf(PRINT_ALL, "Rend2: limiting new character textures to %d px under memory pressure (%s)\n",
                  limit, name);
        lastLimit = limit;
    }
    st_character_memory::fit(pixels, width, height, limit, normal);
}
