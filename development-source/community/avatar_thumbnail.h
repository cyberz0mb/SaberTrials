/* A 16x16 BC1 portrait fits in one legacy userinfo value, including Base clients. */
#ifndef ST_AVATAR_THUMBNAIL_H
#define ST_AVATAR_THUMBNAIL_H
#include <string.h>
#define ST_FACE_CHARS 172
static const char stFaceAlphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
static unsigned STFace565(const unsigned char *p) {return ((p[0]>>3)<<11)|((p[1]>>2)<<5)|(p[2]>>3);}
static void STFacePalette(unsigned a,unsigned b,unsigned char pal[4][3]) {
    unsigned n,k;
    for(n=0;n<2;n++) {
        unsigned c=n?b:a;
        pal[n][0]=(unsigned char)(((c>>11)*255+15)/31);
        pal[n][1]=(unsigned char)((((c>>5)&63)*255+31)/63);
        pal[n][2]=(unsigned char)(((c&31)*255+15)/31);
    }
    for(k=0;k<3;k++){pal[2][k]=(2*pal[0][k]+pal[1][k])/3;pal[3][k]=(pal[0][k]+2*pal[1][k])/3;}
}
static void STFaceEncode(const unsigned char rgb[768],char wire[ST_FACE_CHARS]) {
    unsigned char blocks[128];
    unsigned bx,by,i,j,k,pos=0,n=0,count=0,bits=0;
    for(by=0;by<16;by+=4)for(bx=0;bx<16;bx+=4) {
        unsigned char pal[4][3];const unsigned char *pixel[16];
        unsigned a=0,b=0,best=0,indices=0;
        for(i=0;i<16;i++)pixel[i]=rgb+3*((by+i/4)*16+bx+i%4);
        for(i=0;i<16;i++)for(j=0;j<i;j++){
            unsigned d=0;for(k=0;k<3;k++){int v=pixel[i][k]-pixel[j][k];d+=v*v;}
            if(d>best){best=d;a=i;b=j;}
        }
        a=STFace565(pixel[a]);b=STFace565(pixel[b]);STFacePalette(a,b,pal);
        for(i=0;i<16;i++){
            unsigned nearest=0;best=~0u;
            for(j=0;j<4;j++){unsigned d=0;for(k=0;k<3;k++){int v=pixel[i][k]-pal[j][k];d+=v*v;}
                if(d<best){best=d;nearest=j;}}
            indices|=nearest<<(2*i);
        }
        blocks[pos++]=(unsigned char)a;blocks[pos++]=(unsigned char)(a>>8);
        blocks[pos++]=(unsigned char)b;blocks[pos++]=(unsigned char)(b>>8);
        for(i=0;i<4;i++)blocks[pos++]=(unsigned char)(indices>>(8*i));
    }
    for(i=0;i<128;i++){bits=(bits<<8)|blocks[i];count+=8;while(count>=6){count-=6;wire[n++]=stFaceAlphabet[(bits>>count)&63];}}
    if(count)wire[n++]=stFaceAlphabet[(bits<<(6-count))&63];
    wire[n]=0;
}
static int STFaceDecode(const char *wire,unsigned char rgb[768]) {
    unsigned char blocks[128],pal[4][3];
    unsigned i,k,pos=0,n=0,bits=0,count=0,by,bx;
    if(!wire||strlen(wire)!=ST_FACE_CHARS-1)return 0;
    for(i=0;wire[i];i++){const char* p=strchr(stFaceAlphabet,wire[i]);if(!p)return 0;
        bits=(bits<<6)|(unsigned)(p-stFaceAlphabet);count+=6;
        if(count>=8){count-=8;blocks[n++]=(unsigned char)(bits>>count);}}
    if(n!=128||(bits&3))return 0;
    for(by=0;by<16;by+=4)for(bx=0;bx<16;bx+=4){
        unsigned indices=0;
        STFacePalette(blocks[pos]|(blocks[pos+1]<<8),blocks[pos+2]|(blocks[pos+3]<<8),pal);pos+=4;
        for(k=0;k<4;k++)indices|=(unsigned)blocks[pos++]<<(8*k);
        for(i=0;i<16;i++)memcpy(rgb+3*((by+i/4)*16+bx+i%4),pal[(indices>>(2*i))&3],3);
    }
    return 1;
}
#endif
