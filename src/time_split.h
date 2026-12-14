#ifndef RDG_TIME_SPLIT_H
#define RDG_TIME_SPLIT_H
#include <stdint.h>
typedef struct { int64_t sec; int32_t usec; } rdg_time_parts;
static inline rdg_time_parts rdg_split_us(int64_t us)
{
    if((uint64_t)us<=UINT32_MAX){
        uint32_t t=(uint32_t)us,s=t/1000000u;
        return (rdg_time_parts){s,(int32_t)(t-s*1000000u)};
    }
    return (rdg_time_parts){us/1000000,(int32_t)(us%1000000)};
}
static inline rdg_time_parts rdg_split_realtime(int64_t offset,rdg_time_parts base,int64_t elapsed)
{
    if(offset<0||elapsed<0)return rdg_split_us(offset+elapsed);
    rdg_time_parts t=rdg_split_us(elapsed);t.sec+=base.sec;t.usec+=base.usec;
    if(t.usec>=1000000){t.usec-=1000000;t.sec++;}
    return t;
}
#endif
