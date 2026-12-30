// Render a single keyboard or picker tile at the full artwork resolution.
int emojiBytes=0;
const int emoji=stemoji::match(text,emojiBytes);
if(emoji>=0 && !text[emojiBytes]){
    const float h=17.f*scale,w=h*aspect;
    if(!color)return w;
    if(miss || !entry.shader){
        const unsigned char *source=stemoji::tile(emoji);
        if(!source)return 0;
        std::vector<byte> rgba(stemoji::side*stemoji::side*4);
        for(size_t i=0;i<rgba.size();i+=4){
            const unsigned a=source[i+3];
            rgba[i+3]=(byte)a;
            if(a)for(int c=0;c<3;c++)rgba[i+c]=(byte)std::min(255u,(source[i+2-c]*255u+a/2)/a);
        }
        entry.text=text;entry.language=language;
        entry.shader=re->ST_ChatUpload(32+slot,stemoji::side,stemoji::side,rgba.data());
    }
    entry.used=++stMenuFontClock;
    if(!entry.shader)return 0;
    const vec4_t tint={1,1,1,color[3]};
    re->SetColor(tint);re->DrawStretchPic(x,y,w,h,0,0,1,1,entry.shader);re->SetColor(nullptr);
    return w;
}
