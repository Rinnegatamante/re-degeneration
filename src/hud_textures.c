#include "hud_textures.h"
#ifdef __vita__
#include "graphics.h"
#endif
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* These are procedural compatibility drawings, not extracted art.
 * The pinned port identifies the original texture by dimensions and FNV-1a. */
uint32_t redegen_texture_hash(const void *pixels,size_t bytes)
{
    const uint8_t *p=pixels;uint32_t h=2166136261u;
    for(size_t i=0;i<bytes;i++)h=(h^p[i])*16777619u;
    return h;
}
enum rdg_hud_texture redegen_texture_kind(int w,int h,int channels,uint32_t hash)
{
    if(channels==4&&w==512&&h==256&&hash==0x89a1d273u)return RDG_HUD_ATLAS;
    if(channels==4&&w==128&&h==128&&(hash==0x4a928a27u||hash==0xe2605969u))return RDG_HUD_CLEAR;
    if(channels==3&&w==128&&h==128&&hash==0x08af24c0u)return RDG_HUD_GLOW;
    return RDG_HUD_OTHER;
}
static void pixel(uint8_t *p,int x,int y,int v,int a)
{
    if((unsigned)x>=RDG_HUD_WIDTH||(unsigned)y>=RDG_HUD_HEIGHT)return;
    p+=((size_t)y*RDG_HUD_WIDTH+x)*4;
    p[0]=p[1]=p[2]=(uint8_t)v;p[3]=(uint8_t)a;
}
/* 5x7 uppercase lettering, expressed as rows of five bits. */
static const uint8_t glyph[26][7]={
    {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},
    {14,17,16,16,16,17,14},{30,17,17,17,17,17,30},
    {31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
    {14,17,16,23,17,17,14},{17,17,17,31,17,17,17},
    {14,4,4,4,4,4,14},{7,2,2,2,2,18,12},
    {17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17},{17,25,21,19,17,17,17},
    {14,17,17,17,17,17,14},{30,17,17,30,16,16,16},
    {14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
    {15,16,16,14,1,1,30},{31,4,4,4,4,4,4},
    {17,17,17,17,17,17,14},{17,17,17,17,17,10,4},
    {17,17,17,21,21,27,17},{17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4},{31,1,2,4,8,16,31}
};
static void text(uint8_t *p,int cx,int y,const char *s,int v)
{
    int x=cx-((int)strlen(s)*6-1)/2;
    for(;*s;s++,x+=6)if(*s>='A'&&*s<='Z')
        for(int yy=0;yy<7;yy++)for(int xx=0;xx<5;xx++)
            if(glyph[*s-'A'][yy]&(16>>xx))pixel(p,x+xx,y+yy,v,255);
}
static void outlined_text(uint8_t *p,int cx,int y,const char *s)
{
    for(int dy=-1;dy<=1;dy++)for(int dx=-1;dx<=1;dx++)
        if(dx||dy)text(p,cx+dx,y+dy,s,0);
    text(p,cx,y,s,255);
}
static void mask_set(uint8_t *m,int n,int x,int y,int value)
{if((unsigned)x<(unsigned)n&&(unsigned)y<(unsigned)n)m[y*n+x]=(uint8_t)value;}
static void erase_line(uint8_t *m,int n,int x0,int y0,int x1,int y1)
{
    /* A three-pixel-wide cut-out formed by offset Bresenham lines. */
    for(int oy=-1;oy<=1;oy++)for(int ox=-1;ox<=1;ox++){
        int x=x0+ox,y=y0+oy,ex=x1+ox,ey=y1+oy;
        int dx=abs(ex-x),dy=-abs(ey-y),sx=x<ex?1:-1,sy=y<ey?1:-1,e=dx+dy;
        for(;;){
            mask_set(m,n,x,y,0);
            if(x==ex&&y==ey)break;
            int twice=e*2;
            if(twice>=dy){e+=dy;x+=sx;}
            if(twice<=dx){e+=dx;y+=sy;}
        }
    }
}
static void symbol(uint8_t *m,int n,int kind)
{
    memset(m,0,(size_t)n*n);
    int c=n/2,r=n*2/7;
    if(kind<4){
        for(int y=0;y<n;y++)for(int x=0;x<n;x++)
            if(4*((x-c)*(x-c)+(y-c)*(y-c))<=n*n)m[y*n+x]=1;
        if(kind==0){
            erase_line(m,n,c-r,c-r,c+r,c+r);erase_line(m,n,c+r,c-r,c-r,c+r);
        }else if(kind==1){
            for(int y=0;y<n;y++)for(int x=0;x<n;x++){
                int d=(x-c)*(x-c)+(y-c)*(y-c);
                if(d>=(r-1)*(r-1)&&d<(r+1)*(r+1))m[y*n+x]=0;
            }
        }else if(kind==2){
            for(int off=-1;off<=1;off++)
                for(int v=c-r;v<=c+r;v++){
                    mask_set(m,n,c-r+off,v,0);mask_set(m,n,c+r+off,v,0);
                    mask_set(m,n,v,c-r+off,0);mask_set(m,n,v,c+r+off,0);
                }
        }else{
            erase_line(m,n,c,c-r,c-r,c+r);erase_line(m,n,c,c-r,c+r,c+r);
            erase_line(m,n,c-r,c+r,c+r,c+r);
        }
    }else{
        int h=(n-8)/2;
        for(int y=c-h;y<=c+h;y++){
            int margin=(y==c-h||y==c+h)?3:(y==c-h+1||y==c+h-1)?1:0;
            for(int x=margin;x<n-margin;x++)mask_set(m,n,x,y,1);
        }
        static const char *letters[2][7]={
            {"#...","#...","#...","#...","#...","#...","####"},
            {"###.","#..#","#..#","###.","#.#.","#..#","#..#"}
        };
        for(int y=0;y<7;y++)for(int x=0;x<4;x++)if(letters[kind-4][y][x]=='#')
            for(int yy=0;yy<2;yy++)for(int xx=0;xx<2;xx++)
                mask_set(m,n,(n-8)/2+x*2+xx,c-7+y*2+yy,0);
    }
}
/* Row/column identify the guest atlas cell; action ids select the native
 * controller prompt. Preserve all unrelated cells and original shoulder
 * action thumbnails. Language index order follows the reference. */
enum { TAKE,GET,KNIFE,ZOOM,SKIP,CLIMB,KICK,HIT,OK,OPEN,FIRE,BACK,EXIT,AIM,PDA,RETRY,NEXT,TALK,BUY,DOWN,JUMP,PREV,RELOAD };
static const char *const labels[][5]={
    {"TAKE","PRENDRE","COGER","NEHMEN","PRENDI"},
    {"GET","PRENDRE","COGER","NEHMEN","PRENDI"},
    {"KNIFE","COUTEAU","CUCHILLO","MESSER","COLTELLO"},
    {"ZOOM","ZOOM","ZOOM","ZOOM","ZOOM"},
    {"SKIP","PASSER","SALTAR","WEITER","SALTA"},
    {"CLIMB","GRIMPER","SUBIR","KLETTERN","SCALA"},
    {"KICK","COUP","PATADA","TRITT","CALCIO"},
    {"HIT","FRAPPER","GOLPEAR","SCHLAG","COLPIRE"},
    {"OK","OK","OK","OK","OK"},
    {"OPEN","OUVRIR","ABRIR","OEFFNEN","APRIRE"},
    {"FIRE","TIRER","DISPARO","FEUER","SPARA"},
    {"BACK","RETOUR","ATRAS","ZURUECK","INDIETRO"},
    {"EXIT","SORTIR","SALIR","ENDE","ESCI"},
    {"AIM","VISER","APUNTAR","ZIELEN","MIRA"},
    {"PDA","PDA","PDA","PDA","PDA"},
    {"RETRY","REESSAYER","REINTENTAR","NOCHMAL","RIPROVA"},
    {"NEXT","SUIVANT","SIGUIENTE","WEITER","AVANTI"},
    {"TALK","PARLER","HABLAR","SPRECHEN","PARLARE"},
    {"BUY","ACHETER","COMPRAR","KAUFEN","COMPRA"},
    {"DOWN","DESCENDRE","BAJAR","RUNTER","SCENDI"},
    {"JUMP","SAUTER","SALTAR","SPRINGEN","SALTA"},
    {"PREV","PRECED","ANTERIOR","VORHER","PRECED"},
    {"RELOAD","RECHARGER","RECARGAR","NACHLADEN","RICARICA"}
};
static const struct {uint8_t row,col,kind,label;} cells[]={
    {0,0,0,TAKE},{0,2,2,RELOAD},{0,3,4,KNIFE},{0,4,0,DOWN},
    {0,6,1,SKIP},{1,1,0,CLIMB},{1,4,0,KICK},{1,5,0,CLIMB},
    {1,6,0,OK},{1,7,0,HIT},{2,0,0,OPEN},{2,1,0,JUMP},
    {2,2,0,FIRE},{2,3,0,CLIMB},{2,5,0,TALK},{2,7,1,BACK},
    {3,0,1,EXIT},{3,1,4,PREV},{3,2,0,GET},{3,3,0,RETRY},
    {3,4,0,NEXT},{3,5,5,AIM},{3,6,0,BUY},{3,7,6,PDA}
};
void redegen_hud_atlas(uint8_t *out,const uint8_t *original,int language)
{
    if((unsigned)language>=5)language=0;
    memcpy(out,original,RDG_HUD_BYTES);
    for(size_t i=0;i<sizeof(cells)/sizeof(*cells);i++){
        int x=cells[i].col*64,y=cells[i].row*64,kind=cells[i].kind;
        for(int row=0;row<64;row++)memset(out+((y+row)*RDG_HUD_WIDTH+x)*4,0,64*4);
        for(int yy=0;yy<48;yy++)for(int xx=1;xx<63;xx++){
            int edge_x=xx-1<62-xx?xx-1:62-xx;
            int edge_y=yy<47-yy?yy:47-yy;
            if(edge_x+edge_y>1)pixel(out,x+xx,y+8+yy,0,230);
        }
        int label_y;
        if(kind==6){
            const char *s="START";int w=(int)strlen(s)*6+5,h=13;
            int l=x+(64-w)/2,t=y+8+(38-h)/2;
            for(int xx=l+1;xx<l+w-1;xx++){pixel(out,xx,t,226,255);pixel(out,xx,t+h-1,226,255);}
            for(int yy=t+1;yy<t+h-1;yy++){pixel(out,l,yy,226,255);pixel(out,l+w-1,yy,226,255);}
            text(out,l+w/2,t+3,s,226);label_y=t+h+3;
        }else{
            int n=kind<4?19:23,h=kind<4?n:((n-8)/2)*2+1;
            int l=x+(64-n)/2,t=y+8+(38-h)/2;
            uint8_t mask[23*23];symbol(mask,n,kind);
            {
                /* The 32x32 thumbnail is an alpha-weighted downsample
                   of the original 64x64 action icon. */
                l=x+(29-n)/2;t=y+11;
                for(int yy=0;yy<32;yy++)for(int xx=0;xx<32;xx++){
                    unsigned a=0,c[3]={0,0,0};
                    for(int sy=0;sy<2;sy++)for(int sx=0;sx<2;sx++){
                        const uint8_t *s=original+((y+yy*2+sy)*RDG_HUD_WIDTH+x+xx*2+sx)*4;
                        a+=s[3];for(int j=0;j<3;j++)c[j]+=s[j]*s[3];
                    }
                    if(a){
                        uint8_t *d=out+((t+yy)*RDG_HUD_WIDTH+l+xx)*4;
                        unsigned alpha=a/4;
                        for(int j=0;j<3;j++)d[j]=(uint8_t)(alpha*(c[j]/a)/255);
                        if(d[3]<alpha)d[3]=(uint8_t)alpha;
                    }
                }
                l+=35;label_y=t+32+3;t+=(32-h)/2-(kind<4?0:n/2-(n-8)/2);
            }
            for(int yy=0;yy<n;yy++)for(int xx=0;xx<n;xx++)
                if(mask[yy*n+xx])pixel(out,l+xx,t+yy,226,255);
        }
        outlined_text(out,x+32,label_y,labels[cells[i].label][language]);
    }
}
void redegen_hud_glow(uint8_t *out,int w,int h)
{
    float scale=((float)w/90.0f)*80.0f/64.0f,r=scale*2.0f;
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        float dx=fabsf(x+0.5f-w*0.5f)-(scale*30.0f-r);
        float dy=fabsf(y+0.5f-h*0.5f)-(scale*23.0f-r);
        float xx=fmaxf(dx,0),yy=fmaxf(dy,0);
        float d=fminf(fmaxf(dx,dy),0)+sqrtf(xx*xx+yy*yy)-r;
        float v=0;
        if(d> -0.5f&&d<10.0f){
            if(d>5){float k=1-(d-5)/5;v=k*k*255;}
            else if(d>=0.5f)v=255;
            else v=(d+0.5f)*255;
        }
        uint8_t c=(uint8_t)(v+0.5f);*out++=c;*out++=c;*out++=c;
    }
}

#ifdef __vita__
/* Localized first-run preparation screen, procedurally rendered. */
static void prep_text(uint32_t *p,int y,int scale,const char *s)
{
    int x=(960-(int)strlen(s)*6*scale)/2;
    for(;*s;s++,x+=6*scale)if(*s>='A'&&*s<='Z')
        for(int yy=0;yy<7;yy++)for(int xx=0;xx<5;xx++)if(glyph[*s-'A'][yy]&(16>>xx))
            for(int dy=0;dy<scale;dy++)for(int dx=0;dx<scale;dx++)
                p[(y+yy*scale+dy)*960+x+xx*scale+dx]=0xffeeeeee;
}
void redegen_prepare_progress(unsigned done,unsigned total,int lang)
{
    static const char *title[]={"PREPARING THE GAME DATA","PREPARATION DES DONNEES DU JEU","PREPARANDO LOS DATOS DEL JUEGO","SPIELDATEN WERDEN VORBEREITET","PREPARAZIONE DEI DATI DI GIOCO"};
    static const char *sub[]={"ONLY ON THE FIRST START","SEULEMENT AU PREMIER LANCEMENT","SOLO LA PRIMERA VEZ","NUR BEIM ERSTEN START","SOLO AL PRIMO AVVIO"};
    unsigned l=lang>=2&&lang<=5?(unsigned)lang-1:0;
    uint32_t *p=malloc(960*544*4);if(!p)return;
    for(unsigned i=0;i<960*544;i++)p[i]=0xff111014;
    prep_text(p,230,3,title[l]);prep_text(p,282,2,sub[l]);
    unsigned filled=total?done*596/total:0;
    for(unsigned y=331;y<353;y++)for(unsigned x=180;x<780;x++)
        p[y*960+x]=(x==180||x==779||y==331||y==352)?0xffc7c7c7:(x<182+filled?0xffbc2424:0xff111014);
    redegen_graphics_pixels(p,960,544);free(p);
}
#endif
