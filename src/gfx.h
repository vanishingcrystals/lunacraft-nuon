#ifndef GFX_H
#define GFX_H
#include "world.h"
#include "assets.h"
#define SCR_W 320
#define SCR_H 240

typedef struct {
	u8 r, g, b;
} rgb;
typedef struct {
	fix m[3][3];
	vec3 t;
} mat34; /* rotation and scale 16.16, translation in blocks */

extern vec3 cam_pos;
extern vec3 cam_fwd, cam_right, cam_up;
extern int fog_far; /* blocks */
extern rgb fog_rgb;
extern int stat_quads, stat_clipped, stat_fields;

void gfx_init(void);
u8 *gfx_world_memory(void);
void gfx_set_camera(vec3 pos, ang yaw, ang pitch);
void gfx_begin(rgb clear); /* clears colour and depth */
int gfx_end(void);         /* swaps; returns the video fields the frame took */
void gfx_sync(void);
void gfx_light(int phase); /* rebuilds the light table; phase 0..11 */
void gfx_sky(ang sun);
void gfx_world(void);
void gfx_cracks(int x, int y, int z, int stage);

/* models: world matrices are relative to the moon, view matrices to the eye */
enum { SPACE_WORLD, SPACE_VIEW };
void gfx_model(int model, const mat34 *m, int space, rgb tint);
void gfx_block(int block, const mat34 *m, int space, rgb tint);
void gfx_item_card(int item, const mat34 *m, int space, rgb tint);

/* 2D; z is a layer, higher covers lower (0..15) */
void gfx_rect(int x, int y, int w, int h, rgb c);
void gfx_shade(int x, int y, int w, int h, rgb c, int alpha, int z); /* alpha 0 solid .. 255 clear */
void gfx_icon(int item, int x, int y, int size, int z);
int gfx_text(int x, int y, const char *s, rgb c, int z);  /* returns the width */
int gfx_text2(int x, int y, const char *s, rgb c, int z); /* double size */
int gfx_text_w(const char *s);
void gfx_title(int n);
void gfx_suit(int x, int y, int z);

void m_identity(mat34 *m);
void m_translate(mat34 *m, fix x, fix y, fix z);
void m_rotate(mat34 *m, int axis, ang a); /* 0 x, 1 y, 2 z */
void m_scale(mat34 *m, fix x, fix y, fix z);
#endif
