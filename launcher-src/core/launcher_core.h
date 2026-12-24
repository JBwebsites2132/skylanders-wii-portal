/* Platform-independent logic for the Skylanders picture launcher.
 * Everything here is plain C so it can be unit-tested on a PC. */
#ifndef LAUNCHER_CORE_H
#define LAUNCHER_CORE_H
#include <stdint.h>
#include <stddef.h>

#define LO_SLOTS      16
#define LO_EMPTY      0xFFFFu
#define LO_FILE_SIZE  64
#define MAX_FIGS      640
#define MAX_SECTIONS  64
#define GRID_COLS     5
#define GRID_ROWS     3

/* ---- loadout.bin (read by the cIOS portal module at game start) ------------------------------
 * 0:'E12L' 4:u32 version=1 8:u32 count 12:u32 0 16:16*u16 catalogue id (0xffff empty) 48:12*0 60:u32 FNV(0..59), all big-endian */
uint32_t lo_fnv(const uint8_t *p, size_t n);
void     lo_pack(uint8_t out[LO_FILE_SIZE], const uint16_t ids[LO_SLOTS]);
/* returns 0 on success; ids that are >= catalog_count become LO_EMPTY. -1 = not a valid file */
int      lo_unpack(const uint8_t in[LO_FILE_SIZE], uint16_t ids[LO_SLOTS], uint32_t catalog_count);

/* ---- figure index (index.txt written by make_assets.py) ------------------------------------- */
typedef struct {
    uint32_t fnv;           /* hash of the 1 KB figure data = catalogue key */
    uint16_t section;
    uint8_t  profiles;      /* bit n set = this figure works in game profile n */
    const char *label;      /* <= 19 chars, as shown in the in-game menu */
    const char *name;       /* full name */
} fig_t;
typedef struct {
    uint16_t n, nsec, nprof;
    fig_t fig[MAX_FIGS];
    const char *sec_title[MAX_SECTIONS];
    const char *prof_name[4];
    uint16_t view[MAX_FIGS];    /* catalogue ids shown for the chosen game, in display order */
    uint16_t nview;
} index_t;
/* Parses in place (text is modified). 0 = ok, <0 = malformed. */
int idx_parse(char *text, index_t *out);
/* Choose which game's compatible figures are listed. Returns how many are visible. */
int idx_build_view(index_t *ix, int profile);
/* Compare with the SD card's catalog.bin. 0 = matches, 1 = catalogue format not checkable, <0 = MISMATCH */
int idx_check_catalog(const index_t *ix, const uint8_t *cat, size_t len);

/* ---- UI state machine ----------------------------------------------------------------------- */
enum { K_UP, K_DOWN, K_LEFT, K_RIGHT, K_A, K_B, K_PLUS, K_MINUS, K_1, K_2, K_HOME };
enum { UI_CHANGED = 1, UI_EXIT = 2 };
typedef struct {
    const index_t *ix;
    uint16_t cursor;                 /* position in ix->view */
    uint16_t top_row, slots[LO_SLOTS];   /* slots hold catalogue ids (kept even if hidden in this game's view) */
    uint8_t  active;
} ui_t;
void ui_init(ui_t *u, const index_t *ix, const uint16_t slots[LO_SLOTS]); /* slots may be NULL */
int  ui_key(ui_t *u, int key);          /* returns UI_* flags */
int  ui_slot_of(const ui_t *u, uint16_t id);    /* slot holding catalogue id or -1 */
static inline uint16_t ui_cursor_id(const ui_t *u){return u->ix->view[u->cursor];}
#endif
