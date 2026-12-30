"""Exercise the staged renderer's transition clear and mapped uniform flush without a game window."""
import argparse
from pathlib import Path
import subprocess
import tempfile


def function(path, name):
    source = path.read_text()
    i = source.index(name)
    end = source.index("\n}", i) + 2
    return source[i:end]


def run(engine, output):
    renderer = engine / "codemp/rd-rend2"
    cpp = """
#include <cmath>
#include <cstdio>
using vec4_t = float[4];
constexpr int GL_COLOR = 0, GL_UNIFORM_BUFFER = 1;
struct { struct { int time; } refdef; } backEnd;
struct gpuFrame_t { int uboMapBase, uboWriteOffset; };
int clearCount, flushCount, unmapCount, failures, expectedSize;
float shade;
void qglClearBufferfv(int kind, int target, const float *v) {
    if (kind != GL_COLOR || target != 0 || v[0] != v[1] || v[0] != v[2] || v[3] != 1.f) ++failures;
    if (v[0] < 0.f || v[0] > .05f || (clearCount && shade != v[0])) ++failures;
    shade = v[0];
    ++clearCount;
}
void qglFlushMappedBufferRange(int target, int offset, int size) {
    if (target != GL_UNIFORM_BUFFER || offset != 0 || size != expectedSize) ++failures;
    ++flushCount;
}
void qglUnmapBuffer(int target) { if (target != GL_UNIFORM_BUFFER) ++failures; ++unmapCount; }
"""
    cpp += function(renderer / "tr_backend.cpp", "static void RB_Hyperspace(") + "\n"
    cpp += function(renderer / "tr_vbo.cpp", "void RB_EndConstantsUpdate(") + "\n"
    cpp += """
int main() {
    for (int ms = 0; ms < 2048; ++ms) { backEnd.refdef.time = ms; RB_Hyperspace(); }
    for (int i = 0; i < 64; ++i) {
        const int base = i * 2048;
        expectedSize = 128 + (i + 1) * 256;
        const gpuFrame_t frame{base, base + expectedSize};
        RB_EndConstantsUpdate(&frame);
    }
    std::printf("%d transition clears, shade %.3f; %d uniform flushes; %d errors.\\n",
                clearCount, shade, flushCount, failures);
    return failures || clearCount != 2048 || flushCount != 64 || unmapCount != 64;
}
"""
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output) as temporary:
        directory = Path(temporary)
        (directory / "test.cpp").write_text(cpp)
        (directory / "CMakeLists.txt").write_text(
            "cmake_minimum_required(VERSION 3.20)\nproject(transition LANGUAGES CXX)\n"
            "add_executable(check_transition test.cpp)\nenable_testing()\n"
            "add_test(NAME transition COMMAND check_transition)\n")
        build = directory / "build"
        subprocess.run(["cmake", "-S", str(directory), "-B", str(build)], check=True)
        subprocess.run(["cmake", "--build", str(build), "--config", "Release"], check=True)
        subprocess.run(["ctest", "--test-dir", str(build), "-C", "Release", "-V"], check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("engine", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    run(args.engine.resolve(), args.output.resolve())
