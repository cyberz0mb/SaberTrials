#ifndef ST_AVATAR_IMAGE_H
#define ST_AVATAR_IMAGE_H
#include <vector>
#include <string>
struct STAvatarImage { unsigned width=0,height=0; std::vector<unsigned char> rgba; };
bool STAvatarPick(STAvatarImage &image,std::string &error);
void STAvatarReleaseSource(const std::string &home,const std::string &game,const std::string &virtualPath);
bool STCommunityLink(bool lounge);
#endif
