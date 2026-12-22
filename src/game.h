#ifndef GAME_H
#define GAME_H
#include "gfx.h"
#include "sound.h"

#define TICK 1092 /* 1/60 s in 16.16 */
extern const rgb rgb_white, rgb_black;

/* controls: the PC's keys and mouse as actions */
typedef struct {
	int move_x, move_z; /* -128..127: strafe, forward */
	int look_x, look_y; /* -128..127 */
	u8 mine, mine_hit, use, use_hit, jump, jump_hit;
	u32 hit, held; /* raw controller bits */
} input_t;
extern input_t in;
void input_poll(int menu, fix dt);

/* inventory */
typedef struct {
	u8 item;
	u8 pad;
	short amount;
} stack;
typedef struct {
	stack inv[5][10]; /* row 0 is the hotbar */
	stack suit[3];    /* jetpack, battery, helmet */
	stack asm_in[9], asm_out, scan, held;
	int sel;
} inventory;
void inv_default(inventory *v, int creative);
int inv_has_space(const inventory *v, int item);
int inv_add(inventory *v, int item, int amount);
int inv_recipe(const inventory *v); /* index or -1 */
void inv_refresh_output(inventory *v);
int inv_craft(inventory *v, int to_hand);
void inv_click(inventory *v, stack *s, int right, int creative);
int item_is_sprite(int item);
int item_is_disk(int item);
#define ITEM_DRILL(i) ((i) >= I_DRILL_T1 && (i) <= I_DRILL_T3)
#define ITEM_PISTOL(i) ((i) >= I_SLUG_PISTOL_T1 && (i) <= I_SLUG_PISTOL_T3)
#define ITEM_BLOCK(i) (!item_is_sprite(i) && !ITEM_DRILL(i) && !ITEM_PISTOL(i))
#define ITEM_STACKS(i) ((i) < I_CAMERA)

/* entities */
enum { E_NONE, E_PLAYER, E_SLUG, E_MINILIGHT, E_ITEM, E_GREEN, E_BROWN, E_BLUE, E_GIRAFFE, E_ASTRONAUT, E_TURRET };
enum { A_NONE, A_LEFT, A_RIGHT, A_MOVE, A_CHASE, A_ATTACK };
typedef struct {
	u8 type, dead, gone, grounded; /* gone: death animation over, slot can go */
	u8 ice, action, level, friendly;
	u8 dropped, damageable, item, flying;
	short amount, health;
	int id, target;
	vec3 pos, vel, ext, mv; /* mv: the velocity the current action asks for */
	vec3 last;
	ang yaw;
	fix roll, timer, pain, dead_for, walk, spread, life, bob;
	signed char nx, ny, nz; /* minilights: the side they hang on */
	u8 steal_item;
	short steal_amount;
} entity;
#define MAX_ENT 96
extern entity ents[MAX_ENT];

entity *ent_new(int type, fix x, fix y, fix z);
entity *ent_find(int id);
entity *ent_drop(int item, int amount, vec3 pos, int spread);
void ent_shoot(vec3 pos, vec3 vel, int source, int damage);
void ent_reset(void);
void ent_tick(void); /* 1/60 s of physics for everything, the player included */
void ent_think(fix dt);
void ent_draw(void);
void ent_damage(entity *e, int amount);
void ent_wildlife(chunk_t *c, int first_time);
void ent_event(void);
int ent_count(void);
void ent_minilight_removed(int x, int y, int z);
entity *ent_minilight_at(int x, int y, int z);

typedef struct {
	int health, suit, jetpack, dead;
	ang yaw, pitch;
	fix pain, t_health, t_suit, t_jet, t_fly, fly_anim, fall;
	fix t_punch, t_drill, t_charge, bob, arm_ext, arm_bob, arm_shake, bit_ext, bit_rot, bit_speed, gun_base, gun_slide;
	vec3 wish;
	int flying, jumping, was_grounded, control;
	inventory inv;
} player_t;
extern player_t pl;
extern entity *pe;

typedef struct {
	int used, started;
	moon_settings ms;
	rgb fog;
	fix time_frac;
	int time_ms;
	player_t p;
	vec3 pos;
	int chunks;
} moon_t;
extern moon_t moons[4];
extern int cur_moon_id;
extern int sel_on, sel_x, sel_y, sel_z, adj_x, adj_y, adj_z;
extern fix mine_progress;
extern char alert_text[40];
extern fix alert_time;

typedef struct {
	int sfx, music, sense, view, gui, debug, invert;
} options_t;
extern options_t opt;

void player_reset(int creative);
void player_think(fix dt);
void player_tick(void);
void player_damage(int amount);
int player_max_jet(void);
void player_draw(void);
void rules_think(fix dt);
void moon_think(fix dt);
ang sky_angle(void);
int light_phase(void);
rgb fog_color(void);
void explode(vec3 pos);
void show_alert(const char *s);
#endif
