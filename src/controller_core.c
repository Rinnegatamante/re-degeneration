#include "controller_core.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { START=8, UP=16, RIGHT=32, DOWN=64, LEFT=128,
       L=0x500, R=0xa00, TRIANGLE=0x1000, CIRCLE=0x2000, CROSS=0x4000 };

void rdg_controller_init(rdg_controller *s,uint64_t now)
{
    memset(s,0,sizeof(*s));s->gesture=-1;s->last_us=now;
}
float rdg_stick_direction(int x,int y,float *dx,float *dy)
{
    float fx=(x-128)/127.0f,fy=(y-128)/127.0f;
    fx=fmaxf(-1.0f,fminf(1.0f,fx));fy=fmaxf(-1.0f,fminf(1.0f,fy));
    float length=sqrtf(fx*fx+fy*fy);
    if(length<0.25f)return 0; /* The reference leaves output slots unchanged. */
    *dx=fx/length;*dy=fy/length;
    return fminf(1.0f,(length-0.25f)/0.75f);
}
static const redegen_hud_button *find(const redegen_hud_button *hud,size_t n,int kind,int key)
{
    for(size_t i=0;i<n;i++)if(hud[i].kind==kind&&hud[i].key==key)return hud+i;
    return NULL;
}
static const redegen_hud_button *find_side(const redegen_hud_button *hud,size_t n,int right)
{
    for(size_t i=0;i<n;i++)if(hud[i].kind==1&&hud[i].key==15&&
        ((hud[i].x+hud[i].w/2>479)==right))return hud+i;
    return NULL;
}
static int tap(rdg_controller *s,int x,int y,uint64_t due)
{
    for(unsigned i=0;i<8;i++)if(!s->taps[i].state){
        s->taps[i]=(rdg_tap){1,x,y,due};return 1;
    }
    return 0;
}
static void tap_hud(rdg_controller *s,const redegen_hud_button *b,uint64_t due)
{if(b)tap(s,b->x+b->w/2,b->y+b->h/2,due);}
static void finish_taps(rdg_controller *s,uint64_t ms,rdg_motion_fn emit,void *o)
{
    for(unsigned i=0;i<8;i++){
        rdg_tap *t=s->taps+i;
        if(t->state==1&&ms>=t->due){
            t->state=2;t->due=ms+90;emit(o,40+i,4,t->x,t->y);
        }else if(t->state==2&&ms>=t->due){
            emit(o,40+i,5,t->x,t->y);t->state=0;
        }
    }
}
static void release_stick(rdg_controller *s,rdg_motion_fn emit,void *o)
{
    if(s->stick_active)emit(o,16,5,s->stick_x,s->stick_y);
    s->stick_active=0;
}
static void fire_release(rdg_controller *s,rdg_motion_fn emit,void *o)
{
    if(s->fire)emit(o,48,5,s->fire_x,s->fire_y);
    s->fire=0;
}
static void fire_press(rdg_controller *s,int x,int y,rdg_motion_fn emit,void *o)
{
    s->fire=1;s->fire_x=x;s->fire_y=y;emit(o,48,4,x,y);
}
static void fallback(rdg_controller *s,uint32_t buttons,uint32_t pressed,uint32_t released,
    const rdg_draw_prompt *drawn,size_t n,uint64_t ms,rdg_motion_fn emit,void *o)
{
    static const struct {uint32_t buttons;int icon,count,xy[3][2];} bindings[]={
        {L,4,2,{{826,467},{38,65}}},
        {CIRCLE,1,3,{{899,268},{34,506},{935,30}}},
        {START,6,1,{{32,30}}}
    };
    for(unsigned i=0;i<3;i++){
        rdg_contact *c=s->fallback+i;
        int held=!!(buttons&bindings[i].buttons),found=0,x=0,y=0;
        if(held)for(size_t k=0;k<n;k++)if(drawn[k].icon==bindings[i].icon){
            if(drawn[k].x>=0){found=1;x=drawn[k].x;y=drawn[k].y;}break;
        }
        if(found){
            if(!c->active)emit(o,17+i,4,x,y);
            else if(x!=c->x||y!=c->y)emit(o,17+i,6,x,y);
            c->active=1;c->x=x;c->y=y;
        }else if(c->active){
            emit(o,17+i,5,c->x,c->y);c->active=0;
        }
        unsigned aux=held&&!found;
        if(aux!=c->aux){
            for(int j=0;j<bindings[i].count;j++)emit(o,20+i*4+j,aux?4:5,
                bindings[i].xy[j][0],bindings[i].xy[j][1]);
            c->aux=aux;
        }
    }
    if(pressed&R){s->aim=1;s->aim_started=ms;tap(s,899,373,ms);}
    if((released&R)&&s->aim){
        uint64_t due=s->aim_started+250;tap(s,899,268,due>ms?due:ms);s->aim=0;
    }
    if(pressed&CROSS){
        if(s->aim)fire_press(s,899,373,emit,o);
        else{
            tap(s,899,373,ms);tap(s,920,508,ms);tap(s,918,65,ms);tap(s,899,268,ms);
        }
    }
    if(s->fire&&(!(buttons&CROSS)||!s->aim))fire_release(s,emit,o);
}
static int focus_before(const redegen_hud_button *a,const redegen_hud_button *b)
{return a->y<b->y||(a->y==b->y&&a->x<b->x);}
static int menu_tick(rdg_controller *s,const rdg_pad *pad,uint32_t pressed,
    const redegen_hud_button *hud,size_t n,uint64_t ms,
    rdg_motion_fn emit,rdg_focus_fn focus,void *o)
{
    const redegen_hud_button *menu[24];int count=0;
    for(size_t i=0;i<n&&count<24;i++)if(hud[i].kind==4){
        int j=count++;
        while(j>0&&focus_before(hud+i,menu[j-1])){menu[j]=menu[j-1];--j;}
        menu[j]=hud+i;
    }
    if(!count){
        if(s->focus_active){s->focus_active=0;focus(o,0,0,0,0);}
        return 0;
    }
    uint32_t hash=count;
    for(int i=0;i<count;i++){
        const redegen_hud_button *b=menu[i];
        hash=hash*31u+(uint32_t)b->x*7u+(uint32_t)b->y*131u+(uint32_t)b->w*17u+(uint32_t)b->h;
    }
    int index=0,keep=s->focus_active;
    if(s->focus_changed&&hash!=s->focus_hash){s->focus_changed=0;keep=0;}
    else if(s->focus_changed&&ms>s->focus_changed)s->focus_changed=0;
    if(keep)for(int i=0;i<count;i++)
        if(abs(menu[i]->x+menu[i]->w/2-s->focus_x)<=8&&abs(menu[i]->y+menu[i]->h/2-s->focus_y)<=8)index=i;
    s->focus_active=1;
    int dir=0;
    if((pad->buttons&UP)||pad->ly<64)dir=1;
    else if((pad->buttons&DOWN)||pad->ly>192)dir=2;
    else if((pad->buttons&LEFT)||pad->lx<64)dir=3;
    else if((pad->buttons&RIGHT)||pad->lx>192)dir=4;
    if(dir&&(dir!=s->focus_direction||ms>=s->focus_repeat)){
        s->focus_repeat=ms+(dir==s->focus_direction?120:350);
        if(dir==1)index=(index+count-1)%count;
        if(dir==2)index=(index+1)%count;
        if(dir>=3)tap_hud(s,find(hud,n,2,dir-1),ms);
    }else if(!dir&&s->focus_direction)s->focus_repeat=ms+350;
    s->focus_direction=dir;
    const redegen_hud_button *b=menu[index];
    s->focus_x=b->x+b->w/2;s->focus_y=b->y+b->h/2;
    focus(o,b->x,b->y,b->w,b->h);
    if(pressed&CROSS)tap_hud(s,b,ms);
    if(pressed&CIRCLE)tap_hud(s,find(hud,n,2,5),ms);
    if(pressed&(CROSS|CIRCLE)){s->focus_changed=ms+3000;s->focus_hash=hash;}
    release_stick(s,emit,o);
    return 1;
}
static int action_tick(rdg_controller *s,const rdg_pad *pad,uint32_t pressed,uint32_t released,
    const redegen_hud_button *hud,size_t n,uint64_t ms,rdg_motion_fn emit,void *o)
{
    const redegen_hud_button *b=NULL;
    if(pressed&CROSS){
        if(s->aim&&(b=find(hud,n,1,0)))fire_press(s,b->x+b->w/2,b->y+b->h/2,emit,o);
        else{
            b=find(hud,n,3,2);if(!b)b=find(hud,n,3,0);if(!b)b=find(hud,n,2,4);
            if(!b){
                unsigned actions=0;
                for(int k=5;k<=8;k++){const redegen_hud_button *p=find(hud,n,1,k);if(p){b=p;actions++;}}
                if(actions!=1)b=NULL;
            }
            if(!b)b=find(hud,n,1,0);
            if(!b)b=find(hud,n,2,3);
            tap_hud(s,b,ms);
        }
    }
    if(s->fire&&(!(pad->buttons&CROSS)||!s->aim))fire_release(s,emit,o);
    if(pressed&CIRCLE){
        b=find(hud,n,3,3);if(!b)b=find(hud,n,2,5);if(!b)b=find(hud,n,1,16);if(!b)b=find_side(hud,n,1);
        tap_hud(s,b,ms);
    }
    if(pressed&L){b=find(hud,n,1,3);if(!b)b=find(hud,n,2,2);tap_hud(s,b,ms);}
    if(pressed&R){
        b=find(hud,n,2,3);
        if(b)tap_hud(s,b,ms);
        else if((b=find(hud,n,1,0))){tap_hud(s,b,ms);s->aim=1;s->aim_started=ms;}
    }
    if((released&R)&&s->aim){
        s->aim=0;s->aim_exit=1;s->aim_due=s->aim_started+250;
        if(s->aim_due<ms)s->aim_due=ms;
    }
    if(s->aim_exit&&ms>=s->aim_due){
        b=find(hud,n,1,16);
        if(b){tap_hud(s,b,ms);s->aim_exit=0;}
        else if(ms>s->aim_due+600)s->aim_exit=0;
    }
    if(pressed&START){b=find_side(hud,n,0);if(!b)b=find(hud,n,1,15);tap_hud(s,b,ms);}
    int gui=0,player=0;
    for(int k=0;k<4;k++){gui|=find(hud,n,2,k)!=NULL;player|=find(hud,n,1,k+5)!=NULL;}
    if(gui||player){
        static const uint32_t dirs[]={UP,DOWN,LEFT,RIGHT};
        for(int k=0;k<4;k++)if(pressed&dirs[k])tap_hud(s,find(hud,n,gui?2:1,gui?k:k+5),ms);
        release_stick(s,emit,o);return 1;
    }
    return 0;
}
static void start_gesture(rdg_controller *s,rdg_motion_fn emit,void *o)
{
    release_stick(s,emit,o);s->gesture=0;
}
static int gesture_tick(rdg_controller *s,const rdg_pad *pad,int triangle,uint64_t now,rdg_motion_fn emit,void *o)
{
    static const int y[]={420,448,476,500,520};
    int down=!!(pad->buttons&DOWN)||pad->ly>200;
    if(triangle&&s->gesture<0)start_gesture(s,emit,o);
    if(s->gesture>=0){
        if(s->gesture<5){
            emit(o,16,s->gesture==0?4:6,106,y[s->gesture]);s->gesture++;
            return 1;
        }
        emit(o,16,5,106,520);s->gesture=-1;
    }
    if(down&&!s->down_held){
        s->down_held=1;
        if(s->last_down&&now-s->last_down<=300000){
            s->last_down=0;start_gesture(s,emit,o);
            emit(o,16,4,106,420);s->gesture=1;return 1;
        }
        s->last_down=now;
    }else if(!down)s->down_held=0;
    return 0;
}
static void stick_tick(rdg_controller *s,const rdg_pad *pad,float dt,rdg_motion_fn emit,void *o)
{
    float dx=0,dy=0,rx=0,ry=0;
    float mag=rdg_stick_direction(pad->lx,pad->ly,&dx,&dy);
    float right=rdg_stick_direction(pad->rx,pad->ry,&rx,&ry);
    if(right>mag){dx=rx;dy=ry;mag=right;}
    int x=!!(pad->buttons&RIGHT)-!!(pad->buttons&LEFT);
    int y=!!(pad->buttons&DOWN)-!!(pad->buttons&UP);
    if(x||y){float d=sqrtf(x*x+y*y);dx=x/d;dy=y/d;mag=1.0f;}
    if(!mag){
        if(s->stick_active)emit(o,16,5,106,436);
        s->stick_active=0;return;
    }
    if(!s->stick_active){
        s->stick_active=1;s->stick_fx=106;s->stick_fy=436;
        s->stick_x=106;s->stick_y=436;emit(o,16,4,106,436);
    }
    float tx=106+(mag*dx)*58,ty=436+(mag*dy)*58;
    float vx=tx-s->stick_fx,vy=ty-s->stick_fy,d=sqrtf(vx*vx+vy*vy);
    float step=fminf(dt,50.0f)*0.75f;
    if(step>=d){s->stick_fx=tx;s->stick_fy=ty;}
    else if(d>0){s->stick_fx+=(vx*step)/d;s->stick_fy+=(vy*step)/d;}
    int nx=(int)lroundf(s->stick_fx),ny=(int)lroundf(s->stick_fy);
    if(nx!=s->stick_x||ny!=s->stick_y){s->stick_x=nx;s->stick_y=ny;emit(o,16,6,nx,ny);}
}
void rdg_controller_tick(rdg_controller *s,const rdg_pad *pad,int hud_ready,
    const redegen_hud_button *hud,size_t count,const rdg_draw_prompt *drawn,size_t drawn_count,
    uint64_t now,rdg_motion_fn emit,rdg_focus_fn focus,void *o)
{
    uint64_t ms=now/1000;
    float dt=s->last_us?(float)(now-s->last_us)/1000.0f:0;
    s->last_us=now;
    uint32_t pressed=pad->buttons&~s->previous,released=s->previous&~pad->buttons;
    s->previous=pad->buttons;
    int skip_stick=0;
    const redegen_hud_button *selection=NULL;
    if(!hud_ready)fallback(s,pad->buttons,pressed,released,drawn,drawn_count,ms,emit,o);
    else if(menu_tick(s,pad,pressed,hud,count,ms,emit,focus,o))skip_stick=1;
    else{
        skip_stick=action_tick(s,pad,pressed,released,hud,count,ms,emit,o);
        if(!skip_stick){
            selection=find(hud,count,3,1);
            if(selection&&(pressed&TRIANGLE))tap_hud(s,selection,ms);
        }
    }
    if(!skip_stick&&!gesture_tick(s,pad,!!(pressed&TRIANGLE)&&!selection,now,emit,o))
        stick_tick(s,pad,dt,emit,o);
    finish_taps(s,ms,emit,o);
}
