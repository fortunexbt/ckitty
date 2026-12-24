#ifndef CK_H
#define CK_H

/* ckitty core. No allocation, no I/O, no clock, no globals: every function
 * works on memory the caller owns, so the terminal program, the tests and the
 * browser run the same cat. */

#include <stddef.h>
#include <stdint.h>

/* ---------- random numbers ---------- */

typedef struct { uint64_t s; } ck_rng;

uint64_t ck_mix(uint64_t x);
uint32_t ck_rand(ck_rng* r);
float ck_randf(ck_rng* r);              /* [0, 1) */
int ck_randn(ck_rng* r, int n);         /* [0, n) */

/* ---------- genome ---------- */

/* 64 bits that hold two copies of every locus, plus a little developmental
 * noise. Printed as 13 characters of Crockford base 32. */
typedef uint64_t ck_genome;

typedef enum {
    CK_LOCUS_O,    /* orange, on X:  0 o   1 O            */
    CK_LOCUS_B,    /* TYRP1:         0 B   1 b   2 b'     */
    CK_LOCUS_D,    /* MLPH:          0 D   1 d            */
    CK_LOCUS_A,    /* ASIP:          0 A   1 a            */
    CK_LOCUS_T,    /* LVRN (Taqpep): 0 Mc  1 mc           */
    CK_LOCUS_TI,   /* DKK4, ticked:  0 +   1 Ti           */
    CK_LOCUS_SP,   /* spot modifier: 0 sp  1 Sp           */
    CK_LOCUS_I,    /* silver:        0 i   1 I            */
    CK_LOCUS_W,    /* KIT:           0 w   1 ws  2 W      */
    CK_LOCUS_C,    /* TYR:           0 C   1 cb  2 cs     */
    CK_LOCUS_L,    /* FGF5:          0 L   1 l            */
    CK_LOCUS_WX,   /* white extent, additive 0..7         */
    CK_LOCUS_EYE,  /* eye pigment, additive 0..7          */
    CK_LOCUS_SIZE, /* build, additive 0..7                */
    CK_LOCI
} ck_locus;

typedef enum { CK_XX, CK_XY, CK_XXY } ck_karyotype;

typedef struct {
    uint8_t a[CK_LOCI][2];  /* [0] from the mother, [1] from the father */
    uint8_t karyotype;
    uint16_t noise;         /* 12 bits: which X went quiet where, and so on */
} ck_genes;

#define CK_CODE_LEN 13

ck_genome ck_genome_from_seed(uint32_t seed);
ck_genome ck_genome_pack(const ck_genes* g);
int ck_genome_unpack(ck_genome genome, ck_genes* out);  /* 0 if invalid */
void ck_genome_code(ck_genome genome, char out[CK_CODE_LEN + 1]);
/* Accepts a decimal 32-bit seed or a 13 character code. */
int ck_genome_parse(const char* text, size_t len, ck_genome* out);
int ck_allele_count(ck_locus locus);
const char* ck_allele_name(ck_locus locus, int allele);
const char* ck_locus_name(ck_locus locus);

/* One kitten. Returns 0 when the pair cannot breed. */
int ck_cross(ck_genome queen, ck_genome tom, ck_rng* rng, ck_genome* kitten);
#define CK_LITTER_MAX 7
int ck_litter(ck_genome queen, ck_genome tom, uint32_t number, ck_genome out[CK_LITTER_MAX]);
uint32_t ck_next_seed_of(uint32_t seed, ck_karyotype sex);

/* ---------- phenotype ---------- */

typedef enum { CK_SOLID, CK_MACKEREL, CK_BLOTCHED, CK_SPOTTED, CK_TICKED } ck_pattern;
typedef enum { CK_NO_WHITE, CK_LOW_WHITE, CK_HIGH_WHITE, CK_ALL_WHITE } ck_white;
typedef enum { CK_FULL_COLOR, CK_SEPIA, CK_MINK, CK_POINTED } ck_point;
typedef enum { CK_NOT_ORANGE, CK_ORANGE, CK_TORTIE } ck_orange;
typedef enum { CK_EYE_GREEN, CK_EYE_HAZEL, CK_EYE_GOLD, CK_EYE_COPPER, CK_EYE_BLUE, CK_EYE_AQUA } ck_eye;

typedef struct { float r, g, b; } ck_color;

typedef struct {
    ck_genome genome;
    uint8_t karyotype;
    uint8_t pigment;   /* 0 black, 1 chocolate, 2 cinnamon */
    uint8_t dilute;
    uint8_t orange;    /* ck_orange */
    uint8_t agouti;    /* tabby shows on black areas */
    uint8_t pattern;   /* ck_pattern the cat carries */
    uint8_t broken;    /* mackerel stripes that break up */
    uint8_t bars;      /* ticked cats with one copy keep leg bars */
    uint8_t silver;
    uint8_t white;     /* ck_white */
    uint8_t point;     /* ck_point */
    uint8_t longhair;
    uint8_t eye_left, eye_right;
    float white_extent;
    float tortie_bias;
    float size;        /* 0.92 .. 1.08 */
    uint32_t salt;
    ck_color dark, dark_ground, red, red_ground, body_light;
} ck_coat;

void ck_coat_from_genome(ck_genome genome, ck_coat* out);
int ck_coat_describe(const ck_coat* c, char* out, size_t cap);
int ck_coat_ems(const ck_coat* c, char* out, size_t cap);
const char* ck_cat_name(ck_genome genome);

typedef enum { CK_PART_BODY, CK_PART_HEAD, CK_PART_MUZZLE, CK_PART_EAR, CK_PART_FORE, CK_PART_HIND, CK_PART_TAIL } ck_part;

/* Colour of one point of fur. t runs along the part, n is the direction the
 * fur faces and p its place on the cat at rest, both in the cat's own axes:
 * x forward, y up, z to its right. */
ck_color ck_coat_at(const ck_coat* c, ck_part part, float t, const float n[3], const float p[3]);

/* ---------- pose ---------- */

typedef enum {
    P_HIP_X, P_HIP_Y, P_HIP_Z, P_CHEST_X, P_CHEST_Y, P_CHEST_Z,
    P_ARCH, P_BEND, P_GIRTH, P_ROLL,
    P_HEAD_X, P_HEAD_Y, P_HEAD_Z, P_YAW, P_PITCH, P_TILT,
    P_FL_X, P_FL_Y, P_FL_Z, P_FR_X, P_FR_Y, P_FR_Z,
    P_HL_X, P_HL_Y, P_HL_Z, P_HR_X, P_HR_Y, P_HR_Z, P_HOCK,
    P_TAIL_UP, P_TAIL_CURL, P_TAIL_HOOK, P_TAIL_YAW, P_TAIL_SWEEP, P_PUFF,
    P_EAR_L, P_EAR_R, P_LID, P_PUPIL, P_MOUTH, P_GAZE_X, P_GAZE_Y,
    P_COUNT
} ck_param;

typedef struct { float v[P_COUNT]; } ck_pose;

typedef enum {
    CK_POSE_STAND, CK_POSE_SIT, CK_POSE_LOAF, CK_POSE_CURL, CK_POSE_FLOP,
    CK_POSE_CROUCH, CK_POSE_STRETCH, CK_POSE_ARCH, CK_POSE_LEAP, CK_POSE_TUCK,
    CK_POSE_COUNT
} ck_pose_id;

void ck_pose_get(ck_pose_id id, ck_pose* out);
const char* ck_pose_name(ck_pose_id id);

/* ---------- picture ---------- */

#define CK_PIC_W 160
#define CK_PIC_H 128
#define CK_MAX_BALLS 220

typedef struct {
    float x, y, z, r;    /* on screen, z toward the viewer */
    float rest[3];
    float t;
    uint8_t part;
    uint8_t frame;       /* 0 body axes, 1 head axes */
} ck_ball;

typedef struct {
    float dir[3];        /* toward the light, on screen axes */
    ck_color key, fill;
} ck_light;

typedef struct {
    int w, h;
    float ox, oy;        /* where the cat's ground point sits, in pixels */
    float scale;         /* pixels per unit */
    float heading;       /* 0 faces right, pi/2 faces the viewer, pi left */
    float age;           /* 0 kitten .. 1 adult */
    ck_light light;
} ck_view;

typedef struct {
    ck_ball ball[CK_MAX_BALLS];
    int balls;
    float depth[CK_PIC_W * CK_PIC_H];
    int16_t hit[CK_PIC_W * CK_PIC_H];
    uint8_t rgba[CK_PIC_W * CK_PIC_H * 4];
    int x0, y0, x1, y1;  /* drawn bounds, x1 and y1 exclusive */
    float head_x, head_y, mouth_x, mouth_y;
    float eye_x[2], eye_y[2], lid;
    int eyes;            /* bit per eye that faces the viewer */
} ck_pic;

void ck_view_default(ck_view* v);
void ck_draw(ck_pic* pic, const ck_view* view, const ck_coat* coat, const ck_pose* pose);

/* ---------- mind ---------- */

typedef enum {
    CK_SLEEP, CK_LOAF, CK_WATCH, CK_GROOM, CK_EAT, CK_ROAM, CK_PLAY, CK_ZOOM,
    CK_KNEAD, CK_COMPANY, CK_KNOCK, CK_GIFT, CK_STRETCH, CK_ACTS
} ck_act;

/* What the body does the moment something happens, before any decision. */
typedef enum { CK_CALM, CK_EAR, CK_GLANCE, CK_STARTLE, CK_CHIRP, CK_PURR, CK_ANNOYED } ck_reflex;

typedef enum { CK_NOTE_EXIT, CK_NOTE_COMMIT, CK_NOTE_PET, CK_NOTE_HELLO } ck_note;

/* What the cat has gathered about your day. Counts and one duration: there is
 * no field a command, a path or a message could be kept in. */
typedef struct {
    int32_t day;           /* local day number, turning over at 04:00 */
    uint32_t ok, failed, commits, pets, waits;
    uint32_t streak;       /* failures in a row */
    uint32_t longest;      /* seconds */
} ck_tally;

typedef struct {
    /* Drives, all 0..1. */
    float energy, hunger, boredom, lonely, itch, trust;
    float nerves;          /* minutes */
    float strain;          /* how hard your last hour has been */
    float relief;
    uint8_t act;
    uint8_t reflex;
    float act_time, act_min;   /* seconds */
    float reflex_time;
    float pet_heat;        /* too much petting, too fast */
    float watched;         /* 1 while somebody is looking */
    uint8_t duty;          /* reporting on shells: no laps or hunts of its own */
    ck_rng rng;
    ck_tally tally;
} ck_mind;

typedef struct { float play, appetite, nap, nerve, affection; } ck_temper;

void ck_temper_from_genome(ck_genome genome, ck_temper* out);
void ck_mind_init(ck_mind* m, ck_genome genome);
void ck_mind_new_day(ck_mind* m, int32_t day);
/* Advance by dt seconds at the given local hour (0..24). */
void ck_mind_step(ck_mind* m, const ck_temper* t, float dt, float hour);
void ck_mind_note(ck_mind* m, const ck_temper* t, ck_note note, int status, float seconds);
void ck_mind_do(ck_mind* m, ck_act act, float seconds);
float ck_alertness(float hour);
const char* ck_act_name(int act);
int ck_day_words(const ck_mind* m, const char* name, float hour, char* out, size_t cap);

typedef struct { uint16_t minute; uint8_t note; uint8_t status; uint16_t seconds; } ck_event;
/* One simulated day from 04:00, one act per minute. */
void ck_day_run(ck_genome genome, uint32_t salt, const ck_event* events, int count,
                uint8_t acts[1440], uint8_t reflexes[1440], uint8_t strain[1440]);

/* ---------- your shells ---------- */

/* What the cat is telling you, least urgent first. Each has one movement, and
 * the five movements are chosen so they can be told apart without looking. */
typedef enum { CK_QUIET, CK_WORKING, CK_STUCK, CK_FAILING, CK_WAITING, CK_SIGNALS } ck_signal;

typedef struct {
    uint32_t id;           /* 0 is an empty slot */
    int64_t start;         /* a command has been running since; 0 when none is */
    int64_t end;           /* when the last one finished */
    uint32_t took;         /* how many seconds it took */
    uint32_t streak;       /* failures in a row here */
    uint32_t asked;        /* 1 when an agent said it needs you */
} ck_session;

#define CK_SESSIONS 8
#define CK_BUCKETS 34      /* two per doubling, up to about 36 hours */

typedef struct {
    ck_session session[CK_SESSIONS];
    uint32_t took[CK_BUCKETS];   /* how long your commands take: counts only */
} ck_shells;

void ck_shell_start(ck_shells* w, uint32_t id, int64_t now);
/* 0 when nothing was known to be running there; then nothing is recorded. */
int ck_shell_end(ck_shells* w, uint32_t id, int64_t now, int status, float seconds);
void ck_shell_ask(ck_shells* w, uint32_t id, int64_t now);
void ck_shell_drop(ck_shells* w, uint32_t id);
/* Has this one been running longer than your own history can explain? */
int ck_unusual(const ck_shells* w, int64_t seconds);
ck_signal ck_session_signal(const ck_shells* w, const ck_session* s, int64_t now);
/* The most urgent signal of all sessions, how many share it, and since when. */
ck_signal ck_shell_signal(const ck_shells* w, int64_t now, int* count, int* known, int64_t* since);
const char* ck_signal_name(int signal);
int ck_signal_parse(const char* name);   /* -1 when there is none */
const char* ck_signal_move(int signal);
int ck_shell_words(const ck_shells* w, int64_t now, char* out, size_t cap);

/* ---------- body ---------- */

/* Places a cat can stand, in cat units, y down like a page. The host builds
 * these: a floor and a sill in the terminal, the tops of letters on the page. */
enum { CK_COZY = 1, CK_HOME = 2, CK_BOWL = 4, CK_VIEW = 8, CK_LETTERS = 16 };
typedef struct { float x0, x1, y; int flags; } ck_ledge;
typedef struct { float x, y; int ledge; int there; } ck_thing;   /* something to push off */

#define CK_LEDGES 24
#define CK_THINGS 8
typedef struct {
    ck_ledge ledge[CK_LEDGES];
    int ledges;
    ck_thing thing[CK_THINGS];
    int things;
    float x0, y0, x1, y1;       /* the part anyone can see */
    int moth;                   /* is there one */
    float moth_x, moth_y;
} ck_world;

typedef enum { CK_EV_NONE, CK_EV_PUSHED, CK_EV_LANDED, CK_EV_CAUGHT, CK_EV_CHIRP, CK_EV_DROPPED } ck_event_kind;
typedef enum { CK_ON_GROUND, CK_GATHER, CK_IN_AIR, CK_ABSORB } ck_motion;

typedef struct {
    ck_coat coat;
    ck_temper temper;
    ck_mind mind;
    ck_pose now, speed, goal;
    float x, y, vx, vy;
    float heading, heading_speed, heading_goal;
    float age;
    uint8_t signal, shown_signal;
    float near, near_speed;     /* 0 in the room, 1 with its nose against the glass */
    int ledge;
    uint8_t motion;
    uint8_t shown_act;          /* act the body is performing */
    float motion_time, air_time;
    int dest_ledge;             /* -1 when it has arrived */
    float dest_x, land_x, pace;
    int land_ledge;
    float stride;               /* gait phase, in strides */
    float clock, beat;          /* seconds alive, seconds into this act on the spot */
    float blink, next_blink, twitch, next_twitch;
    int phase, count;           /* where in the act's little script it is */
    int carrying;
    int thing;
    int event, event_index;     /* for the host to read, then clear */
    ck_rng rng;
} ck_cat;

void ck_cat_init(ck_cat* c, ck_genome genome);
void ck_cat_place(ck_cat* c, const ck_world* w, int ledge, float x);
void ck_cat_step(ck_cat* c, const ck_world* w, float dt, float hour);
void ck_cat_go(ck_cat* c, const ck_world* w, int ledge, float x, float pace);
/* Skip to the end of whatever movement is under way (reduced motion). */
void ck_cat_settle(ck_cat* c, const ck_world* w);
int ck_ledge_below(const ck_world* w, float x, float y);

/* A moth. It flutters toward wherever it is led, or around on its own. */
typedef struct { float x, y, vx, vy, clock, goal_x, goal_y; int led; ck_rng rng; } ck_moth;
void ck_moth_init(ck_moth* m, float x, float y, uint32_t seed);
void ck_moth_step(ck_moth* m, float dt, float home_x, float home_y, float roam);

/* ---------- memory ---------- */

typedef struct {
    ck_genome genome;
    char name[24];
    int64_t born, seen;    /* unix seconds */
    ck_mind mind;
    ck_shells shells;
} ck_state;

#define CK_STATE_MAX 2048
int ck_state_write(const ck_state* s, char out[CK_STATE_MAX]);
int ck_state_read(ck_state* s, const char* text, size_t len);  /* 0 if it is not a ckitty file */
int ck_name_ok(const char* name);
/* Live the hours since the file was last touched, a minute at a time. */
void ck_state_catch_up(ck_state* s, int64_t now, int32_t utc_offset);
float ck_hour(int64_t now, int32_t utc_offset);
int32_t ck_day_number(int64_t now, int32_t utc_offset);

/* ---------- terminal picture ---------- */

typedef struct { uint8_t r, g, b, a; } ck_px;

typedef struct {
    uint32_t glyph;
    ck_px ink, paper;      /* a == 0 leaves the terminal's own colour */
} ck_cell;

#define CK_COLS 160
#define CK_ROWS 60

typedef enum { CK_COLOR_NONE, CK_COLOR_256, CK_COLOR_TRUE } ck_color_mode;

/* One cell is two pixels wide and four tall. */
void ck_cell_blocks(const ck_px block[8], ck_cell* out);
void ck_cell_ascii(const ck_px block[8], ck_cell* out);
/* The character for a cell that holds an eye or the nose, or 0. */
uint32_t ck_ascii_face(const ck_pic* pic, int x, int y);
size_t ck_utf8(uint32_t cp, char out[4]);
int ck_color_256(ck_px c);

typedef struct {
    int cols, rows;
    ck_world world;
    ck_moth moth;
    float thing_x, thing_y, thing_vy, thing_vx, thing_away;
    float floor;
    int window_x, window_y, window_w, window_h;
    ck_px px[CK_COLS * 2 * CK_ROWS * 4];
    ck_cell cell[CK_COLS * CK_ROWS];
} ck_room;

void ck_room_layout(ck_room* r, int cols, int rows);
void ck_room_step(ck_room* r, ck_cat* cat, float dt, float hour);
void ck_room_draw(ck_room* r, const ck_cat* cat, ck_pic* pic, float hour, float moon, int ascii);
void ck_room_text(ck_room* r, int col, int row, const char* utf8, ck_px ink);
/* A prompt-sized cat. Returns the number of columns it takes up. */
int ck_line(const ck_state* s, ck_color_mode mode, const char* open, const char* close, char* out, size_t cap);

/* ---------- what the terminal sends ---------- */

typedef struct { int key, mouse, x, y, button, press; } ck_input;

/* Takes one key or mouse report off the front; 0 means wait for more. */
size_t ck_input_next(const char* b, size_t n, ck_input* in);

/* ---------- the corner of your eye ---------- */

/* A model of what is left of a picture away from where you look. Detail finer
 * than the acuity at that angle is gone, and what remains is only known as
 * averages over pools half as wide as the angle (Bouma's rule): brightness,
 * contrast, colour, flicker and which way things move. */

#define CK_POOLS 9
#define CK_POOL_STATS 11
#define CK_FEATURES (CK_POOLS * CK_POOL_STATS)
#define CK_GRID 64

typedef struct {
    float degrees;         /* how far off to the side the picture is */
    float px_deg;          /* one pixel, in degrees of visual angle */
    int w, h;              /* picture, in pixels */
    int gw, gh, step;      /* after acuity */
    int pools;
    float pool_x[CK_POOLS], pool_y[CK_POOLS], pool_r;
    int frames;
    float last[CK_GRID * CK_GRID];
    float sum[CK_FEATURES], square[CK_FEATURES];
} ck_eye_view;

void ck_eye_open(ck_eye_view* e, int w, int h, float px_deg, float degrees);
/* One frame of w*h pixels; clear pixels take the given background. */
void ck_eye_frame(ck_eye_view* e, const ck_px* px, int stride, ck_px back);
/* What the glimpse adds up to. Returns the number of features. */
int ck_eye_close(const ck_eye_view* e, float out[CK_FEATURES]);

#define CK_CLASSES 5
typedef struct {
    int features, count[CK_CLASSES];
    float mean[CK_CLASSES][CK_FEATURES], var[CK_FEATURES];
} ck_observer;
/* Trains on glimpses labelled 0..4, then guesses new ones. Every feature is
 * seen through the same internal noise, in proportion to its size. */
void ck_observer_train(ck_observer* o, const float* rows, const uint8_t* labels, int n, int features, float weber, ck_rng* r);
int ck_observer_guess(const ck_observer* o, const float* row, float weber, ck_rng* r);

#endif
