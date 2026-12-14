#ifndef REDEGEN_AIRPLAY_VIDEO_H
#define REDEGEN_AIRPLAY_VIDEO_H
int redegen_video_play(const char *path,int repeats,int x,int y,int w,int h);
void redegen_video_stop(void);
void redegen_video_request_skip(void);
int redegen_video_pause(void);
int redegen_video_resume(void);
int redegen_video_status(void);
int redegen_video_position(void);
void redegen_video_set_notify(void (*fn)(int));
/* Called on the game thread, immediately before presenting. */
void redegen_video_draw(void);
/* Some Airplay video loops yield without submitting a GL frame. */
void redegen_video_yield(void);
#endif
