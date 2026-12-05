/* SPDX-License-Identifier: GPL-3.0-only */
/* ACD-1 project: the device's settings in one flash object (OBJ_PROJ), and the five sets each in their own
 * (OBJ_SONG0 + i). A set never saved, or saved in another format, comes as its recipe (ac_set_recipe).
 * Part of the unity build, after app.h.
 *
 * The set open lives in ac_set: the screen edits its sequences in place and its sounds through par_put (the
 * engine keeps its own copy of each value and writes it back into ac_set.par as it applies it). */
project_t proj;

int par_get(int p)
{
    if (p >= 0 && p < P_NSET)
        return ac_set.par[p];
    if (p >= P_NSET && p < P_NPARAMS)
        return proj.dev[p - P_NSET];
    return 0;
}

void par_put(int p, int v)
{
    const ac_param_t *pi = ac_param_info(p);
    if (p < 0 || p >= P_NPARAMS)
        return;
    v = v < pi->lo ? pi->lo : v > pi->hi ? pi->hi : v;
    if (p < P_NSET)
        ac_set.par[p] = (int16_t)v;
    else
        proj.dev[p - P_NSET] = (int16_t)v;
    ac_set_param(p, v);
}

void project_defaults(void)
{
    int i;
    memset(&proj, 0, sizeof proj);
    proj.magic = PROJ_MAGIC;
    proj.format = PROJ_FORMAT;
    for (i = 0; i < NDEV; i++)
        proj.dev[i] = ac_param_info(P_NSET + i)->def;
}

static int project_valid(void)
{
    int i;
    if (proj.magic != PROJ_MAGIC || proj.format != PROJ_FORMAT || proj.set >= AC_NSET || proj.oct < -3 || proj.oct > 3)
        return 0;
    for (i = 0; i < NDEV; i++) {
        const ac_param_t *p = ac_param_info(P_NSET + i);
        if (proj.dev[i] < p->lo || proj.dev[i] > p->hi)
            return 0;
    }
    return 1;
}

#ifdef EN_HOST
#define PJ_POOL
#else
#define PJ_POOL __attribute__((section(".pool")))
#endif
static ac_set_t set_buf PJ_POOL __attribute__((aligned(4)));   /* a set read from flash, checked before it goes in */

static int set_load(int i, ac_set_t *s)         /* 0: set i from flash */
{
    int n = plat_store_load(OBJ_SONG0 + (uint32_t)i, s, sizeof *s);
    return n == (int)sizeof *s && ac_set_valid(s) ? 0 : -1;
}

int set_saved(int i) { return i >= 0 && i < AC_NSET && set_load(i, &set_buf) == 0; }

const char *set_name(int i)
{
    static char name[16];
    int k;
    if (set_load(i, &set_buf) != 0)
        return ac_set_title(i);
    for (k = 0; k < 15 && set_buf.name[k]; k++)
        name[k] = set_buf.name[k];
    name[k] = 0;
    return name;
}

void set_open(int i)
{
    i = (i % AC_NSET + AC_NSET) % AC_NSET;
    ac_stop();
    if (set_load(i, &set_buf) != 0)
        ac_set_recipe(i, &set_buf);
    ac_set = set_buf;
    proj.set = (uint8_t)i;
    ac_reload();
}

void set_recipe(void)
{
    ac_stop();
    ac_set_recipe(proj.set, &set_buf);
    ac_set = set_buf;
    ac_reload();
}

int project_load(void)
{
    static project_t buf;
    int n;
    memset(&buf, 0, sizeof buf);
    n = plat_store_load(OBJ_PROJ, &buf, sizeof buf);
    proj = buf;
    if (n < 8 || !project_valid()) {
        project_defaults();
        set_open(0);
        return -1;
    }
    set_open(proj.set);
    return 0;
}

int project_save(void)
{
    int rc = plat_store_save(OBJ_SONG0 + proj.set, &ac_set, sizeof ac_set);
    if (rc == 0)
        rc = plat_store_save(OBJ_PROJ, &proj, sizeof proj);
    return rc;
}

void project_apply(void)
{
    int i;
    for (i = 0; i < NDEV; i++)
        ac_set_param(P_NSET + i, proj.dev[i]);
    ac_reload();
}
