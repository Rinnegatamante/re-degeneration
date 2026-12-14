#ifndef RDG_S3E_MATH_H
#define RDG_S3E_MATH_H
#include <stdint.h>
#include <stddef.h>
void *rdg_q12_transform(int32_t *dst,const int32_t *matrix,const int32_t *v);
void *rdg_q12_scale(int32_t *dst,const int32_t *v,int32_t scale);
void *rdg_q12_add(int32_t *dst,const int32_t *a,const int32_t *b);
void *rdg_q12_sub(int32_t *dst,const int32_t *a,const int32_t *b);
void *rdg_q12_cross(int32_t *dst,const int32_t *a,const int32_t *b);
int32_t rdg_q12_dot(const int32_t *a,const int32_t *b);
uint64_t rdg_mul64(uint64_t a,uint64_t b);
void *rdg_q30_quat_mul(int32_t *dst,const int32_t *a,const int32_t *b);
void *rdg_q30_rotate(int32_t *dst,const int32_t *q,const int32_t *v);
#endif
