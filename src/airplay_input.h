#ifndef REDEGEN_AIRPLAY_INPUT_H
#define REDEGEN_AIRPLAY_INPUT_H
#include <jni.h>
void redegen_input_init(jobject thread);
void redegen_input_poll(void);
void redegen_input_accel(int enabled);
void redegen_input_shutdown(void);
int redegen_keypad_enabled(void);
#endif
