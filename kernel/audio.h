#ifndef DEVIL_AUDIO_H
#define DEVIL_AUDIO_H

void audio_init(void);
const char *audio_status(void);
unsigned audio_volume(void);
void audio_adjust_volume(int delta);
int audio_play_test(void);
int audio_test_input(unsigned *peak);

#endif
