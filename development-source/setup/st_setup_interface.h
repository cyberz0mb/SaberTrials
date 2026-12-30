#pragma once

namespace interfacePreview {
enum class Part { None, Chat, Hud, Portrait, Console };
Part current();
float number(const char *name,float fallback);
void drawChat(int elapsed);
void drawSampleHud();
void drawSampleTraining();
float chatBottom(float requested, bool preview);
void drawConsole(float opacity,bool overlay);
}
