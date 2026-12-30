#pragma once
namespace stdlc {
enum Request { Open=780, Row, Conflict, Change, Close, Resume, CheckFile, CheckProgress, ConflictPartner, ClearSelection, AddSelection };
enum State { Enabled, Disabled, Removed, Unmounted };
enum Action { Toggle, Shelve, Restore, Recycle };
enum Group { All, Weapons, Models, Maps, Mods, Materials, Audio, Interface, Other, Groups };
static const char* const groupNames[]={"All DLC","Weapons & Hilts","Models","Maps","Mods","Textures & FX","Audio & Music","Interface","Other"};
static const char* const states[]={"Enabled","Disabled","Removed","Unmounted"};
}
