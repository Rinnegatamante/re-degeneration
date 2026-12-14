#ifndef REDEGEN_AIRPLAY_MUSIC_H
#define REDEGEN_AIRPLAY_MUSIC_H
int redegen_music_play(const char *path,int repeats);
void redegen_music_stop(void);
int redegen_music_pause(void);
int redegen_music_resume(void);
int redegen_music_status(void);
int redegen_music_position(void);
void redegen_music_volume(int v);
void redegen_music_set_notify(void (*notify)(int));
void redegen_music_poll(void);
#endif
