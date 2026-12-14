#ifndef REDEGEN_VIDEO_SOFTWARE_H
#define REDEGEN_VIDEO_SOFTWARE_H
#include <stdint.h>
int redegen_swvideo_open(const char *path);
void redegen_swvideo_close(void);
int redegen_swvideo_position(void);
void redegen_swvideo_pause(int paused);
/* Game thread only. Returns 1 while playing, 0 at EOF, -1 on failure. */
int redegen_swvideo_present(void);
#endif
