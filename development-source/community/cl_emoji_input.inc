#include "qcommon/st_emoji.h"
void ST_ChatInsertEmoji(int index){
    std::string text=chatField.buffer;
    size_t cursor=chatField.cursor;
    if(!stemoji::insert(text,cursor,index,ST_ChatTextLimit(),kg.key_overstrikeMode!=qfalse))return;
    Q_strncpyz(chatField.buffer,text.c_str(),sizeof(chatField.buffer));
    chatField.cursor=int(cursor);
}
