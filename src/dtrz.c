#include "dtrz.h"
#include <string.h>
#include <stdio.h>
static unsigned le16(const uint8_t *p){return p[0]|((unsigned)p[1]<<8);}
static uint32_t le32(const uint8_t *p){return le16(p)|((uint32_t)le16(p+2)<<16);}
static int valid_component_path(const char *s,int directory)
{
    size_t n=0;
    for(;*s;s++){
        unsigned c=(unsigned char)*s;
        if(c=='\\'&&directory){if(!n)return 0;n=0;continue;}
        if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='.'||c=='-'))return 0;
        if(!n&&c=='.')return 0;
        n++;
    }
    return n!=0;
}
int rdg_dtrz_parse(const uint8_t *data,size_t size,rdg_dtrz_entry out[RDG_DTRZ_COUNT])
{
    const char *names[47],*dirs[35]={""};
    if(!data||!out||size!=RDG_DTRZ_SIZE||memcmp(data,"DTRZ",4)||le16(data+4)!=47||le16(data+6)!=35||data[8])return -1;
    size_t p=9;
    for(unsigned i=0;i<81;i++){
        const uint8_t *end=memchr(data+p,0,size-p);
        if(!end||end==data+p||(size_t)(end-(data+p))>=128)return -1;
        const char *s=(const char *)data+p;
        if(!valid_component_path(s,i>=47))return -1;
        if(i<47)names[i]=s;else dirs[i-46]=s;
        p=(size_t)(end-data)+1;
    }
    size_t table=p+47*6+4;
    if(table+47*16>size||le16(data+table-4)!=1||le16(data+table-2)!=47)return -1;
    uint64_t total=0;uint32_t previous=0;
    for(unsigned i=0;i<47;i++){
        const uint8_t *r=data+p+i*6,*e=data+table+i*16;
        unsigned dir=le16(r),file=le16(r+2);
        uint32_t off=le32(e),len=le32(e+4),next=i<46?le32(e+16):(uint32_t)size;
        if(dir>=35||file!=i||le16(r+4)!=65535||le32(e+8)!=len||le32(e+12)!=512||!len||len>16*1024*1024||off<table+47*16||off<previous||next<=off||next>size||next-off<14)return -1;
        if(data[off]!=0x5d||le32(data+off+1)!=65536||le32(data+off+5)!=len||le32(data+off+9))return -1;
        int n=snprintf(out[i].path,sizeof(out[i].path),"%s%s%s",dirs[dir],dir?"/":"",names[file]);
        if(n<0||(size_t)n>=sizeof(out[i].path))return -1;
        for(char *s=out[i].path;*s;s++)if(*s=='\\')*s='/';
        for(unsigned j=0;j<i;j++)if(!strcmp(out[i].path,out[j].path))return -1;
        out[i].offset=off;out[i].packed=next-off;out[i].unpacked=len;total+=len;previous=next;
    }
    return total==57976257u?0:-1;
}
