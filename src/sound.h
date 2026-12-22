#ifndef SOUND_H
#define SOUND_H
#include "fix.h"
#include "assets.h"
void snd_init(void);
void snd_volume(int sfx, int music); /* 0..10 */
void snd_play(int s);
void snd_play_at(int s, vec3 p);
void snd_loop(int s, int on); /* drill and jetpack */
void snd_stop_loops(void);
void snd_music(int n); /* 0..4; plays once */
void snd_update(void); /* keeps the music buffer filled */
#endif
