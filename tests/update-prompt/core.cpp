#include "../../development-source/update-prompt/st_update_core.h"
#include <cstdio>
#define CHECK(x) do { if (!(x)) { std::printf("FAILED line %d: %s\n", __LINE__, #x); return 1; } } while (0)
using namespace stupdate;
int main() {
    State s;
    message(s, "none", 0); CHECK(s.page == Page::None);
    message(s, "available\t2.0\t1.21\t104857600\t- One\x1f- ^1Two\x1f\x1f", 0);
    CHECK(s.page == Page::Available && s.offered && s.version == "2.0" && s.notes.size() == 2 && s.notes[1] == "- 1Two");
    message(s, "progress\t50", 0); CHECK(s.received == 0);          // not asked for yet
    begin(s, 1000);
    message(s, "progress\t10485760", 2000);
    CHECK(fraction(s) > .099f && fraction(s) < .101f && remaining(s) == "10 sec left" && megabytes(s.received) == "10");
    message(s, "progress\t99999999999", 2100); CHECK(s.received == s.size);
    message(s, "progress\t5", 2200); CHECK(s.received == s.size);     // never runs backwards
    message(s, "checked", 2300); CHECK(s.checked && !s.quit);
    message(s, "permission", 2300); CHECK(s.page == Page::Permission);
    message(s, "cancelled", 2300); CHECK(s.page == Page::Available);
    begin(s, 3000); message(s, "error\tNo space", 3000); CHECK(s.page == Page::Error && s.message == "No space");
    begin(s, 3000); lost(s); CHECK(s.page == Page::Error && !s.offered);
    State f; message(f, "failed\t2.0\t1.21", 0); message(f, "available\t2.0\t1.21\t10\tx", 0);
    CHECK(f.page == Page::Failed && f.offered);
    begin(f, 0); message(f, "quit", 0); CHECK(f.quit && f.page == Page::Restarting); lost(f); CHECK(f.page == Page::Restarting);
    State bad; for (const char* line : {"", "available\t2.0", "progress", "error", "installed\t1", "\t\t\t"}) message(bad, line, 0);
    CHECK(bad.page == Page::None);
    CHECK(megabytes(1572864) == "1.5" && megabytes(0) == "0.0" && ease(0) == 0 && ease(2) == 1);
    std::puts("Passed: update prompt messages, progress and bad input.");
}
