/* SPDX-License-Identifier: GPL-3.0-only */
/* RTM-8 app: the project (the device's settings, saved) and the sets (each its own flash object), and the
 * app's entry points. Included by the unity build after gfx.c (drawing helpers in scope) and by the host
 * simulator. */
#pragma once
#include <stdint.h>
#include "plat.h"
#include "../dsp/acd.h"

#ifndef EN_VERSION                       /* a release build passes its own (tools/build.py --release) */
#define EN_VERSION "DEV"
#endif
#define PROJ_MAGIC 0x384D5452u           /* "RTM8" */
#define PROJ_FORMAT 1u
#define NDEV (P_NPARAMS - P_NSET)        /* the device's parameters: Tune, Sync, MIDI out, Channel, Theme, Lights */

typedef struct {
    uint32_t magic, format;
    int16_t dev[NDEV];                   /* P_NSET + i */
    uint8_t set;                         /* the set open */
    int8_t oct;                          /* the keys' octave, -3..3 */
    uint8_t rsv[30];                     /* room to grow */
} project_t;

extern project_t proj;
_Static_assert(AC_NSET == PLAT_NSONG, "a flash object a set");
_Static_assert(sizeof(ac_set_t) <= PLAT_STORE_MAX, "a set fits its flash object");

int par_get(int p);                      /* any parameter: the set's or the device's */
void par_put(int p, int v);              /* kept and sent to the engine (clamped) */
void project_defaults(void);
int project_load(void);                  /* 0 = loaded; else defaults are in place (and set 1 as it comes) */
int project_save(void);                  /* the device's settings and the set open: 0 = saved */
void project_apply(void);                /* every value to the engine (boot, load) */
void set_open(int i);                    /* set i from flash (or as it comes, if never saved) */
void set_recipe(void);                   /* the set open back to as it comes (not saved until SAVE) */
int set_saved(int i);                    /* 1: set i has been saved */
const char *set_name(int i);             /* set i's name (its saved one, or its recipe's) */

void ui_init(void);
void ui_frame(void);
void ui_input_only(void);
int ui_dirty(void);
void ui_say(const char *a, const char *b);
