#ifndef REDEGEN_AIRPLAY_AUDIO_H
#define REDEGEN_AIRPLAY_AUDIO_H
int redegen_sound_init(int stereo,int rate);
int redegen_sound_start(void);
void redegen_sound_stop(void);
void redegen_sound_volume(int volume);
#endif
