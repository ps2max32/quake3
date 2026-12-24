/* CONVERT.ELF: Quake 3's data made for the PS2 on the PS2 itself, the
   game's setup= (mx-os.md, "Packaging"), without a screen. MXSHELL starts
   it beside the game in front: its downloader after a download, its queue
   when Play finds the data not made (check); the shell shows the progress.

     CONVERT.ELF <data dir> [<version>] [max=128|256] [bg=<job>] [check] [prof]

   The data directory is game.ini's data= ({data}); the version the shell
   chose of game.ini's versions= ({version}: baseq3, the full game, or
   demoq3, the demo), without it baseq3 when it has pak0.pk3, else demoq3. What it makes goes next
   to the game (a game writes only there; the data directory is the user's):

     <game>/ps2tex.pk3          the textures as .p8 (pak.c), max a side:
                                for renderergl1 (Quake 3 GL), which takes a
                                .p8 before the original
     <game>/ps2snd.pk3          the sounds as SPU ADPCM (snd.c)
                                (both paks of the game's directory, which
                                the game's file system finds: fs_homepath ".")
     ps2/<game>/ps2tex.bin      renderer_ps2's file of images (bin.c)
     ps2/<game>/ps2mdl.bin      its file of models
     ps2/<game>/maps/<map>.pmap the maps (map.c)
     ps2/<game>/stamp           what they were made of: this converter's
                                version (a hash of its sources that decide
                                what it makes: any change to them makes all
                                again), max, and each pak's name and size

   The mods beside it in the data directory (a directory with paks of its
   own, as LegoC: the game's fs_game, its menu's Mods) are made the same
   way, each directory alone and after the game's: <mod>/ps2tex.pk3,
   <mod>/ps2snd.pk3, ps2/<mod>/ps2tex.bin, ps2mdl.bin and stamp (the game
   takes them over baseq3's; a mod's maps are not made: they would need the
   base game's textures).

   Its progress goes to MXSHELL's downloader's port (apps/mxshell/src/dl.h:
   DL_PORT, DL_PROGRESS with <job>, 0 without bg=), each time the bar moves
   half a percent or a step begins; "what" is the step ("Textures", or
   "<mod>: Textures"). When each directory's stamp says the same as its paks
   there now and what it made is there, it ends at once. Status 0: done (or
   nothing to do); 1: failed (why: on the console). With check it
   only looks: 0 when all is made, 3 when something is to be made (the shell
   does not start the game then, it puts the converting in its queue). It may be ended at any
   time (a game started): nothing half made is used, the stamp is written
   last. prof: the textures' profile (mx_prof), for tests. */
#include <mx/debug.h>
#include <mx/dev.h>
#include <mx/msg.h>
#include <mx/mx.h>
#include <mx/prof.h>
#include <mx/sif.h>
#include <mx/thread.h>
#include <stdlib.h>
#include <string.h>

#include "conv.h"
#include "dl.h"

/* its version: a hash of the sources that decide what it makes (the
   Makefile's CONV_HASH, made at each build), in the stamp */
extern const char cv_hash[];

static char gamedir[128], game[24], outdir[64];
static int maxside = 128;
static char stamp_now[2048];
/* the directories to look at: the game's (baseq3 or demoq3) first, then the
   mods beside it */
#define MAX_UNITS 9
static struct unit {
  char dir[24];      /* below the data directory */
  u32 weight;        /* its paks' bytes: its share of the bar */
  int todo;          /* its stamp is not the same */
  char stamp[2048];  /* what its stamp is to say */
} units[MAX_UNITS];
static int nunits, unit_at;
static const char *data = ".";
static void unit_use(int i) {
  mx_snprintf(game, sizeof game, "%s", units[i].dir);
  mx_snprintf(gamedir, sizeof gamedir, "%s/%s", data, game);
  mx_snprintf(outdir, sizeof outdir, "ps2/%s", game);
}

/* ---- the stamp ---- */
static u32 stamp_weight;
static void stamp_make(void) {
  stamp_weight = 0;
  int n;
  char *list = cv_list(gamedir, &n);
  u32 at = (u32)mx_snprintf(stamp_now, sizeof stamp_now, "ps2conv %s\nmax %d\n", cv_hash, maxside);
  /* the paks in the order of their names */
  char *names[64];
  int k = 0;
  for (char *s = list; list && n-- && k < 64; s += strlen(s) + 1)
    if (pk3_is_pak(s))
      names[k++] = s;
  for (int i = 1; i < k; i++)
    for (int j = i; j > 0 && pk3_name_cmp(names[j - 1], names[j]) > 0; j--) {
      char *t = names[j];
      names[j] = names[j - 1], names[j - 1] = t;
    }
  for (int i = 0; i < k; i++) {
    char p[192];
    mx_snprintf(p, sizeof p, "%s/%s", gamedir, names[i]);
    cv_file *f = cv_open(p, 0);
    at += (u32)mx_snprintf(stamp_now + at, sizeof stamp_now - at, "%s %u\n", names[i], f ? cv_size(f) : 0);
    stamp_weight += f ? cv_size(f) : 0;
    cv_close(f);
  }
  free(list);
}
static int stamp_same(void) {
  char p[96], buf[2048];
  mx_snprintf(p, sizeof p, "%s/stamp", outdir);
  cv_file *f = cv_open(p, 0);
  if (!f)
    return 0;
  int n = cv_read(f, buf, sizeof buf - 1);
  cv_close(f);
  buf[n > 0 ? n : 0] = 0;
  if (strcmp(buf, stamp_now))
    return 0;
  /* and what it made is there (an older converter put it elsewhere) */
  static const char *const made[] = {"%s/ps2tex.pk3", "%s/ps2snd.pk3", 0};
  for (int i = 0; made[i]; i++) {
    mx_snprintf(p, sizeof p, made[i], game);
    if (!(f = cv_open(p, 0)))
      return 0;
    cv_close(f);
  }
  static const char *const made2[] = {"%s/ps2tex.bin", "%s/ps2mdl.bin", 0};
  for (int i = 0; made2[i]; i++) {
    mx_snprintf(p, sizeof p, made2[i], outdir);
    if (!(f = cv_open(p, 0)))
      return 0;
    cv_close(f);
  }
  return 1;
}

/* ---- the steps and their progress, to the downloader ---- */
enum { ST_TEX, ST_SND, ST_MDL, ST_MAP, NSTEPS };
static const char *const step_name[NSTEPS] = {"Textures", "Sounds", "Models", "Maps"};
/* the share of the time each takes (measured on the PS2, the demo) */
static const float step_share[NSTEPS] = {0.68f, 0.05f, 0.03f, 0.24f};
static int step = -1, port, job;
static u32 p_done, p_total;
static int nmaps, map_at;
static int prof_tex; /* tests: prof, the textures' profile (mx_prof) */
static u32 sent_k = ~0u;
static int sent_step = -2, sent_unit = -1;

static u32 overall(void) {
  float k = 0;
  for (int i = 0; i < NSTEPS && i < step; i++)
    k += step_share[i];
  if (step >= 0 && step < NSTEPS) {
    float in = step == ST_MAP ? (nmaps ? (map_at + (p_total ? (float)p_done / p_total : 0)) / nmaps : 0)
                              : (p_total ? (float)p_done / p_total : 0);
    k += step_share[step] * (in > 1 ? 1 : in);
  }
  /* the directories to make, by their paks' bytes */
  u32 all = 0, before = 0;
  for (int i = 0; i < nunits; i++)
    if (units[i].todo) {
      all += units[i].weight;
      if (i < unit_at)
        before += units[i].weight;
    }
  if (all)
    k = ((float)before + (float)units[unit_at].weight * k) / (float)all;
  return (u32)(k * 1000);
}

static void report(int force) {
  if (port <= 0)
    return;
  u32 k = step >= NSTEPS ? 1000 : overall();
  if (!force && step == sent_step && unit_at == sent_unit && k < sent_k + 5)
    return;
  sent_k = k, sent_step = step, sent_unit = unit_at;
  struct dl_progress p;
  memset(&p, 0, sizeof p);
  p.op = DL_PROGRESS, p.job = job, p.done = k, p.total = 1000;
  if (step < 0)
    mx_snprintf(p.what, sizeof p.what, "Checking");
  else if (step >= NSTEPS)
    mx_snprintf(p.what, sizeof p.what, "Done");
  else if (unit_at)
    mx_snprintf(p.what, sizeof p.what, "%s: %s", units[unit_at].dir, step_name[step]);
  else
    mx_snprintf(p.what, sizeof p.what, "%s", step_name[step]);
  char r[64];
  mx_msg_send(port, &p, sizeof p, r, sizeof r);
}

static void progress(const char *what, u32 done, u32 total) {
  (void)what;
  p_done = done, p_total = total;
  report(0);
}
static void step_to(int s) {
  step = s, p_done = p_total = 0;
  report(0);
}

/* the device this writes on (the game's directory, where the shell starts
   it): its entry in the kernel's list; 0 when not found */
static int dev_of_cwd(struct mx_dev_info *d) {
  char cwd[MX_FIO_CWD_MAX];
  if (mx_fio_getcwd(cwd, sizeof cwd) < 0)
    return 0;
  char *c = strchr(cwd, ':');
  if (!c)
    return 0;
  c[1] = 0;
  static struct mx_dev_info list[16];
  int n = mx_dev_list(list, 16);
  for (int i = 0; i < n && i < 16; i++)
    if (!strcmp(list[i].name, cwd)) {
      *d = list[i];
      return 1;
    }
  return 0;
}
/* about what it writes: the paks' bytes of the directories to make, of
   which the made files are about two fifths (the full game: 480 MiB of
   paks, 195 MiB made) */
static u32 need_mb(void) {
  u32 mb = 0;
  for (int i = 0; i < nunits; i++)
    if (units[i].todo)
      mb += units[i].weight / 5 * 2 >> 20;
  return mb + 1;
}
/* what the device says about a failure: in d's words, "" when nothing */
static void dev_note(char *b, u32 room) {
  struct mx_dev_info d;
  b[0] = 0;
  if (!dev_of_cwd(&d))
    return;
  if (d.flags & MX_DEV_READONLY)
    mx_snprintf(b, room, "%s cannot be written", d.name);
  else if (d.kind == MX_DEV_MC)
    mx_snprintf(b, room, "%s is a memory card: too small, install it on USB", d.name);
  else if (d.free)
    mx_snprintf(b, room, "%s: %u MB free, about %u MB needed", d.name, (u32)(d.free >> 20), need_mb());
  else
    mx_snprintf(b, room, "about %u MB needed on %s: is it full?", need_mb(), d.name);
}

/* one directory: the game's (base: with its maps) or a mod's */
static int make_one(int base) {
  char p[160], tex[160], s2[160];
  cv_fail[0] = 0;
  cv_mkdir("ps2");
  cv_mkdir(outdir);
  /* the old stamp first away: what follows is half made until the new one */
  mx_snprintf(p, sizeof p, "%s/stamp", outdir);
  cv_remove(p);
  /* an older converter's place of the textures' pak */
  mx_snprintf(p, sizeof p, "%s/ps2tex.pk3", outdir);
  cv_remove(p);
  cv_mkdir(game);
  mx_snprintf(tex, sizeof tex, "%s/ps2tex.pk3", game);
  int r = 0;
  step_to(ST_TEX);
  if (prof_tex)
    mx_prof_start(1000);
  r = cv_pak(tex, gamedir, maxside);
  if (prof_tex)
    mx_prof_stop(), mx_prof_report(100);
  if (!r) {
    step_to(ST_SND);
    mx_snprintf(s2, sizeof s2, "%s/ps2snd.pk3", game);
    r = cv_snd(s2, gamedir);
  }
  if (!r) {
    step_to(ST_MDL);
    mx_snprintf(p, sizeof p, "%s/ps2tex.bin", outdir);
    r = cv_bin(p, 1, tex);
    mx_snprintf(p, sizeof p, "%s/ps2mdl.bin", outdir);
    if (!r)
      r = cv_bin(p, 2, gamedir);
  }
  if (!r && !base)
    step_to(ST_MAP);
  if (!r && base) {
    step_to(ST_MAP);
    pk3_set *s = pk3_open(gamedir);
    mx_snprintf(p, sizeof p, "%s/maps", outdir);
    cv_mkdir(p);
    nmaps = 0;
    for (int i = 0; s && i < pk3_count(s); i++) {
      const char *n = pk3_name(s, i);
      u32 l = (u32)strlen(n);
      nmaps += !strncmp(n, "maps/", 5) && l > 9 && !strcmp(n + l - 4, ".bsp") && !strchr(n + 5, '/');
    }
    map_at = 0;
    for (int i = 0; s && i < pk3_count(s) && !r; i++) {
      const char *n = pk3_name(s, i);
      u32 l = (u32)strlen(n);
      if (strncmp(n, "maps/", 5) || l <= 9 || strcmp(n + l - 4, ".bsp") || strchr(n + 5, '/'))
        continue;
      char name[64];
      mx_snprintf(name, sizeof name, "%.*s", (int)(l - 9), n + 5);
      mx_snprintf(p, sizeof p, "%s/maps/%s.pmap", outdir, name);
      if (cv_map(p, gamedir, name, tex))
        r = cv_cancel ? -1 : 0, cv_log("%s: not made", name); /* one map that fails is not drawn: the rest goes on */
      map_at++;
      report(0);
    }
    pk3_close(s);
  }
  if (!r) {
    mx_snprintf(p, sizeof p, "%s/stamp", outdir);
    cv_file *f = cv_open(p, 1);
    if (!f || cv_write(f, stamp_now, (u32)strlen(stamp_now)))
      r = -1;
    cv_close(f);
  }
  return r;
}

static int fail(const char *why) {
  mx_printf("ps2conv: not ready: %s\n", why);
  return 1;
}

int main(int argc, char **argv) {
  /* background work (kernel version 66): the shell beside it keeps the
     CPU for its picture (a check at Play, the queue's converting) */
  mx_thread_set_prio(mx_thread_self(), MX_PRIO_BACKGROUND);
  const char *version = 0;
  int npos = 0, check = 0;
  for (int i = 1; i < argc; i++) {
    if (!strncmp(argv[i], "bg=", 3))
      job = atoi(argv[i] + 3);
    else if (!strncmp(argv[i], "max=", 4))
      maxside = atoi(argv[i] + 4) >= 256 ? 256 : 128;
    else if (!strcmp(argv[i], "prof"))
      prof_tex = 1;
    else if (!strcmp(argv[i], "check"))
      check = 1;
    else if (npos++ == 0)
      data = argv[i];
    else
      version = argv[i];
  }
  /* the game: the version the shell chose (game.ini's versions=, {version}),
     else baseq3 when it has pak0.pk3, else the demo's demoq3 */
  cv_file *f = 0;
  if (version && *version)
    mx_snprintf(game, sizeof game, "%s", version);
  else {
    mx_snprintf(gamedir, sizeof gamedir, "%s/baseq3/pak0.pk3", data);
    f = cv_open(gamedir, 0);
    mx_snprintf(game, sizeof game, "%s", f ? "baseq3" : "demoq3");
    cv_close(f);
  }
  /* the game's directory, then the mods beside it: directories with paks
     of their own (not the other base game, nor Team Arena's missionpack,
     whose game code this does not have) */
  mx_snprintf(units[0].dir, sizeof units[0].dir, "%s", game);
  nunits = 1;
  int dn;
  char *dl = cv_list(data, &dn);
  for (char *d = dl; dl && dn-- && nunits < MAX_UNITS; d += strlen(d) + 1) {
    if (d[0] == '.' || strlen(d) >= sizeof units[0].dir || !pk3_name_cmp(d, "baseq3") || !pk3_name_cmp(d, "demoq3") ||
        !pk3_name_cmp(d, "missionpack") || !pk3_name_cmp(d, game))
      continue;
    char sub[160];
    int sn, paks = 0;
    mx_snprintf(sub, sizeof sub, "%s/%s", data, d);
    char *sl = cv_list(sub, &sn);
    for (char *e = sl; sl && sn--; e += strlen(e) + 1)
      paks += pk3_is_pak(e);
    free(sl);
    if (!paks)
      continue;
    mx_snprintf(units[nunits++].dir, sizeof units[0].dir, "%s", d);
  }
  free(dl);
  int todo = 0;
  for (int i = 0; i < nunits; i++) {
    unit_use(i);
    stamp_make();
    struct unit *u = &units[i];
    memcpy(u->stamp, stamp_now, sizeof u->stamp);
    u->weight = stamp_weight ? stamp_weight : 1;
    u->todo = !stamp_same();
    todo += u->todo;
    mx_printf("ps2conv: %s: %s (max %d)\n", gamedir, u->todo ? "to be made" : "made already", maxside);
  }
  if (!todo)
    return 0;
  if (check)
    return 3;
  port = mx_port_find(DL_PORT);
  cv_progress = progress;
  report(1);
  /* before anything is written: the game's paks not there (a wrong
     directory, or none copied yet), a device that cannot hold it */
  char msg[200];
  struct mx_dev_info dv;
  unit_use(0);
  stamp_make();
  if (!stamp_weight) {
    /* as the user sees it: the game's directory is PS2MAX/<game>/, so
       game.ini's ../DATA/... is PS2MAX/DATA/... */
    mx_snprintf(msg, sizeof msg, "no PK3 files of the game in %s%s/", strncmp(gamedir, "../", 3) ? "" : "PS2MAX/",
                strncmp(gamedir, "../", 3) ? gamedir : gamedir + 3);
    return fail(msg);
  }
  if (dev_of_cwd(&dv) &&
      ((dv.flags & MX_DEV_READONLY) || dv.kind == MX_DEV_MC || (dv.free && (u32)(dv.free >> 20) < need_mb()))) {
    dev_note(msg, sizeof msg);
    return fail(msg);
  }
  int r = 0;
  for (int i = 0; i < nunits && !r; i++) {
    if (!units[i].todo)
      continue;
    unit_at = i;
    unit_use(i);
    mx_snprintf(stamp_now, sizeof stamp_now, "%s", units[i].stamp);
    step = -1, nmaps = 0, map_at = 0, p_done = p_total = 0;
    r = make_one(i == 0);
  }
  if (r) {
    char note[96];
    dev_note(note, sizeof note);
    const char *what = step >= 0 && step < NSTEPS ? step_name[step] : "It";
    if (cv_fail[0])
      mx_snprintf(msg, sizeof msg, "%s: %s%s%s%s", what, cv_fail, note[0] ? " (" : "", note, note[0] ? ")" : "");
    else
      mx_snprintf(msg, sizeof msg, "%s could not be made%s%s%s", what, note[0] ? " (" : "", note,
                  note[0] ? ")" : "");
    return fail(msg);
  }
  step = NSTEPS;
  report(1);
  return 0;
}
