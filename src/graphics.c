#include "graphics.h"
#include "perf.h"
#include "airplay_video.h"
#include "game_compat.h"
#include "hud_textures.h"
#include <vitaGL.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <psp2/kernel/clib.h>
#include <psp2/gxm.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/apputil.h>
#include <psp2/system_param.h>
#include "overlay_shaders.h"

/* Reference EGL models one display, one config, one context and one
 * surface. The return value of vglInitExtended is a resolution-fallback
 * indicator, not an initialization success flag. */
static int initialized;
static unsigned frames;
static int focus_rect[4];
static GLuint guest_vao;
static rdg_draw_prompt pending_prompts[24],visible_prompts[24];
static size_t pending_count,visible_count;
static GLenum guest_active_texture=GL_TEXTURE0;
static GLuint guest_texture0;
static struct {const void *ptr;GLenum type;GLint size;GLsizei stride;GLint buffer;} vertex_array,uv_array;
size_t redegen_graphics_prompts(rdg_draw_prompt *out,size_t capacity)
{
    size_t n=visible_count<capacity?visible_count:capacity;
    if(n&&out)memcpy(out,visible_prompts,n*sizeof(*out));
    return out?n:0;
}
static void draw_focus(void);
static void refresh_hud_language(void);
void redegen_graphics_set_focus(int x,int y,int w,int h)
{focus_rect[0]=x;focus_rect[1]=y;focus_rect[2]=w;focus_rect[3]=h;}
void redegen_graphics_init(void)
{
    if(initialized)return;
    GLboolean fallback=vglInitWithCustomThreshold(0x80000,960,544,0x1800000,0,0x2000000,0x1000000,SCE_GXM_MULTISAMPLE_NONE);
    rdg_perf_init();
#ifdef RDG_PERF
    vglWaitVblankStart((rdg_perf_flags()&2)?GL_FALSE:GL_TRUE);
#else
    vglWaitVblankStart(GL_TRUE);
#endif
    initialized=1;
    sceClibPrintf("REDEGEN GL: vitaGL initialized, resolution fallback=%d\n",fallback);
}
void redegen_graphics_swap(void)
{
    redegen_graphics_init();
    /* Both EGL and Airplay's Java swap callback reach the reference's
       common presenter. Composite at that boundary, not just JNI. */
    RDG_BEGIN(overlay_begin);
    if(!redegen_video_status()){
        if(frames%30==0)refresh_hud_language();
        if(frames%15==0)redegen_game_refresh_menu_colors();
        draw_focus();
    }
    redegen_video_draw();
    RDG_END(RDG_OVERLAY,overlay_begin);
    RDG_BEGIN(swap_begin);
    vglSwapBuffers(GL_FALSE);
    RDG_END(RDG_SWAP,swap_begin);
    rdg_perf_frame();
    visible_count=pending_count;
    if(pending_count)memcpy(visible_prompts,pending_prompts,pending_count*sizeof(*pending_prompts));
#ifdef REDEGEN_ENABLE_PROBE_INPUT
    static unsigned prompt_hash;
    unsigned hash=(unsigned)visible_count;
    for(size_t i=0;i<visible_count;i++){
        hash=hash*16777619u^(unsigned)visible_prompts[i].icon;
        hash=hash*16777619u^(unsigned)(uint16_t)visible_prompts[i].x;
        hash=hash*16777619u^(unsigned)(uint16_t)visible_prompts[i].y;
    }
    if(frames%120==0&&hash!=prompt_hash){
        prompt_hash=hash;
        sceClibPrintf("REDEGEN DRAW: frame=%u prompts=%u\n",frames,(unsigned)visible_count);
        for(size_t i=0;i<visible_count;i++)sceClibPrintf("REDEGEN DRAW: icon=%u at=%d,%d\n",
            (unsigned)visible_prompts[i].icon,visible_prompts[i].x,visible_prompts[i].y);
    }
#endif
    pending_count=0;
    if(++frames<=5 || frames%120==0) sceClibPrintf("REDEGEN GL: frame %u\n",frames);
}
unsigned redegen_graphics_frames(void){return frames;}

/* Allocate standard vitaGL-owned texture storage, then use its GXM
 * descriptor for the decoder's semiplanar YUV format. The backing buffer
 * remains owned by vitaGL and is larger than the copied YUV frame. */
static GLuint movie_tex[4];
static unsigned movie_w,movie_h,movie_cursor;
static int movie_visible;
void redegen_graphics_video_reset(void){movie_visible=0;}
void redegen_graphics_video_upload(const uint8_t *data,unsigned w,unsigned h)
{
    if(!data||!w||!h||w>1920||h>1088||(w&7)||(h&1))return;
    GLint active=GL_TEXTURE0,binding=0;
    glGetIntegerv(GL_ACTIVE_TEXTURE,&active);glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&binding);
    if(!movie_tex[0]||movie_w!=w||movie_h!=h){
        if(movie_tex[0])glDeleteTextures(4,movie_tex);
        glGenTextures(4,movie_tex);
        for(unsigned i=0;i<4;i++){
            glBindTexture(GL_TEXTURE_2D,movie_tex[i]);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
        }
        movie_w=w;movie_h=h;movie_cursor=0;movie_visible=0;
    }
    unsigned slot=(movie_cursor+1)%4;
    glBindTexture(GL_TEXTURE_2D,movie_tex[slot]);
    void *dst=vglGetTexDataPointer(GL_TEXTURE_2D);
    SceGxmTexture *tex=vglGetGxmTexture(GL_TEXTURE_2D);
    if(dst&&tex){
        memcpy(dst,data,(size_t)w*h*3/2);
        int rc=sceGxmTextureInitLinear(tex,dst,SCE_GXM_TEXTURE_FORMAT_YVU420P2_CSC1,w,h,0);
        if(rc==0){
            sceGxmTextureSetMinFilter(tex,SCE_GXM_TEXTURE_FILTER_LINEAR);
            sceGxmTextureSetMagFilter(tex,SCE_GXM_TEXTURE_FILTER_LINEAR);
            sceGxmTextureSetUAddrMode(tex,SCE_GXM_TEXTURE_ADDR_CLAMP);
            sceGxmTextureSetVAddrMode(tex,SCE_GXM_TEXTURE_ADDR_CLAMP);
            movie_cursor=slot;movie_visible=1;
        }else sceClibPrintf("REDEGEN VIDEO: texture error %08x\n",rc);
    }
    glBindTexture(GL_TEXTURE_2D,binding);glActiveTexture(active);
}
typedef struct {
    GLint active,binding,mode,program,fbo,read_fbo,envmode;
    GLfloat clear[4],color[4];
    GLboolean textured[2],textured_1d[2];
} overlay_state;
typedef struct {GLuint program;GLint scale,center,tint,sampler;} overlay_program;
static overlay_program movie_program,focus_program;
static GLuint overlay_vao,overlay_vbo;
static int overlay_init_attempted;
static overlay_program make_overlay_program(const void *fragment,GLsizei bytes)
{
    overlay_program result={0,-1,-1,-1,-1};
    GLuint v=glCreateShader(GL_VERTEX_SHADER),f=glCreateShader(GL_FRAGMENT_SHADER);
    vglShaderGxpBinary(1,&v,overlay_v_gxp,sizeof(overlay_v_gxp));
    vglShaderGxpBinary(1,&f,fragment,bytes);
    GLuint p=glCreateProgram();glAttachShader(p,v);glAttachShader(p,f);
    glBindAttribLocation(p,0,"position");glLinkProgram(p);
    GLint linked=0;glGetProgramiv(p,GL_LINK_STATUS,&linked);
    if(!linked){sceClibPrintf("REDEGEN OVERLAY: shader link failed\n");return result;}
    result.program=p;result.scale=glGetUniformLocation(p,"scale");
    result.center=glGetUniformLocation(p,"center");result.tint=glGetUniformLocation(p,"tint");
    result.sampler=glGetUniformLocation(p,"movie");
    sceClibPrintf("REDEGEN OVERLAY: program=%u scale=%d center=%d tint=%d movie=%d\n",
        p,result.scale,result.center,result.tint,result.sampler);
    return result;
}
static void init_overlay_programs(void)
{
    if(overlay_init_attempted)return;
    overlay_init_attempted=1;
    movie_program=make_overlay_program(movie_f_gxp,sizeof(movie_f_gxp));
    focus_program=make_overlay_program(focus_f_gxp,sizeof(focus_f_gxp));
    static const GLfloat corners[]={-1,-1,1,-1,-1,1,1,1};
    GLint old_buffer=0;glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&old_buffer);
    glGenVertexArrays(1,&overlay_vao);glBindVertexArray(overlay_vao);
    glGenBuffers(1,&overlay_vbo);glBindBuffer(GL_ARRAY_BUFFER,overlay_vbo);
    glBufferData(GL_ARRAY_BUFFER,sizeof(corners),corners,GL_STATIC_DRAW);
    glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,0);glEnableVertexAttribArray(0);
    glBindVertexArray(guest_vao);glBindBuffer(GL_ARRAY_BUFFER,old_buffer);
}
static void draw_overlay_quad(const overlay_program *p,float sx,float sy,float cx,float cy)
{
    if(!p->program||!overlay_vao||!overlay_vbo)return;
    glUseProgram(p->program);
    if(p->scale>=0)glUniform2f(p->scale,sx,sy);
    if(p->center>=0)glUniform2f(p->center,cx,cy);
    glBindVertexArray(overlay_vao);
    glDrawArrays(GL_TRIANGLE_STRIP,0,4);
    glBindVertexArray(guest_vao);
}
static void begin_overlay(overlay_state *s)
{
    memset(s,0,sizeof(*s));
    glGetIntegerv(GL_ACTIVE_TEXTURE,&s->active);glGetIntegerv(GL_MATRIX_MODE,&s->mode);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&s->binding);
    glGetIntegerv(GL_CURRENT_PROGRAM,&s->program);glGetIntegerv(GL_FRAMEBUFFER_BINDING,&s->fbo);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&s->read_fbo);
    glGetFloatv(GL_COLOR_CLEAR_VALUE,s->clear);glGetFloatv(GL_CURRENT_COLOR,s->color);
    glGetTexEnviv(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,&s->envmode);
    for(unsigned i=0;i<2;i++){
        glActiveTexture(GL_TEXTURE0+i);
        s->textured[i]=glIsEnabled(GL_TEXTURE_2D);
        s->textured_1d[i]=glIsEnabled(GL_TEXTURE_1D);
        glDisable(GL_TEXTURE_2D);glDisable(GL_TEXTURE_1D);
    }
    glActiveTexture(GL_TEXTURE0);
    glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_VIEWPORT_BIT);
    glBindFramebuffer(GL_FRAMEBUFFER,0);glUseProgram(0);glViewport(0,0,960,544);
    glDisable(GL_DEPTH_TEST);glDisable(GL_BLEND);glDisable(GL_ALPHA_TEST);glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);glDisable(GL_STENCIL_TEST);glDisable(GL_LIGHTING);glDisable(GL_FOG);
    GLint planes=0;glGetIntegerv(GL_MAX_CLIP_PLANES,&planes);
    for(GLint i=0;i<planes;i++)glDisable(GL_CLIP_PLANE0+i);
    glDepthMask(GL_FALSE);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();
    glMatrixMode(GL_TEXTURE);glPushMatrix();glLoadIdentity();
}
static void end_overlay(const overlay_state *s)
{
    glPopMatrix();glMatrixMode(GL_MODELVIEW);glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();
    glBindTexture(GL_TEXTURE_2D,s->binding);glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,s->envmode);
    for(unsigned i=0;i<2;i++){
        glActiveTexture(GL_TEXTURE0+i);
        if(s->textured[i])glEnable(GL_TEXTURE_2D);else glDisable(GL_TEXTURE_2D);
        if(s->textured_1d[i])glEnable(GL_TEXTURE_1D);else glDisable(GL_TEXTURE_1D);
    }
    glActiveTexture(s->active);glMatrixMode(s->mode);glUseProgram(s->program);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,s->fbo);glBindFramebuffer(GL_READ_FRAMEBUFFER,s->read_fbo);
    glClearColor(s->clear[0],s->clear[1],s->clear[2],s->clear[3]);
    glColor4f(s->color[0],s->color[1],s->color[2],s->color[3]);
    glPopAttrib();
}
static void overlay_rect(float l,float t,float r,float b)
{
    draw_overlay_quad(&focus_program,(r-l)/960.0f,(b-t)/544.0f,
        (l+r)/960.0f-1,1-(t+b)/544.0f);
}
static void draw_focus(void)
{
    if(focus_rect[2]<=0||focus_rect[3]<=0)return;
    init_overlay_programs();
    overlay_state s;begin_overlay(&s);
    /* Reference 0x8100a380: 3 px outside border, 60-frame triangular
       pulse (0.6..1.0), RGB ratio 1:0.85:0. */
    unsigned pulse=frames%60;
    float v=0.6f+0.4f*(pulse<30?pulse:60-pulse)/30.0f;
    float x=focus_rect[0],y=focus_rect[1],r=x+focus_rect[2],b=y+focus_rect[3];
    if(focus_program.program&&focus_program.tint>=0){
        glUseProgram(focus_program.program);glUniform4f(focus_program.tint,v,v*0.85f,0,1);
    }
    overlay_rect(x-3,y-3,r+3,y);overlay_rect(x-3,b,r+3,b+3);
    overlay_rect(x-3,y,x,b);overlay_rect(r,y,r+3,b);
    end_overlay(&s);
}
void redegen_graphics_video_draw(int x,int y,int w,int h)
{
    if(!movie_visible)return;
    /* Reference 0x81019f6c displays the movie in clip space with
       identity matrices, centered on the entire native surface. */
    (void)x;(void)y;(void)w;(void)h;
    float aspect=(float)movie_w/movie_h,screen=960.0f/544.0f;
    float half_x=aspect<screen?aspect/screen:1,half_y=aspect>screen?screen/aspect:1;
    init_overlay_programs();
    overlay_state s;begin_overlay(&s);
    glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
    glBindTexture(GL_TEXTURE_2D,movie_tex[movie_cursor]);
    if(movie_program.program&&movie_program.sampler>=0){
        glUseProgram(movie_program.program);glUniform1i(movie_program.sampler,0);
    }
    draw_overlay_quad(&movie_program,half_x,half_y,0,0);
    end_overlay(&s);
}

/* Airplay's software framebuffer is AARRGGBB. Use BGRA byte order
 * and opaque fixed-function presentation, with three rotating textures
 * to avoid modifying a texture that was just submitted to the GPU. */
void redegen_graphics_pixels(const uint32_t *pixels,int width,int height)
{
    static GLuint tex[3];
    static unsigned cursor;
    static int old_w,old_h;
    if(!pixels||width<=0||height<=0)return;
    redegen_graphics_init();
    if(!tex[0] || old_w!=width || old_h!=height){
        if(tex[0])glDeleteTextures(3,tex);
        glGenTextures(3,tex);
        for(unsigned i=0;i<3;i++){
            glBindTexture(GL_TEXTURE_2D,tex[i]);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,width,height,0,GL_BGRA,GL_UNSIGNED_BYTE,NULL);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        }
        old_w=width;old_h=height;
    }
    glUseProgram(0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D,tex[cursor++%3]);
    glTexSubImage2D(GL_TEXTURE_2D,0,0,0,width,height,GL_BGRA,GL_UNSIGNED_BYTE,pixels);
    glViewport(0,0,960,544);
    glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrthof(0,1,1,0,-1,1);
    glMatrixMode(GL_MODELVIEW);glLoadIdentity();
    glDisable(GL_DEPTH_TEST);glDisable(GL_BLEND);glDisable(GL_ALPHA_TEST);glDisable(GL_CULL_FACE);
    glEnable(GL_TEXTURE_2D);glColor4f(1,1,1,1);
    glBegin(GL_TRIANGLE_STRIP);
    glTexCoord2f(0,0);glVertex2f(0,0);
    glTexCoord2f(1,0);glVertex2f(1,0);
    glTexCoord2f(0,1);glVertex2f(0,1);
    glTexCoord2f(1,1);glVertex2f(1,1);
    glEnd();
    redegen_graphics_swap();
}

static int egl_one(void){return 1;}
static uintptr_t egl_display(void){return 0x4400;}
static uintptr_t egl_context(void){return initialized?0x4402:0;}
static uintptr_t egl_surface(void){return 0x4403;}
static uintptr_t egl_create_context(void){redegen_graphics_init();return 0x4402;}
static int egl_error(void){return 0x3000;}
static int egl_api(void){return 0x30a0;}
static int egl_initialize(void *display,int *major,int *minor)
{(void)display;if(major)*major=1;if(minor)*minor=1;return 1;}
static int egl_configs(void *display,uintptr_t *configs,int capacity,int *count)
{(void)display;if(configs&&capacity>0)*configs=0x4401;if(count)*count=1;return 1;}
static int egl_choose(void *display,const int *attributes,uintptr_t *configs,int capacity,int *count)
{(void)attributes;return egl_configs(display,configs,capacity,count);}
static int egl_attrib(void *display,void *config,int attr,int *value)
{
    (void)display;(void)config;
    int v=0;
    switch(attr){
    case 0x3020:case 0x3025:v=16;break;
    case 0x3022:case 0x3024:v=5;break;
    case 0x3023:v=6;break;
    case 0x3026:v=8;break;
    case 0x3027:v=0x3038;break;
    case 0x3028:case 0x3040:v=1;break;
    case 0x3033:v=4;break;
    }
    if(value)*value=v;
    return 1;
}
static int egl_query_surface(void *display,void *surface,int attr,int *value)
{(void)display;(void)surface;if(value)*value=attr==0x3057?960:attr==0x3056?544:0;return 1;}
static const char *egl_query_string(void *display,int attr)
{
    (void)display;
    switch(attr){case 0x3053:return "Ideaworks3D-compatible EGL on vitaGL";case 0x3054:return "1.1";default:return "";}
}
static int egl_swap(void){redegen_graphics_swap();return 1;}
static const GLubyte *gles_string(GLenum name)
{
    const char *s="";
    switch(name){
    case GL_VENDOR:s="Sony";break;
    case GL_RENDERER:s="vitaGL";break;
    case GL_VERSION:s="OpenGL ES-CM 1.1";break;
    case GL_EXTENSIONS:s="GL_OES_byte_coordinates GL_OES_fixed_point GL_OES_single_precision GL_OES_compressed_paletted_texture GL_OES_read_format";break;
    }
    return (const GLubyte *)s;
}
static void *egl_proc(const char *name){return (void *)redegen_graphics_lookup(name);}
/* Keep the guest's untouched atlas for repainting when it changes language.
   Never alter the guest's memory or read pixels back from the GPU. */
static uint8_t *hud_original;
static GLuint hud_texture;
static int hud_language=-1,hud_mipmap;
static int touch_icons=-1;
static int marker_exists(const char *name)
{
    char path[128];
    snprintf(path,sizeof(path),"ux0:data/redegeneration/%s",name);
    FILE *f=fopen(path,"rb");if(!f)return 0;fclose(f);return 1;
}
static int initial_hud_language(void)
{
    static const char *names[]={"lang_en","lang_fr","lang_es","lang_de","lang_it"};
    for(int i=0;i<5;i++)if(marker_exists(names[i]))return i;
    int l=redegen_game_prompt_language();
    if(l>=0)return l;
    int lang=1;
    if(sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG,&lang)>=0&&lang>=2&&lang<=5)return lang-1;
    return 0;
}
static void refresh_hud_language(void)
{
    if(!hud_texture||!hud_original)return;
    int lang=redegen_game_prompt_language();
    if(lang<0||lang==hud_language)return;
    uint8_t *pixels=malloc(RDG_HUD_BYTES);
    if(!pixels)return;
    redegen_hud_atlas(pixels,hud_original,lang);
    GLint active=GL_TEXTURE0,binding=0;
    glGetIntegerv(GL_ACTIVE_TEXTURE,&active);glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&binding);
    glBindTexture(GL_TEXTURE_2D,hud_texture);
    glTexSubImage2D(GL_TEXTURE_2D,0,0,0,RDG_HUD_WIDTH,RDG_HUD_HEIGHT,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
    if(hud_mipmap)glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D,binding);glActiveTexture(active);
    hud_language=lang;free(pixels);
    sceClibPrintf("REDEGEN HUD: localized atlas language=%d\n",lang);
}
static void guest_tex_image(GLenum target,GLint level,GLint internal,GLsizei w,GLsizei h,
    GLint border,GLenum format,GLenum type,const void *pixels)
{
    if(target==GL_TEXTURE_2D&&level>0){
        if(level==1){
            GLint bound=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&bound);
            glGenerateMipmap(target);
            if((GLuint)bound==hud_texture)hud_mipmap=1;
        }
        return;
    }
    if(touch_icons<0)touch_icons=marker_exists("touchicons");
    uint8_t *modified=NULL;
    if(!touch_icons&&target==GL_TEXTURE_2D&&level==0&&type==GL_UNSIGNED_BYTE&&pixels){
        int channels=format==GL_RGBA?4:format==GL_RGB?3:0;
        if(channels&&((w==128&&h==128)||(w==512&&h==256&&channels==4))){
            size_t bytes=(size_t)w*h*channels;
            uint32_t hash=redegen_texture_hash(pixels,bytes);
            enum rdg_hud_texture kind=redegen_texture_kind(w,h,channels,hash);
            if(kind!=RDG_HUD_OTHER)modified=malloc(bytes);
            if(modified){
                if(kind==RDG_HUD_ATLAS){
                    uint8_t *copy=malloc(bytes);
                    if(copy){
                        GLint bound=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&bound);
                        memcpy(copy,pixels,bytes);free(hud_original);hud_original=copy;
                        hud_texture=(GLuint)bound;hud_mipmap=0;
                    }
                    hud_language=initial_hud_language();
                    redegen_hud_atlas(modified,pixels,hud_language);
                }else if(kind==RDG_HUD_CLEAR)memset(modified,0,bytes);
                else redegen_hud_glow(modified,w,h);
                sceClibPrintf("REDEGEN HUD: texture %08x %dx%d kind=%d language=%d\n",hash,w,h,kind,hud_language);
            }
        }
    }
    RDG_BEGIN(upload_begin);
    glTexImage2D(target,level,internal,w,h,border,format,type,modified?modified:pixels);
    RDG_END(RDG_UPLOAD,upload_begin);
    free(modified);
}
static void guest_tex_sub_image(GLenum target,GLint level,GLint x,GLint y,GLsizei w,GLsizei h,
    GLenum format,GLenum type,const void *pixels)
{
    if(target==GL_TEXTURE_2D&&level>0){if(level==1)glGenerateMipmap(target);return;}
    RDG_BEGIN(upload_begin);
    glTexSubImage2D(target,level,x,y,w,h,format,type,pixels);
    RDG_END(RDG_UPLOAD,upload_begin);
}
static void guest_color(GLfloat r,GLfloat g,GLfloat b,GLfloat a)
{
    float c[]={r,g,b,a};rdg_guest_color(c);glColor4f(c[0],c[1],c[2],c[3]);
}
static void guest_color_x(GLfixed r,GLfixed g,GLfixed b,GLfixed a)
{guest_color(r/65536.0f,g/65536.0f,b/65536.0f,a/65536.0f);}
static void guest_color_ub(GLubyte r,GLubyte g,GLubyte b,GLubyte a)
{guest_color(r/255.0f,g/255.0f,b/255.0f,a/255.0f);}
static void guest_clear(GLbitfield mask)
{
    /* Original ignores stencil-only clears and forces depth writes for
     * depth clears, even when the guest has disabled depth writing.
     * Native vitaGL clear uses its own optimized fullscreen shader. */
    mask&=GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT;
    if(!mask)return;
    GLboolean depth=GL_TRUE,channels[4]={1,1,1,1};
    if(mask&GL_COLOR_BUFFER_BIT){
        glGetBooleanv(GL_COLOR_WRITEMASK,channels);
        unsigned writes=0;
        for(unsigned i=0;i<4;i++)writes|=(unsigned)!!channels[i]<<i;
        int partial=0;
        mask=rdg_clear_plan(mask,writes,&partial);
        if(partial){
            /* The optimized clear shader in vitaGL is not color-mask
             * specialized. Keep the masked draw path for this case. */
            GLint program=0;
            GLfloat color[4]={0};
            glGetIntegerv(GL_CURRENT_PROGRAM,&program);
            glGetFloatv(GL_COLOR_CLEAR_VALUE,color);
            init_overlay_programs();
            if(focus_program.program&&focus_program.tint>=0){
                glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_VIEWPORT_BIT);
                glViewport(0,0,960,544);
                glDisable(GL_BLEND);glDisable(GL_ALPHA_TEST);glDisable(GL_CULL_FACE);
                glDisable(GL_STENCIL_TEST);glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);
                glDisable(GL_LIGHTING);glDisable(GL_FOG);
                glUseProgram(focus_program.program);
                glUniform4f(focus_program.tint,color[0],color[1],color[2],color[3]);
                draw_overlay_quad(&focus_program,1,1,0,0);
                glUseProgram(program);glPopAttrib();
                mask&=~GL_COLOR_BUFFER_BIT;
            }
        }
    }
    if(!mask)return;
    if(mask&GL_DEPTH_BUFFER_BIT){
        glGetBooleanv(GL_DEPTH_WRITEMASK,&depth);
        if(!depth)glDepthMask(GL_TRUE);
    }
    RDG_BEGIN(clear_begin);
    glClear(mask);
    RDG_END(RDG_CLEAR,clear_begin);
    if((mask&GL_DEPTH_BUFFER_BIT)&&!depth)glDepthMask(GL_FALSE);
}
static void guest_active(GLenum unit)
{guest_active_texture=unit;glActiveTexture(unit);}
static void guest_bind_texture(GLenum target,GLuint texture)
{
    if(guest_active_texture==GL_TEXTURE0&&target==GL_TEXTURE_2D)guest_texture0=texture;
    RDG_BEGIN(state_begin);
    glBindTexture(target,texture);
    RDG_END(RDG_STATE,state_begin);
}
static void guest_vertex_pointer(GLint size,GLenum type,GLsizei stride,const void *ptr)
{
    RDG_BEGIN(state_begin);
    vertex_array.ptr=ptr;vertex_array.type=type;vertex_array.size=size;vertex_array.stride=stride;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&vertex_array.buffer);
    glVertexPointer(size,type,stride,ptr);
    RDG_END(RDG_STATE,state_begin);
}
static void guest_uv_pointer(GLint size,GLenum type,GLsizei stride,const void *ptr)
{
    RDG_BEGIN(state_begin);
    uv_array.ptr=ptr;uv_array.type=type;uv_array.size=size;uv_array.stride=stride;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&uv_array.buffer);
    glTexCoordPointer(size,type,stride,ptr);
    RDG_END(RDG_STATE,state_begin);
}
static int readable(const void *p,size_t n)
{
    SceKernelMemBlockInfo info={0};info.size=sizeof(info);
    return p&&n&&n<=UINT32_MAX-(uintptr_t)p&&
        sceKernelGetMemBlockInfoByRange((void *)p,n,&info)>=0&&(info.access&SCE_KERNEL_MEMORY_ACCESS_R);
}
static void guest_draw_arrays(GLenum mode,GLint first,GLsizei count)
{
    RDG_BEGIN(draw_begin);
    glDrawArrays(mode,first,count);
    RDG_END(RDG_DRAW,draw_begin);
    rdg_perf_draw(count>0?(unsigned)count:0);
}
static void guest_draw_elements(GLenum mode,GLsizei count,GLenum type,const void *indices)
{
    RDG_BEGIN(draw_begin);
    glDrawElements(mode,count,type,indices);
    RDG_END(RDG_DRAW,draw_begin);
    rdg_perf_draw(count>0?(unsigned)count:0);
    if(!hud_texture||guest_texture0!=hud_texture||type!=GL_UNSIGNED_SHORT||count<3||count>16384||
       pending_count>=24||vertex_array.type!=GL_FIXED||uv_array.type!=GL_SHORT||
       vertex_array.buffer||uv_array.buffer||vertex_array.size<2||uv_array.size<2||
       vertex_array.stride<0||uv_array.stride<0)return;
    GLint buffer=0;glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING,&buffer);
    if(buffer||!readable(indices,(size_t)count*2))return;
    size_t vs=vertex_array.stride?(size_t)vertex_array.stride:(size_t)vertex_array.size*4;
    size_t us=uv_array.stride?(size_t)uv_array.stride:(size_t)uv_array.size*2;
    if(vs<8||us<4||vs>1024||us>1024)return;
    uint16_t maximum=0;
    for(int i=0;i<count;i++){
        uint16_t index;memcpy(&index,(const uint8_t *)indices+i*2,2);
        if(index>maximum)maximum=index;
    }
    if(!readable(vertex_array.ptr,(size_t)maximum*vs+8)||!readable(uv_array.ptr,(size_t)maximum*us+4))return;
    pending_count+=rdg_draw_prompts(mode,indices,(size_t)count,vertex_array.ptr,vs,
        uv_array.ptr,us,pending_prompts+pending_count,24-pending_count);
}
static void guest_delete_textures(GLsizei n,const GLuint *textures)
{
    for(GLsizei i=0;i<n;i++){
        if(textures[i]==guest_texture0)guest_texture0=0;
        if(textures[i]==hud_texture){
            hud_texture=0;hud_mipmap=0;free(hud_original);hud_original=NULL;
            pending_count=visible_count=0;
        }
    }
    glDeleteTextures(n,textures);
}
static void guest_bind_vao(GLuint vao){guest_vao=vao;glBindVertexArray(vao);}
static void guest_delete_vaos(GLsizei n,const GLuint *vaos)
{
    for(GLsizei i=0;i<n;i++)if(vaos[i]==guest_vao)guest_vao=0;
    glDeleteVertexArrays(n,vaos);
}
#ifdef RDG_PERF
static void guest_finish(void){RDG_BEGIN(t);glFinish();RDG_END(RDG_SYNC,t);}
static void guest_flush(void){RDG_BEGIN(t);glFlush();RDG_END(RDG_SYNC,t);}
static void guest_read_pixels(GLint x,GLint y,GLsizei w,GLsizei h,GLenum fmt,GLenum type,void *data){RDG_BEGIN(t);glReadPixels(x,y,w,h,fmt,type,data);RDG_END(RDG_SYNC,t);}
static void guest_buffer_data(GLenum target,GLsizei size,const void *data,GLenum usage){RDG_BEGIN(t);glBufferData(target,size,data,usage);RDG_END(RDG_UPLOAD,t);}
static void guest_buffer_sub_data(GLenum target,GLintptr offset,GLsizeiptr size,const void *data){RDG_BEGIN(t);glBufferSubData(target,offset,size,data);RDG_END(RDG_UPLOAD,t);}
#endif
uintptr_t redegen_graphics_lookup(const char *name)
{
    if(!name)return 0;
#define ENTRY(s,f) if(!strcmp(name,s))return (uintptr_t)(f)
    ENTRY("eglGetDisplay",egl_display);
    ENTRY("eglInitialize",egl_initialize);
    ENTRY("eglTerminate",egl_one);
    ENTRY("eglGetError",egl_error);
    ENTRY("eglGetConfigs",egl_configs);
    ENTRY("eglChooseConfig",egl_choose);
    ENTRY("eglGetConfigAttrib",egl_attrib);
    ENTRY("eglCreateWindowSurface",egl_surface);
    ENTRY("eglCreatePbufferSurface",egl_surface);
    ENTRY("eglCreatePixmapSurface",egl_surface);
    ENTRY("eglCreatePbufferFromClientBuffer",egl_surface);
    ENTRY("eglDestroySurface",egl_one);
    ENTRY("eglCreateContext",egl_create_context);
    ENTRY("eglDestroyContext",egl_one);
    ENTRY("eglMakeCurrent",egl_one);
    ENTRY("eglGetCurrentContext",egl_context);
    ENTRY("eglGetCurrentDisplay",egl_display);
    ENTRY("eglGetCurrentSurface",egl_surface);
    ENTRY("eglQuerySurface",egl_query_surface);
    ENTRY("eglQueryContext",egl_one);
    ENTRY("eglSurfaceAttrib",egl_one);
    ENTRY("eglSwapBuffers",egl_swap);
    ENTRY("eglSwapInterval",egl_one);
    ENTRY("eglCopyBuffers",egl_one);
    ENTRY("eglWaitGL",egl_one);
    ENTRY("eglWaitNative",egl_one);
    ENTRY("eglWaitClient",egl_one);
    ENTRY("eglReleaseThread",egl_one);
    ENTRY("eglBindAPI",egl_one);
    ENTRY("eglQueryAPI",egl_api);
    ENTRY("eglBindTexImage",egl_one);
    ENTRY("eglReleaseTexImage",egl_one);
    ENTRY("eglQueryString",egl_query_string);
    ENTRY("eglGetProcAddress",egl_proc);
#ifdef RDG_PERF
    ENTRY("glFinish",guest_finish);
    ENTRY("glFlush",guest_flush);
    ENTRY("glReadPixels",guest_read_pixels);
    ENTRY("glBufferData",guest_buffer_data);
    ENTRY("glBufferSubData",guest_buffer_sub_data);
#endif
    ENTRY("glGetString",gles_string);
    ENTRY("glClear",guest_clear);
    ENTRY("glColor4f",guest_color);
    ENTRY("glColor4x",guest_color_x);
    ENTRY("glColor4ub",guest_color_ub);
    ENTRY("glActiveTexture",guest_active);
    ENTRY("glBindTexture",guest_bind_texture);
    ENTRY("glVertexPointer",guest_vertex_pointer);
    ENTRY("glTexCoordPointer",guest_uv_pointer);
    ENTRY("glDrawElements",guest_draw_elements);
    ENTRY("glDrawArrays",guest_draw_arrays);
    ENTRY("glTexImage2D",guest_tex_image);
    ENTRY("glTexSubImage2D",guest_tex_sub_image);
    ENTRY("glDeleteTextures",guest_delete_textures);
    ENTRY("glBindVertexArray",guest_bind_vao);
    ENTRY("glBindVertexArrayOES",guest_bind_vao);
    ENTRY("glDeleteVertexArrays",guest_delete_vaos);
    ENTRY("glDeleteVertexArraysOES",guest_delete_vaos);
#undef ENTRY
    /* Genuine vitaGL implementation; reference-specific GLES conversion,
       texture expansion and batching still require differential tests. */
    if(name[0]=='g'&&name[1]=='l')return (uintptr_t)vglGetProcAddress(name);
    return 0;
}
