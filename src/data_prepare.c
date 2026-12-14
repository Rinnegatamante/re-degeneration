#include "data_prepare.h"
#include "dtrz.h"
#include "graphics.h"
#include "hud_textures.h"
#include <lzma.h>
#include <openssl/sha.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/apputil.h>
#include <psp2/appmgr.h>
#include <psp2/system_param.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define ROOT "ux0:data/redegeneration/data/files/data-imageon_lightmap_nocompress"
#ifndef RDG_EXTRACT_TEST
#define CACHE ROOT
#else
#define CACHE ROOT "-rdg-test"
#endif
static int exists(const char *path)
{
    SceIoStat s;return sceIoGetstat(path,&s)>=0;
}
static int file_size_matches(const char *path,uint32_t expected)
{
    SceIoStat s;return sceIoGetstat(path,&s)>=0&&SCE_S_ISREG(s.st_mode)&&s.st_size==expected;
}
static void make_dirs(char *path)
{
    for(char *p=path;*p;p++)if(*p=='/'){
        *p=0;sceIoMkdir(path,0777);*p='/';
    }
}
static int extract(const uint8_t *data,const rdg_dtrz_entry *entry,const char *path)
{
    char part[320];int n=snprintf(part,sizeof(part),"%s.part",path);
    if(n<0||(size_t)n>=sizeof(part))return -1;
    make_dirs(part);
    FILE *f=fopen(part,"wb");if(!f)return -1;
    /* The original DTRZ stores LZMA1 streams with a known uncompressed
       length, not necessarily an end marker. The complete archive is pinned
       by SHA-256; bound decoding to the exact declared output length. */
    lzma_filter filters[2]={{LZMA_FILTER_LZMA1,NULL},{LZMA_VLI_UNKNOWN,NULL}};
    lzma_stream s=LZMA_STREAM_INIT;
    lzma_ret rc=lzma_properties_decode(&filters[0],NULL,data+entry->offset,5);
    if(rc==LZMA_OK)rc=lzma_raw_decoder(&s,filters);
    free(filters[0].options);
    s.next_in=data+entry->offset+13;s.avail_in=entry->packed-13;
    uint8_t *buffer=malloc(65536);size_t left=entry->unpacked;
    int ok=rc==LZMA_OK&&buffer;
    while(ok&&left){
        size_t want=left<65536?left:65536;
        s.next_out=buffer;s.avail_out=want;
        size_t before=s.avail_in;
        rc=lzma_code(&s,LZMA_RUN);
        size_t got=want-s.avail_out;
        if(got&&fwrite(buffer,1,got,f)!=got)ok=0;
        left-=got;
        if((rc!=LZMA_OK&&rc!=LZMA_STREAM_END)||(rc==LZMA_STREAM_END&&left)||(!got&&before==s.avail_in))ok=0;
    }
    lzma_end(&s);free(buffer);
    if(fclose(f)!=0)ok=0;
    /* Preserve an existing mismatched file on failed replacement. */
    char backup[320];n=snprintf(backup,sizeof(backup),"%s.rdg-old",path);
    if(n<0||(size_t)n>=sizeof(backup))ok=0;
    if(ok&&exists(path)){
        if(exists(backup)||rename(path,backup)!=0)ok=0;
        else if(rename(part,path)!=0){rename(backup,path);ok=0;}
        else remove(backup);
    }else if(ok&&rename(part,path)!=0)ok=0;
    if(!ok)remove(part);
    return ok?0:-1;
}
int redegen_prepare_data(redegen_apk *apk)
{
    if(exists("ux0:data/redegeneration/noextract"))return 0;
    /* Never use a differently versioned archive as an extraction source. */
    static const unsigned char expected[32]={0x1d,0xe1,0x38,0x96,0xc0,0xf2,0xb1,0x80,0x5d,0x38,0x08,0xe7,0x2d,0x9e,0x95,0xa7,0xf1,0x81,0xb2,0x80,0x5d,0xfc,0x96,0x6d,0x4a,0x60,0x6d,0x13,0x4f,0x77,0x92,0x7e};
    uint8_t *data=NULL;size_t size=0;unsigned char hash[32];
    rdg_dtrz_entry entries[RDG_DTRZ_COUNT];
    if(redegen_apk_read(apk,"assets/main.dz",RDG_DTRZ_SIZE,&data,&size)!=0||!SHA256(data,size,hash)||memcmp(hash,expected,32)||rdg_dtrz_parse(data,size,entries)!=0){
        sceClibPrintf("REDEGEN EXTRACT: unsupported archive; using packed data\n");free(data);return -1;
    }
    char path[300];unsigned missing=0,done=0;uint64_t needed=0;
    for(unsigned i=0;i<RDG_DTRZ_COUNT;i++){
        snprintf(path,sizeof(path),"%s/%.127s",CACHE,entries[i].path);
        if(!file_size_matches(path,entries[i].unpacked)){missing++;needed+=entries[i].unpacked;}
    }
    uint64_t total_space=0,free_space=0;
    if(missing&&sceAppMgrGetDevInfo("ux0:",&total_space,&free_space)>=0&&free_space<needed+1024*1024){
        sceClibPrintf("REDEGEN EXTRACT: insufficient space; using packed data\n");free(data);return -1;
    }
    uint64_t start=sceKernelGetProcessTimeWide();
    int lang=1;sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG,&lang);
    if(missing)redegen_prepare_progress(0,missing,lang);
    for(unsigned i=0;i<RDG_DTRZ_COUNT;i++){
        snprintf(path,sizeof(path),"%s/%.127s",CACHE,entries[i].path);
        if(file_size_matches(path,entries[i].unpacked))continue;
        if(extract(data,entries+i,path)!=0){
            sceClibPrintf("REDEGEN EXTRACT: failed %s; using packed data\n",entries[i].path);free(data);return -1;
        }
        done++;redegen_prepare_progress(done,missing,lang);
    }
    free(data);
    if(missing){FILE *f=fopen(CACHE "/.unpacked","wb");if(f){fputs("main.dz 14552804\n",f);fclose(f);}}
    sceClibPrintf("REDEGEN EXTRACT: %u of %u unpacked, cache verified by size, %llu ms\n",done,(unsigned)RDG_DTRZ_COUNT,(unsigned long long)((sceKernelGetProcessTimeWide()-start)/1000));
    return 0;
}
