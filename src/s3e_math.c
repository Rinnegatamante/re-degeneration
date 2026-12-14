#include "s3e_math.h"
#if defined(__ARM_NEON) && !defined(RDG_SCALAR_MATH)
#include <arm_neon.h>
#define RDG_NEON 1
#endif
/* Original Q12 routines truncate the product/sum to 32 bits BEFORE the
 * arithmetic shift, except the wide cross product branch. Use unsigned
 * arithmetic to preserve wraparound, never saturate or round. */
static inline int32_t q12(uint32_t x){return (int32_t)x>>12;}
static inline uint32_t abs_bits(uint32_t x){return x&0x80000000u?0u-x:x;}
#ifdef RDG_NEON
/* Exactly 12 bytes: do not read a fourth component past the object. */
static inline int32x4_t load3(const int32_t *p){return vld1q_lane_s32(p+2,vcombine_s32(vld1_s32(p),vdup_n_s32(0)),2);}
static inline void store3(int32_t *p,int32x4_t v){vst1_s32(p,vget_low_s32(v));vst1q_lane_s32(p+2,v,2);}
#endif
void *rdg_q12_transform(int32_t *dst,const int32_t *m,const int32_t *v)
{
#ifdef RDG_NEON
    /* Column-major 3x3 matrix followed by three translation words. */
    int32x4_t r=vmulq_n_s32(load3(m),v[0]);
    r=vmlaq_n_s32(r,load3(m+3),v[1]);r=vmlaq_n_s32(r,load3(m+6),v[2]);
    store3(dst,vaddq_s32(vshrq_n_s32(r,12),load3(m+9)));
#else
    uint32_t x=v[0],y=v[1],z=v[2];uint32_t t[3];
    for(int i=0;i<3;i++)t[i]=(uint32_t)q12((uint32_t)m[i]*x+(uint32_t)m[i+3]*y+(uint32_t)m[i+6]*z)+(uint32_t)m[i+9];
    for(int i=0;i<3;i++)dst[i]=(int32_t)t[i];
#endif
    return dst;
}
void *rdg_q12_scale(int32_t *dst,const int32_t *v,int32_t scale)
{
#ifdef RDG_NEON
    store3(dst,vshrq_n_s32(vmulq_n_s32(load3(v),scale),12));
#else
    uint32_t t[3];for(int i=0;i<3;i++)t[i]=(uint32_t)q12((uint32_t)v[i]*(uint32_t)scale);
    for(int i=0;i<3;i++)dst[i]=(int32_t)t[i];
#endif
    return dst;
}
void *rdg_q12_add(int32_t *dst,const int32_t *a,const int32_t *b)
{
#ifdef RDG_NEON
    store3(dst,vaddq_s32(load3(a),load3(b)));
#else
    uint32_t t[3];for(int i=0;i<3;i++)t[i]=(uint32_t)a[i]+(uint32_t)b[i];for(int i=0;i<3;i++)dst[i]=(int32_t)t[i];
#endif
    return dst;
}
void *rdg_q12_sub(int32_t *dst,const int32_t *a,const int32_t *b)
{
#ifdef RDG_NEON
    store3(dst,vsubq_s32(load3(a),load3(b)));
#else
    uint32_t t[3];for(int i=0;i<3;i++)t[i]=(uint32_t)a[i]-(uint32_t)b[i];for(int i=0;i<3;i++)dst[i]=(int32_t)t[i];
#endif
    return dst;
}
int32_t rdg_q12_dot(const int32_t *a,const int32_t *b)
{
    return q12((uint32_t)a[0]*(uint32_t)b[0]+(uint32_t)a[1]*(uint32_t)b[1]+(uint32_t)a[2]*(uint32_t)b[2]);
}
void *rdg_q12_cross(int32_t *dst,const int32_t *a,const int32_t *b)
{
    uint32_t x=a[0],y=a[1],z=a[2],u=b[0],v=b[1],w=b[2];
    uint32_t magnitude=abs_bits(x)|abs_bits(y)|abs_bits(z)|abs_bits(u)|abs_bits(v)|abs_bits(w);
    uint32_t r[3];
    /* Preserve signed comparison and the original 32-bit negation of the
       second operand, including INT_MIN. Wide addition wraps modulo 2^64. */
    if((int32_t)magnitude>32768){
        r[0]=(uint32_t)(((uint64_t)((int64_t)(int32_t)(0u-v)*(int32_t)z)+(uint64_t)((int64_t)(int32_t)w*(int32_t)y))>>12);
        r[1]=(uint32_t)(((uint64_t)((int64_t)(int32_t)(0u-w)*(int32_t)x)+(uint64_t)((int64_t)(int32_t)u*(int32_t)z))>>12);
        r[2]=(uint32_t)(((uint64_t)((int64_t)(int32_t)(0u-u)*(int32_t)y)+(uint64_t)((int64_t)(int32_t)v*(int32_t)x))>>12);
    }else{
        r[0]=(uint32_t)q12(y*w-z*v);r[1]=(uint32_t)q12(z*u-x*w);r[2]=(uint32_t)q12(x*v-y*u);
    }
    for(int i=0;i<3;i++)dst[i]=(int32_t)r[i];
    return dst;
}
uint64_t rdg_mul64(uint64_t a,uint64_t b){return a*b;}
/* The original quaternion routines preserve every intermediate truncation.
 * Do not substitute a floating-point rotation or fuse these shifts. */
static inline uint64_t signed_word(int32_t x){return (uint64_t)(int64_t)x;}
static inline uint64_t sar64(uint64_t v,unsigned n){return (uint64_t)((int64_t)v>>n);}
static inline uint32_t q30_mul(int32_t a,int32_t b){return (uint32_t)sar64(signed_word(a)*signed_word(b),30);}
void *rdg_q30_quat_mul(int32_t *dst,const int32_t *a,const int32_t *b)
{
    uint32_t r[4];
    r[0]=q30_mul(a[0],b[0])-q30_mul(a[1],b[1])-q30_mul(a[2],b[2])-q30_mul(a[3],b[3]);
    r[1]=q30_mul(a[0],b[1])+q30_mul(a[1],b[0])+q30_mul(a[2],b[3])-q30_mul(a[3],b[2]);
    r[2]=q30_mul(a[0],b[2])+q30_mul(a[2],b[0])+q30_mul(a[3],b[1])-q30_mul(a[1],b[3]);
    r[3]=q30_mul(a[0],b[3])+q30_mul(a[3],b[0])+q30_mul(a[1],b[2])-q30_mul(a[2],b[1]);
    for(int i=0;i<4;i++)dst[i]=(int32_t)r[i];
    return dst;
}
void *rdg_q30_rotate(int32_t *dst,const int32_t *q,const int32_t *v)
{
    uint64_t a=signed_word(q[0]),b=signed_word(q[1]),c=signed_word(q[2]),d=signed_word(q[3]);
    uint64_t x=signed_word(v[0]),y=signed_word(v[1]),z=signed_word(v[2]);
    uint64_t A=sar64(d*y+a*x-c*z,12),B=sar64(b*z+a*y-d*x,12),C=sar64(c*x+a*z-b*y,12);
    uint64_t r[3];
    r[0]=sar64(A*a,30)+sar64(sar64(b*x,12)*b,30)-sar64(C*c,30)+sar64(B*d,30);
    r[1]=sar64(B*a,30)+sar64(sar64(c*y,12)*c,30)-sar64(A*d,30)+sar64(C*b,30);
    r[2]=sar64(C*a,30)+sar64(sar64(d*z,12)*d,30)-sar64(B*b,30)+sar64(A*c,30);
    for(int i=0;i<3;i++)dst[i]=(int32_t)(uint32_t)(r[i]>>18);
    return dst;
}
