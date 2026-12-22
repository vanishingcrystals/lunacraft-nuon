/* NISE; music is 12 kHz IMA ADPCM streamed into a looping voice */
#include "game.h"
#include <nuon/nise.h>
#include <nuon/cache.h>
#include <string.h>

#define RING 16384 /* samples: 1.37 s */
#define LEAD 10240
static short ring[RING] __attribute__((aligned(32)));
static int ready, vsfx, vmus;
static int loop_voice[S_COUNT];
static struct {
	int on, voice, n, pos, len, pred, idx;
	u32 t0;
	int wrote;
} mus;

static u32 now_ms(void)
{
	long s, u;
	return _TimeElapsed(&s, &u);
}

void snd_init(void)
{
	int i;
	ready = AUDIOInit() != 0;
	for (i = 0; i < S_COUNT; i++)
		loop_voice[i] = -1;
	kprintf("audio %s\n", ready ? "ok" : "not available");
	if (ready)
		AUDIOMixer(0x40000000, 0x40000000);
}

void snd_volume(int sfx, int music)
{
	vsfx = sfx * (0x7ffffff0 / 10);
	vmus = music * (0x7ffffff0 / 10);
	if (mus.on)
		PCMSetVolume(mus.voice, vmus);
}

static int play(int s, int vol, int loop)
{
	PCMHEAD h;
	PCMPOS p;
	if (!ready || vol <= 0)
		return -1;
	memset(&h, 0, sizeof h);
	memset(&p, 0, sizeof p);
	h.PCMWaveBegin = (unsigned long)(asset_sfx + sfx_table[s][0]);
	h.PCMLength = sfx_table[s][1];
	h.PCMLoopBegin = 0;
	h.PCMLoopEnd = sfx_table[s][1];
	h.PCMBaseFreq = 0x1000; /* 24 kHz */
	h.PCMControl = loop;
	return (int)PCMPlaySample(-1, &h, &p, vol, 0);
}

void snd_play(int s)
{
	play(s, vsfx, 0);
}

void snd_play_at(int s, vec3 p)
{
	vec3 d;
	fix l, g;
	int v;
	d.x = p.x - cam_pos.x;
	d.y = p.y - cam_pos.y;
	d.z = p.z - cam_pos.z;
	l = vlen(d);
	if (l > 40 << 16)
		return;
	g = l < 2 << 16 ? 65536 : fx_div(2 << 16, l);
	v = play(s, FMUL(vsfx, g), 0);
	if (v >= 0 && l > 65536)
		PCMSetPanLR(v, fx_div(FMUL(d.x, cam_right.x) + FMUL(d.z, cam_right.z), l) * 12000);
}

void snd_loop(int s, int on)
{
	if (on && loop_voice[s] < 0)
		loop_voice[s] = play(s, vsfx / 2, 1);
	else if (!on && loop_voice[s] >= 0) {
		PCMVoiceOff(loop_voice[s]);
		loop_voice[s] = -1;
	}
}
void snd_stop_loops(void)
{
	int i;
	for (i = 0; i < S_COUNT; i++)
		snd_loop(i, 0);
}

static void decode(int n)
{
	static const signed char adj[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
	const u8 *src = asset_music + music_table[mus.n][0];
	int p = mus.pred, ix = mus.idx, w = mus.wrote & (RING - 1), first = w;
	while (n-- > 0) {
		if (mus.pos < mus.len) {
			int b = src[mus.pos >> 1], c = mus.pos & 1 ? b & 15 : b >> 4, st = adpcm_steps[ix], q = st >> 3;
			mus.pos++;
			if (c & 4)
				q += st;
			if (c & 2)
				q += st >> 1;
			if (c & 1)
				q += st >> 2;
			p += c & 8 ? -q : q;
			p = CLAMP(p, -32768, 32767);
			ix += adj[c & 7];
			ix = CLAMP(ix, 0, 88);
			ring[w] = (short)p;
		} else
			ring[w] = 0;
		mus.wrote++;
		w = (w + 1) & (RING - 1);
	}
	mus.pred = p;
	mus.idx = ix;
	if (w > first)
		_DCacheSyncRegion(&ring[first], &ring[w]);
	else {
		_DCacheSyncRegion(&ring[first], &ring[RING]);
		if (w)
			_DCacheSyncRegion(&ring[0], &ring[w]);
	}
}

void snd_music(int n)
{
	PCMHEAD h;
	PCMPOS p;
	if (!ready)
		return;
	if (mus.on) {
		PCMVoiceOff(mus.voice);
		mus.on = 0;
	}
	memset(&mus, 0, sizeof mus);
	mus.n = n;
	mus.len = music_table[n][1];
	decode(LEAD);
	memset(&h, 0, sizeof h);
	memset(&p, 0, sizeof p);
	h.PCMWaveBegin = (unsigned long)ring;
	h.PCMLength = RING;
	h.PCMLoopEnd = RING;
	h.PCMLoopBegin = 0;
	h.PCMBaseFreq = 0x800; /* 12 kHz */
	h.PCMControl = 1;
	mus.voice = (int)PCMPlaySample(-1, &h, &p, vmus, 0);
	mus.t0 = now_ms();
	mus.on = mus.voice >= 0;
}

void snd_update(void)
{
	int played, need;
	if (!mus.on)
		return;
	played = (int)(now_ms() - mus.t0) * 12;
	if (played > mus.len + LEAD) {
		PCMVoiceOff(mus.voice);
		mus.on = 0;
		return;
	}
	if (played > mus.wrote)
		mus.wrote = played;
	need = played + LEAD - mus.wrote;
	if (need > 0)
		decode(MIN(need, 6000));
}
