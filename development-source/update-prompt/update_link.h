/* The menu's end of SaberTrialsUpdate.exe. Nothing here waits, so it can run every frame. */
#ifndef ST_UPDATE_LINK_H
#define ST_UPDATE_LINK_H
#include <string>
namespace updateLink {
bool start();                    // false when the updater is missing
bool read(std::string& line);    // one complete line, or false
void send(const char* line);
bool ended();                    // the updater has closed and everything it sent was read
void stop();
}
#endif
