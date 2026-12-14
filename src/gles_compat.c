#include "gles_compat.h"
#include <string.h>

void rdg_guest_color(float rgba[4])
{
    /* Reference 0x81009c68: change dark-blue widget tint to gold. */
    if(rgba[0]<0.08f&&rgba[1]<0.08f&&rgba[2]>0.15f){
        float r=rgba[2]*1.6f;
        if(r>1.0f)r=1.0f;
        rgba[0]=r;rgba[1]=r*0.85f;rgba[2]=0.0f;
    }
}
unsigned rdg_clear_plan(unsigned mask,unsigned rgba_mask,int *partial_color)
{
    mask&=0x4100u;rgba_mask&=15u;
    if(!rgba_mask)mask&=~0x4000u;
    *partial_color=!!(mask&0x4000u)&&rgba_mask!=15u;
    return mask;
}
int rdg_menu_color_pair(uint32_t *normal,uint32_t *highlight)
{
    if(*highlight!=0xffc80000u)return 0;
    *highlight=0xff00d8ffu;
    if(*normal==0xff000000u)*normal=0xff0060c0u;
    return 1;
}
size_t rdg_draw_prompts(unsigned mode,const uint16_t *indices,size_t count,
    const void *vertices,size_t vertex_stride,const void *uv,size_t uv_stride,
    rdg_draw_prompt *out,size_t capacity)
{
    static const struct {int8_t row,col,icon;} cells[]={
        {0,0,0},{0,2,2},{0,3,4},{0,4,0},{0,6,1},{1,1,0},
        {1,4,0},{1,5,0},{1,6,0},{1,7,0},{2,0,0},{2,1,0},
        {2,2,0},{2,3,0},{2,5,0},{2,7,1},{3,0,1},{3,1,4},
        {3,2,0},{3,3,0},{3,4,0},{3,5,5},{3,6,0},{3,7,6}
    };
    if(!indices||!vertices||!uv||!out||count<3||vertex_stride<8||uv_stride<4)return 0;
    size_t n=0,group=mode==4?6:count;
    for(size_t i=0;i<count&&n<capacity&&n<24;){
        size_t end=count-i<group?count:i+group;
        float lx=1e30f,ly=1e30f,hx=-1e30f,hy=-1e30f;
        int lu=0x40000000,lv=lu,hu=-lu,hv=-lu;
        for(size_t j=i;j<end;j++){
            uint16_t index;int32_t v[2];int16_t t[2];
            memcpy(&index,indices+j,sizeof(index));
            memcpy(v,(const uint8_t *)vertices+(size_t)index*vertex_stride,sizeof(v));
            memcpy(t,(const uint8_t *)uv+(size_t)index*uv_stride,sizeof(t));
            float x=v[0]*(1.0f/65536.0f),y=v[1]*(1.0f/65536.0f);
            if(x<lx)lx=x;
            if(x>hx)hx=x;
            if(y<ly)ly=y;
            if(y>hy)hy=y;
            if(t[0]<lu)lu=t[0];
            if(t[0]>hu)hu=t[0];
            if(t[1]<lv)lv=t[1];
            if(t[1]>hv)hv=t[1];
        }
        int du=hu-lu,dv=hv-lv;
        if(du>0&&dv>0&&hx-lx>=8&&hx-lx<=160&&hy-ly>=8&&hy-ly<=160){
            int col=(lu+du/2)/du,row=(lv+dv/2)/dv;
            for(size_t k=0;k<sizeof(cells)/sizeof(*cells);k++){
                if(cells[k].row==row&&cells[k].col==col){
                    out[n++]=(rdg_draw_prompt){(int16_t)((lx+hx)*0.5f),(int16_t)((ly+hy)*0.5f),(uint8_t)cells[k].icon};
                    break;
                }
            }
        }
        if(count-end<=2)break;
        i=end;
    }
    return n;
}
