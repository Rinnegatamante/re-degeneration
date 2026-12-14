#include "optional_input.h"
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

void rdg_script_init(rdg_script *s,uint64_t epoch)
{
    memset(s,0,sizeof(*s));s->epoch=epoch;
}

unsigned rdg_script_load(rdg_script *s,FILE *f)
{
    char line[128];
    while(s->count<256&&fgets(line,sizeof(line),f)){
        if(!strchr(line,'\n')&&!feof(f)){
            int c;while((c=fgetc(f))!=EOF&&c!='\n'){}
            continue;
        }
        unsigned at=0,duration=0;
        int x=0,y=0,kind;
        char type[16],when[32],first[32],second[32],last[32];
        int n=sscanf(line,"%31s %15s %31s %31s %31s",when,type,first,second,last);
        if(n<3)continue;
        char *end;
        errno=0;unsigned long long t=strtoull(when,&end,10);
        if(errno||*end||t>0x7fffffffu)continue;
        at=(unsigned)t;
        errno=0;long long a=strtoll(first,&end,0);
        if(errno||*end||a<INT_MIN||a>INT_MAX)continue;
        x=(int)a;
        if(n>=4&&second[0]!='#'){
            errno=0;long long b=strtoll(second,&end,0);
            if(errno||*end||b<INT_MIN||b>INT_MAX)continue;
            y=(int)b;
        }else if(n>=4)n=3;
        if(!strcmp(type,"tap")||!strcmp(type,"stick")){
            if(n<4)continue;
            kind=!strcmp(type,"tap")?RDG_SCRIPT_TAP:RDG_SCRIPT_STICK;
            if(n>=5&&last[0]!='#'){
                errno=0;unsigned long long d=strtoull(last,&end,10);
                if(errno||*end||d>0x7fffffffu)continue;
                duration=(unsigned)d;
            }
        }else if(!strcmp(type,"key")||!strcmp(type,"btn")){
            kind=!strcmp(type,"key")?RDG_SCRIPT_KEY:RDG_SCRIPT_BUTTON;
            duration=n>=4?(unsigned)y:0;
        }else continue;
        if(!duration)duration=120;
        /* Bound timers to keep comparisons unambiguous. Invalid text and
         * out-of-range values are ignored instead of wrapping coordinates. */
        if(duration>0x7fffffffu-at)continue;
        if(kind==RDG_SCRIPT_STICK&&(x<0||x>255||y<0||y>255))continue;
        if(kind==RDG_SCRIPT_TAP&&(x<0||x>=960||y<0||y>=544))continue;
        if(kind==RDG_SCRIPT_KEY&&x<0)continue;
        if(kind==RDG_SCRIPT_BUTTON&&x<0)continue;
        s->events[s->count++]=(rdg_script_event){at,duration,kind,x,y};
    }
    return s->count;
}

void rdg_script_tick(rdg_script *s,rdg_pad *pad,uint64_t now,
    rdg_motion_fn motion,rdg_key_fn key,void *opaque)
{
    if(!s->count)return;
    uint64_t elapsed=now>=s->epoch?(now-s->epoch)/1000:0;
    uint32_t ms=elapsed>UINT32_MAX?UINT32_MAX:(uint32_t)elapsed;
    if(s->contact_active&&s->contact.end<=ms){
        if(s->contact.kind==RDG_SCRIPT_TAP)motion(opaque,15,5,s->contact.x,s->contact.y);
        else key(opaque,s->contact.x,0);
        s->contact_active=0;
    }
    while(s->next<s->count){
        const rdg_script_event *e=&s->events[s->next];
        if(e->at>ms)break;
        uint32_t end=e->duration>UINT32_MAX-ms?UINT32_MAX:ms+e->duration;
        rdg_script_hold hold={end,e->kind,e->x,e->y};
        if(e->kind<RDG_SCRIPT_BUTTON){
            if(s->contact_active)break;
            if(e->kind==RDG_SCRIPT_TAP)motion(opaque,15,4,e->x,e->y);
            else key(opaque,e->x,1);
            s->contact=hold;s->contact_active=1;
        }else{
            for(unsigned i=0;i<8;i++)if(s->holds[i].end<=ms){
                s->holds[i]=hold;break;
            }
        }
        s->next++;
    }
    for(unsigned i=0;i<8;i++){
        const rdg_script_hold *h=&s->holds[i];
        if(h->end<=ms)continue;
        if(h->kind==RDG_SCRIPT_BUTTON)pad->buttons|=(uint32_t)h->x;
        else{pad->lx=(uint8_t)h->x;pad->ly=(uint8_t)h->y;}
    }
}

void rdg_keypad_tick(uint32_t *previous,const rdg_pad *pad,rdg_key_fn key,void *opaque)
{
    static const uint32_t masks[]={0x10,0x40,0x80,0x20,0x4000};
    uint32_t buttons=pad->buttons;
    if(pad->ly<96)buttons|=0x10;
    else if(pad->ly>160)buttons|=0x40;
    if(pad->lx<96)buttons|=0x80;
    else if(pad->lx>160)buttons|=0x20;
    for(unsigned i=0;i<5;i++){
        unsigned down=(buttons&masks[i])!=0;
        if(down!=((*previous>>i)&1u)){
            *previous^=1u<<i;
            key(opaque,204+(int)i,(int)down);
        }
    }
}

unsigned rdg_keypad_patch(unsigned char *image)
{
    static const unsigned char signature[]={0x20,0x73,0x00,0x28,0x07,0xd0};
    if(memcmp(image+0x8b37a,signature,sizeof(signature)))return 0;
    static const struct {unsigned offset;unsigned char original[2];} sites[]={
        {0x8b37e,{0x07,0xd0}}, {0x548be,{0x98,0x47}}, {0x548a6,{0x98,0x47}}
    };
    unsigned count=0;
    for(unsigned i=0;i<3;i++)if(!memcmp(image+sites[i].offset,sites[i].original,2)){
        image[sites[i].offset]=0;image[sites[i].offset+1]=0xbf;count++;
    }
    return count;
}
