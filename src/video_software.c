#include "video_software.h"
#include "graphics.h"
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswresample/swresample.h>
#include <libavutil/opt.h>
#include <psp2/audioout.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/clib.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

/* Single producer for both queues, audio consumer on its own thread,
 * and texture uploads on the render thread. No GPU wait or readback. */
enum { VIDEO_SLOTS=16, AUDIO_CAPACITY=32768, AUDIO_BLOCK=1024, OUTPUT_RATE=48000 };
typedef struct { uint8_t *data; int64_t pts; } video_slot;
static struct {
    AVFormatContext *fmt;
    AVCodecContext *video,*audio;
    SwrContext *swr;
    AVIOContext *io;
    FILE *file;
    pthread_t decode_thread,audio_thread;
    int decode_created,audio_created,stop,done,error,paused,prepared,ready,audio_done;
    int vi,ai,w,h,vr,vw,vc,ar,aw,ac;
    uint64_t clock_start,pause_at;
    int64_t last_pts,next_pts,duration;
    unsigned decoded,presented,dropped,audio_frames,audio_underruns;
    unsigned empty_video_polls;
    uint64_t max_decode_us,max_present_gap,last_present_at;
    video_slot frames[VIDEO_SLOTS];
    int16_t pcm[AUDIO_CAPACITY*2];
} s;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static int stopped(void){return __atomic_load_n(&s.stop,__ATOMIC_ACQUIRE);}
static void fail(void){pthread_mutex_lock(&lock);s.error=1;pthread_mutex_unlock(&lock);}
static int io_read(void *opaque,uint8_t *buf,int n)
{
    FILE *f=opaque;size_t r=fread(buf,1,n,f);
    return r?(int)r:(ferror(f)?AVERROR(EIO):AVERROR_EOF);
}
static int64_t io_seek(void *opaque,int64_t off,int whence)
{
    FILE *f=opaque;
    if(whence==AVSEEK_SIZE){long p=ftell(f);if(p<0||fseek(f,0,SEEK_END))return AVERROR(EIO);long n=ftell(f);if(fseek(f,p,SEEK_SET))return AVERROR(EIO);return n;}
    whence&=~AVSEEK_FORCE;
    if(off>0x7fffffffLL||off< -0x80000000LL||fseek(f,(long)off,whence))return AVERROR(EIO);
    return ftell(f);
}
static AVCodecContext *open_codec(int index)
{
    AVStream *stream=s.fmt->streams[index];
    const AVCodec *codec=avcodec_find_decoder(stream->codecpar->codec_id);
    if(!codec)return NULL;
    AVCodecContext *ctx=avcodec_alloc_context3(codec);
    if(!ctx)return NULL;
    int rc=avcodec_parameters_to_context(ctx,stream->codecpar);
    if(rc>=0)rc=avcodec_open2(ctx,codec,NULL);
    if(rc<0){char error[128];av_strerror(rc,error,sizeof(error));sceClibPrintf("REDEGEN SWVIDEO: codec %d error %d %s\n",index,rc,error);avcodec_free_context(&ctx);return NULL;}
    return ctx;
}
static int queue_video(const AVFrame *f)
{
    if(f->format!=AV_PIX_FMT_YUV420P||f->width!=s.w||f->height!=s.h)return -1;
    while(!stopped()){
        pthread_mutex_lock(&lock);int full=s.vc==VIDEO_SLOTS;int slot=s.vw;pthread_mutex_unlock(&lock);
        if(full){sceKernelDelayThread(1000);continue;}
        uint8_t *dst=s.frames[slot].data;
        for(int y=0;y<s.h;y++)memcpy(dst+y*s.w,f->data[0]+y*f->linesize[0],s.w);
        dst+=s.w*s.h;
        for(int y=0;y<s.h/2;y++)for(int x=0;x<s.w/2;x++){
            dst[y*s.w+x*2]=f->data[2][y*f->linesize[2]+x];
            dst[y*s.w+x*2+1]=f->data[1][y*f->linesize[1]+x];
        }
        int64_t pts=f->best_effort_timestamp==AV_NOPTS_VALUE?s.next_pts:av_rescale_q(f->best_effort_timestamp,s.fmt->streams[s.vi]->time_base,(AVRational){1,1000000});
        if(pts<0)pts=0;
        s.frames[slot].pts=pts;s.next_pts=pts+33333;
        pthread_mutex_lock(&lock);s.last_pts=pts;s.vw=(slot+1)%VIDEO_SLOTS;s.vc++;s.decoded++;
        if(s.decoded<=4||s.decoded%120==0)sceClibPrintf("REDEGEN SWVIDEO: frame=%u pts=%lld queue=%d\n",s.decoded,(long long)pts,s.vc);
        pthread_mutex_unlock(&lock);
        return 0;
    }
    return -1;
}
static int queue_pcm(const int16_t *pcm,int count)
{
    while(count&&!stopped()){
        pthread_mutex_lock(&lock);
        int n=AUDIO_CAPACITY-s.ac;if(n>count)n=count;if(n>AUDIO_CAPACITY-s.aw)n=AUDIO_CAPACITY-s.aw;
        if(n){memcpy(s.pcm+s.aw*2,pcm,n*2*sizeof(*pcm));s.aw=(s.aw+n)%AUDIO_CAPACITY;s.ac+=n;}
        pthread_mutex_unlock(&lock);
        pcm+=n*2;count-=n;if(!n)sceKernelDelayThread(1000);
    }
    return count?-1:0;
}
static int queue_audio(const AVFrame *f)
{
    int capacity=swr_get_out_samples(s.swr,f->nb_samples);
    if(capacity<=0||capacity>32768)return -1;
    int16_t *pcm=malloc(capacity*2*sizeof(*pcm));if(!pcm)return -1;
    uint8_t *out=(uint8_t *)pcm;
    int n=swr_convert(s.swr,&out,capacity,(const uint8_t **)f->extended_data,f->nb_samples);
    int rc=n<0?-1:queue_pcm(pcm,n);free(pcm);return rc;
}
static int decode_packet(AVCodecContext *ctx,AVPacket *packet,AVFrame *frame,int video)
{
    uint64_t before=sceKernelGetProcessTimeWide();
    int rc=avcodec_send_packet(ctx,packet);if(rc<0&&rc!=AVERROR_EOF)return -1;
    while(!stopped()){
        rc=avcodec_receive_frame(ctx,frame);
        if(rc==AVERROR(EAGAIN)||rc==AVERROR_EOF)return 0;
        if(rc<0)return -1;
        uint64_t elapsed=sceKernelGetProcessTimeWide()-before;
        if(video&&elapsed>s.max_decode_us)s.max_decode_us=elapsed;
        int out=video?queue_video(frame):queue_audio(frame);av_frame_unref(frame);
        if(out<0)return -1;
    }
    return -1;
}
static void *decode_worker(void *arg)
{
    (void)arg;AVFrame *frame=av_frame_alloc();AVPacket *packet=av_packet_alloc();int rc=0;
    if(!frame||!packet)rc=-1;
    while(!rc&&!stopped()){
        int r=av_read_frame(s.fmt,packet);if(r==AVERROR_EOF)break;if(r<0){rc=-1;break;}
        if(packet->stream_index==s.vi)rc=decode_packet(s.video,packet,frame,1);
        else if(packet->stream_index==s.ai)rc=decode_packet(s.audio,packet,frame,0);
        av_packet_unref(packet);
    }
    if(!rc&&!stopped()){
        rc=decode_packet(s.video,NULL,frame,1);
        if(!rc&&s.audio)rc=decode_packet(s.audio,NULL,frame,0);
        if(!rc&&s.swr){int16_t tail[2048*2];uint8_t *out=(uint8_t *)tail;int n;while((n=swr_convert(s.swr,&out,2048,NULL,0))>0&&!stopped())if(queue_pcm(tail,n)<0)break;if(n<0)rc=-1;}
    }
    av_frame_free(&frame);av_packet_free(&packet);
    pthread_mutex_lock(&lock);s.done=1;if(rc&&!stopped())s.error=1;pthread_mutex_unlock(&lock);
    return NULL;
}
static void *audio_worker(void *arg)
{
    (void)arg;
    int port=sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM,AUDIO_BLOCK,OUTPUT_RATE,SCE_AUDIO_OUT_MODE_STEREO);
    if(port<0){sceClibPrintf("REDEGEN SWVIDEO: audio open %08x\n",port);fail();return NULL;}
    int16_t pcm[AUDIO_BLOCK*2] __attribute__((aligned(64)));
    int waiting=0;
    while(!stopped()){
        pthread_mutex_lock(&lock);
        int ready=s.ready&&!s.paused,n=s.ac<AUDIO_BLOCK?s.ac:AUDIO_BLOCK,done=s.done;
        if(!ready||(!done&&n<AUDIO_BLOCK)){
            if(ready&&!waiting)s.audio_underruns++;
            waiting=ready;pthread_mutex_unlock(&lock);sceKernelDelayThread(1000);continue;
        }
        waiting=0;
        if(!n&&done){pthread_mutex_unlock(&lock);break;}
        int first=n<AUDIO_CAPACITY-s.ar?n:AUDIO_CAPACITY-s.ar;
        memcpy(pcm,s.pcm+s.ar*2,first*2*sizeof(*pcm));
        if(first<n)memcpy(pcm+first*2,s.pcm,(n-first)*2*sizeof(*pcm));
        s.ar=(s.ar+n)%AUDIO_CAPACITY;s.ac-=n;
        pthread_mutex_unlock(&lock);
        if(n<AUDIO_BLOCK)memset(pcm+n*2,0,(AUDIO_BLOCK-n)*2*sizeof(*pcm));
        if(sceAudioOutOutput(port,pcm)<0){fail();break;}
        s.audio_frames+=n;
    }
    sceAudioOutReleasePort(port);pthread_mutex_lock(&lock);s.audio_done=1;pthread_mutex_unlock(&lock);return NULL;
}
void redegen_swvideo_close(void)
{
    __atomic_store_n(&s.stop,1,__ATOMIC_RELEASE);
    if(s.decode_created)pthread_join(s.decode_thread,NULL);
    if(s.audio_created)pthread_join(s.audio_thread,NULL);
    sceClibPrintf("REDEGEN SWVIDEO: decoded=%u presented=%u dropped=%u error=%d pcm_frames=%u audio_underruns=%u empty_polls=%u max_decode_us=%llu max_present_gap_us=%llu\n",
        s.decoded,s.presented,s.dropped,s.error,s.audio_frames,s.audio_underruns,s.empty_video_polls,
        (unsigned long long)s.max_decode_us,(unsigned long long)s.max_present_gap);
    for(int i=0;i<VIDEO_SLOTS;i++)free(s.frames[i].data);
    swr_free(&s.swr);avcodec_free_context(&s.video);avcodec_free_context(&s.audio);avformat_close_input(&s.fmt);
    if(s.io){av_freep(&s.io->buffer);avio_context_free(&s.io);}
    if(s.file)fclose(s.file);
    memset(&s,0,sizeof(s));
}
int redegen_swvideo_open(const char *path)
{
    const char *stage="file";int rc=0;
    memset(&s,0,sizeof(s));s.vi=s.ai=-1;
    s.file=fopen(path,"rb");if(!s.file)goto fail;
    stage="format allocation";
    s.fmt=avformat_alloc_context();if(!s.fmt)goto fail;
    uint8_t *buffer=av_malloc(32768);if(!buffer)goto fail;
    s.io=avio_alloc_context(buffer,32768,0,s.file,io_read,NULL,io_seek);
    if(!s.io){av_free(buffer);goto fail;}
    s.fmt->pb=s.io;s.fmt->flags|=AVFMT_FLAG_CUSTOM_IO;
    stage="demux open";rc=avformat_open_input(&s.fmt,NULL,av_find_input_format("mov"),NULL);if(rc<0)goto fail;
    stage="stream info";rc=avformat_find_stream_info(s.fmt,NULL);if(rc<0)goto fail;
    for(unsigned i=0;i<s.fmt->nb_streams;i++){
        AVCodecParameters *p=s.fmt->streams[i]->codecpar;
        if(s.vi<0&&p->codec_type==AVMEDIA_TYPE_VIDEO&&p->codec_id==AV_CODEC_ID_MPEG4)s.vi=(int)i;
        if(s.ai<0&&p->codec_type==AVMEDIA_TYPE_AUDIO&&p->codec_id==AV_CODEC_ID_AAC)s.ai=(int)i;
    }
    stage="video codec";if(s.vi<0||(s.video=open_codec(s.vi))==NULL)goto fail;
    s.w=s.video->width;s.h=s.video->height;
    if(!s.w||!s.h){s.w=s.fmt->streams[s.vi]->codecpar->width;s.h=s.fmt->streams[s.vi]->codecpar->height;}
    stage="dimensions";if(s.w<=0||s.h<=0||s.w>1920||s.h>1088||(s.w&7)||(s.h&1))goto fail;
    stage="frame allocation";
    for(int i=0;i<VIDEO_SLOTS;i++)if(!(s.frames[i].data=malloc((size_t)s.w*s.h*3/2)))goto fail;
    if(s.ai>=0){
        stage="audio codec";s.audio=open_codec(s.ai);if(!s.audio)goto fail;
        AVChannelLayout stereo=AV_CHANNEL_LAYOUT_STEREO;
        stage="resampler";rc=swr_alloc_set_opts2(&s.swr,&stereo,AV_SAMPLE_FMT_S16,OUTPUT_RATE,&s.audio->ch_layout,s.audio->sample_fmt,s.audio->sample_rate,0,NULL);
        if(rc>=0)rc=swr_init(s.swr);
        if(rc<0)goto fail;
        stage="audio thread";
        if(pthread_create(&s.audio_thread,NULL,audio_worker,NULL))goto fail;
        s.audio_created=1;
    }else s.audio_done=1;
    s.duration=s.fmt->duration>0?s.fmt->duration:0;
    stage="decoder thread";if(pthread_create(&s.decode_thread,NULL,decode_worker,NULL))goto fail;
    s.decode_created=1;
    sceClibPrintf("REDEGEN SWVIDEO: MPEG4 %dx%d audio=%d duration=%lld us\n",s.w,s.h,s.ai,(long long)s.duration);return 0;
fail:
    sceClibPrintf("REDEGEN SWVIDEO: open failed stage=%s rc=%d errno=%d video=%d audio=%d size=%dx%d\n",stage,rc,errno,s.vi,s.ai,s.w,s.h);redegen_swvideo_close();return -1;
}
static int64_t position_locked(void)
{
    if(!s.ready)return 0;
    return (int64_t)((s.paused?s.pause_at:sceKernelGetProcessTimeWide())-s.clock_start);
}
int redegen_swvideo_position(void){pthread_mutex_lock(&lock);int p=(int)(position_locked()/1000);pthread_mutex_unlock(&lock);return p;}
void redegen_swvideo_pause(int paused)
{
    pthread_mutex_lock(&lock);uint64_t now=sceKernelGetProcessTimeWide();
    if(paused&&!s.paused)s.pause_at=now;
    if(!paused&&s.paused&&s.ready)s.clock_start+=now-s.pause_at;
    s.paused=paused;pthread_mutex_unlock(&lock);
}
int redegen_swvideo_present(void)
{
    pthread_mutex_lock(&lock);
    if(s.error){pthread_mutex_unlock(&lock);return -1;}
    if(!s.ready){
        /* Warm the video texture and first overlay draw before starting
         * either audio or the presentation clock. The following call is
         * after the first real swap, so shader setup cannot eat frames. */
        if(s.prepared){
            s.ready=1;s.clock_start=sceKernelGetProcessTimeWide();if(s.paused)s.pause_at=s.clock_start;
            s.last_present_at=s.clock_start;
        }else{
            int buffered=(s.vc>=3&&(s.ai<0||s.ac>=4096))||s.vc==VIDEO_SLOTS||s.ac==AUDIO_CAPACITY||s.done;
            if(buffered&&s.vc){
                uint8_t *data=s.frames[s.vr].data;pthread_mutex_unlock(&lock);
                redegen_graphics_video_upload(data,s.w,s.h);
                pthread_mutex_lock(&lock);s.vr=(s.vr+1)%VIDEO_SLOTS;s.vc--;s.presented++;s.prepared=1;
            }else if(s.done&&!s.vc){pthread_mutex_unlock(&lock);return -1;}
            pthread_mutex_unlock(&lock);return 1;
        }
    }
    int64_t pos=position_locked();int error=s.error;
    if(error){pthread_mutex_unlock(&lock);return -1;}
    if(!s.paused&&s.ready){
        if(!s.vc&&!s.done)s.empty_video_polls++;
        while(s.vc>1&&s.frames[(s.vr+1)%VIDEO_SLOTS].pts<=pos){
            if(s.dropped<8)sceClibPrintf("REDEGEN SWVIDEO: late pts=%lld next=%lld clock=%lld queue=%d\n",(long long)s.frames[s.vr].pts,(long long)s.frames[(s.vr+1)%VIDEO_SLOTS].pts,(long long)pos,s.vc);
            s.vr=(s.vr+1)%VIDEO_SLOTS;s.vc--;s.dropped++;
        }
        if(s.vc&&s.frames[s.vr].pts<=pos){
            uint8_t *data=s.frames[s.vr].data;pthread_mutex_unlock(&lock);
            redegen_graphics_video_upload(data,s.w,s.h);
            pthread_mutex_lock(&lock);s.vr=(s.vr+1)%VIDEO_SLOTS;s.vc--;s.presented++;
            uint64_t now=sceKernelGetProcessTimeWide();
            if(s.last_present_at&&now-s.last_present_at>s.max_present_gap)s.max_present_gap=now-s.last_present_at;
            s.last_present_at=now;
        }
    }
    int ended=s.done&&!s.vc&&s.audio_done&&pos>=s.last_pts+33333;
    pthread_mutex_unlock(&lock);return ended?0:1;
}
