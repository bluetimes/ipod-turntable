/***************************************************************************
 * turntable — a pixel-art record player for Rockbox (iPod nano 2G).
 *
 * Plays the user's songs (the current playlist, or the music folders) like a
 * record, through scratch_engine.h; turntable_decode.h decodes them on the
 * codec thread. With no songs it plays /.rockbox/turntable_beat*.raw loops. Opens with the record coming out of its
 * sleeve, a brush and the needle drop; menu lifts the needle and puts the
 * record back (turntable_compose.h draws those frames from parts).
 *
 *   wheel        scratch (the record follows your thumb)
 *   select       start / stop the motor; hold: spin back to the start
 *   play         33 / 45
 *   fwd / back   next / previous song (the record is swapped); hold: volume
 *   menu         lift the needle, sleeve the record, quit (twice: at once)
 *
 * License: GPL-2.0-or-later (same as Rockbox).
 ****************************************************************************/
#include "plugin.h"
#include "fixedpoint.h"
#include "scratch_engine.h"

#define SR       44100
#define CHUNK    256                  /* frames per mixer callback: ~6 ms */
#define CLICK    1100                 /* sim: frames one wheel event moves the record */
#define WHEEL_STEP 280                /* iPod: frames one of the 96 wheel steps moves it */
/* stand-in songs until real songs are decoded: file, title on the tape */
static const struct { const char *file, *title; } songs[] = {
    { ROCKBOX_DIR "/turntable_beat.raw",  "TEST BEAT" },
    { ROCKBOX_DIR "/turntable_beat2.raw", "LATE NIGHT LO-FI" },
    { ROCKBOX_DIR "/turntable_beat3.raw", "SUMMER DEMBOW" },
};
#define N_SONGS ((int)(sizeof songs / sizeof songs[0]))

#include "turntable_draw.h"
#include "turntable_decode.h"

static struct scratch S;
static int16_t mono[CHUNK];
static int16_t out_buf[2][CHUNK * 2];
static int out_idx;

/* main thread -> mixer interrupt: plain 32-bit values, read once per callback */
static volatile int32_t pend_clicks;  /* wheel clicks not yet applied */
static volatile int32_t pend_gap;     /* samples between the last two clicks */
static volatile int32_t want_touch;   /* 1 = hand on the record */
static volatile int32_t want_motor;   /* Q16 */
static volatile int32_t now_vel;      /* for the screen */
static volatile int32_t now_frame;
static volatile int32_t snap_vel;     /* needle drop: platter already at speed */
static volatile int32_t needle_up;    /* 1 = silence, the engine is left alone */
/* hold select: the record is pulled back hard, then the song starts over */
#define SPIN_LEN  (SR * 9 / 10)
#define SPIN_UP   (SR / 12)           /* the pull */
#define SPIN_V    (6 * SE_ONE)
static volatile int32_t want_spin;    /* 1 = start a backspin */
static volatile int32_t jumped;       /* the song position jumped: the label must not */
static int32_t spin_at = -1;          /* samples into the backspin, -1 = none */
#ifdef HAVE_WHEEL_POSITION
static struct se_wheel wh;           /* the thumb on the wheel, read in get_more */
#endif

static void get_more(const void **start, size_t *size)
{
    if (needle_up) {
#ifdef HAVE_WHEEL_POSITION
        se_wheel_init(&wh);
#endif
        rb->memset(out_buf[out_idx], 0, sizeof(out_buf[0]));
        *start = out_buf[out_idx];
        out_idx ^= 1;
        *size = sizeof(out_buf[0]);
        return;
    }
    if (want_spin) { want_spin = 0; spin_at = 0; }
    if (spin_at >= 0) {
        /* no hand, no motor torque: the speed follows the spin's own curve */
        int32_t v = spin_at < SPIN_UP ? (int32_t)((int64_t)SPIN_V * spin_at / SPIN_UP)
                  : (int32_t)((int64_t)SPIN_V * (SPIN_LEN - spin_at) / (SPIN_LEN - SPIN_UP));
        se_release(&S);
        S.vel = -v;
        S.motor = -v;
#ifdef HAVE_WHEEL_POSITION
        se_wheel_init(&wh);
#endif
        spin_at += CHUNK;
        if (spin_at >= SPIN_LEN) { spin_at = -1; S.pos = 0; S.vel = 0; jumped = 1; }
    } else {
#ifdef HAVE_WHEEL_POSITION
    /* the wheel's exact position, every 6 ms: all 96 steps, and a thumb that
       rests holds the record */
    se_wheel(&S, &wh, rb->wheel_status(), WHEEL_STEP, CHUNK);
#else
    int32_t c = pend_clicks;
    pend_clicks -= c;
    if (want_touch) {
        if (c) se_move(&S, c * CLICK, pend_gap);
        else se_grab(&S);
    } else {
        se_release(&S);
    }
#endif
    S.motor = want_motor;
    }
    if (snap_vel) { S.vel = snap_vel; snap_vel = 0; }
    if (!S.loop) S.avail = dec_frames;
    se_render(&S, mono, CHUNK);
    int16_t *o = out_buf[out_idx];
    out_idx ^= 1;
    for (int i = 0; i < CHUNK; i++)
        o[i * 2] = o[i * 2 + 1] = mono[i];
    now_vel = S.vel;
    now_frame = (int32_t)(S.pos >> 16);
    *start = o;
    *size = sizeof(out_buf[0]);
}

#if TT_NEW_API
static const struct mixer_play_cbs cbs = { .get_more = get_more };
#endif

#define TT_MEMCPY rb->memcpy
#include "turntable_compose.h"
#ifndef ABS
#define ABS(v) ((v) < 0 ? -(v) : (v))
#endif

static fb_data screen[GFX_W * GFX_H];   /* what is on the LCD */
#define REC_X 7
#define REC_Y 9
#define REC_WH 116

/* Everything is drawn at 176x132 (the nano's screen). On a bigger screen
   (iPod video / classic / color) a part of that picture is scaled up as it
   goes to the LCD, keeping its shape; the space left over stays dark. */
/* The art is plain RGB565. The nano 1G and the Color/Photo use byte-swapped
   RGB565, so there every pixel goes through blit() and is swapped there. */
#if LCD_PIXELFORMAT == RGB565SWAPPED
#define PX(c) ((fb_data)((((c) & 0xff) << 8) | (((c) >> 8) & 0xff)))
#else
#define PX(c) (c)
#endif
#if LCD_WIDTH == GFX_W && LCD_HEIGHT == GFX_H && LCD_PIXELFORMAT != RGB565SWAPPED
#define SCALED 0
#else
#define SCALED 1
#if LCD_WIDTH * GFX_H <= LCD_HEIGHT * GFX_W
#define OUT_W LCD_WIDTH
#define OUT_H (GFX_H * LCD_WIDTH / GFX_W)
#else
#define OUT_H LCD_HEIGHT
#define OUT_W (GFX_W * LCD_HEIGHT / GFX_H)
#endif
#define OUT_X ((LCD_WIDTH - OUT_W) / 2)
#define OUT_Y ((LCD_HEIGHT - OUT_H) / 2)
#define STRIP 16
static uint8_t sx_of[OUT_W], sy_of[OUT_H];   /* screen pixel -> picture pixel */
static fb_data strip[OUT_W * STRIP];

static void scale_init(void)
{
    for (int i = 0; i < OUT_W; i++) sx_of[i] = (uint8_t)(i * GFX_W / OUT_W);
    for (int i = 0; i < OUT_H; i++) sy_of[i] = (uint8_t)(i * GFX_H / OUT_H);
}

/* send picture rect (x, y, w, h) to the LCD, scaled */
static void blit(int x, int y, int w, int h)
{
    int dx0 = (x * OUT_W + GFX_W - 1) / GFX_W, dx1 = ((x + w) * OUT_W + GFX_W - 1) / GFX_W;
    int dy0 = (y * OUT_H + GFX_H - 1) / GFX_H, dy1 = ((y + h) * OUT_H + GFX_H - 1) / GFX_H;
    if (dx1 > OUT_W) dx1 = OUT_W;
    if (dy1 > OUT_H) dy1 = OUT_H;
    int dw = dx1 - dx0;
    if (dw <= 0 || dy1 <= dy0) return;
    for (int dy = dy0; dy < dy1; dy += STRIP) {
        int n = dy1 - dy < STRIP ? dy1 - dy : STRIP;
        for (int r = 0; r < n; r++) {
            const fb_data *src = screen + sy_of[dy + r] * GFX_W;
            fb_data *o = strip + r * dw;
            for (int c = 0; c < dw; c++) o[c] = PX(src[sx_of[dx0 + c]]);
        }
        rb->lcd_bitmap(strip, OUT_X + dx0, OUT_Y + dy, dw, n);
    }
    rb->lcd_update_rect(OUT_X + dx0, OUT_Y + dy0, dw, dy1 - dy0);
}
#endif

/* record angle follows the audio: 33 rpm = one turn per 1.8 s of song */
static uint32_t rec_ang;                /* Q16 of a turn, wraps */
static int32_t last_frame;
static int knob_shown = -1;

#define FPS 25
#define LOAD_FRAMES 60       /* cleaning time; later: how long the song takes to load */
#define TAPE_T  (HZ * 6 / 10)   /* the blank tape is laid down right to left */

static void *abuf;              /* the whole audio buffer (turntable_decode.h splits it) */
static size_t abuf_size;
static bool user;               /* the user's songs (else the stand-in beats) */
static int song;                /* the song on the platter */
static int song_next;           /* the song being loaded */
static int load_dir = 1, load_tries;
static bool load_ready;
static int32_t beat_frames;
static long song_t0;
static uint32_t title_cp[64];
static int title_n;
static long reveal_t0, type_t0;
static int tape_key = -1;

static void set_song(int i)
{
    song = i;
    title_n = tt_utf8(user ? dec_title : songs[i].title, title_cp, 64);
    tt_lab = label565[i % LABEL_N];
    art_cur = art_new;
    tt_art = user ? art_of(art_cur) : NULL;
}

static int n_songs(void) { return user ? n_user : N_SONGS; }

/* start loading song i: the user's songs decode in the background, a beat is read at once */
static bool load_song(int i)
{
    if (user) {
        static char path[MAX_PATH];
        return dec_path(i, path) && dec_start(path);
    }
    int fd = rb->open(songs[i].file, O_RDONLY);
    if (fd < 0) return false;
    ssize_t got = rb->read(fd, pcm, (size_t)pcm_cap * 2);
    rb->close(fd);
    if (got < SR * 2) return false;
    beat_frames = (int32_t)(got / 2);
    return true;
}

/* try song_next, then the ones after it; no user song plays: the beats */
static void try_load(void)
{
    for (;;) {
        while (load_tries < n_songs()) {
            if (load_song(song_next)) { load_ready = !user; return; }
            load_tries++;
            song_next = (song_next + load_dir + n_songs()) % n_songs();
        }
        if (!user) break;
        user = false;                                /* nothing of the user's plays */
        song_next = 0; load_tries = 0; load_dir = 1;
    }
    rb->memset(pcm, 0, SR * 4);                      /* nothing at all: a silent record */
    beat_frames = SR * 2;
    load_ready = true;
}

static void load_begin(int i, int dir)
{
    song_next = i; load_dir = dir; load_tries = 0; load_ready = false;
    try_load();
}

/* true once there is enough song to drop the needle (a second, or all of a short one) */
static bool load_poll(void)
{
    if (load_ready) return true;
    if (dec_frames >= SR || (!dec_running && dec_frames >= SR / 2)) return load_ready = true;
    if (!dec_running) {                              /* this one would not decode */
        load_tries++;
        song_next = (song_next + load_dir + n_songs()) % n_songs();
        try_load();
    }
    return load_ready;
}

/* the needle touches the loaded song */
static void needle_down(void)
{
    if (user) {
        se_init(&S, pcm, pcm_cap);
        S.loop = false;
        S.avail = dec_frames;
    } else {
        se_init(&S, pcm, beat_frames);
    }
    S.vel = 0;
    want_spin = 0; spin_at = -1;
    now_frame = 0;
    last_frame = 0;
    set_song(song_next);
    snap_vel = want_motor;
    song_t0 = *rb->current_tick;
    needle_up = 0;
}

/* the knob as it is now, into a composed frame */
static void put_knob(void)
{
    tt_put_knob(screen);
}

static void show_full(void)
{
#if SCALED
    blit(0, 0, GFX_W, GFX_H);
#else
    rb->lcd_bitmap(screen, 0, 0, GFX_W, GFX_H);
    rb->lcd_update();
#endif
}

static void stop_all(void)
{
    rb->mixer_channel_stop(PCM_MIXER_CHAN_PLAYBACK);
#ifdef HAVE_WHEEL_POSITION
    rb->wheel_send_events(true);                 /* give the wheel back to Rockbox */
#endif
    dec_stop();
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    rb->cpu_boost(false);
#endif
}

/* USB plugged in, or Rockbox shutting down (battery empty): the plugin quits,
   and Rockbox gets the event once the sound and the decoder are stopped */
static long pending_sys = 0;
static bool sys_quit(long btn)
{
    if (btn == SYS_USB_CONNECTED || btn == SYS_POWEROFF) { pending_sys = btn; return true; }
    if (btn & SYS_EVENT) rb->default_event_handler(btn);
    return false;
}
/* leaving with a record playing: the music player goes on with the same song
   from the same second, so the music keeps going in the rest of Rockbox */
static int hand_song = -1;
static unsigned long hand_ms;
static void hand_over(void)
{
    int i = dec_order[hand_song];
#if TT_HAS_PLAYLIST
    if (src_kind == SRC_PLAYLIST) {                  /* the user's own playlist, unchanged */
        rb->plugin_release_audio_buffer();           /* the player needs its buffer back */
        rb->playlist_start((i + pl_first) % n_user, hand_ms, 0);
        return;
    }
#endif
    if (src_kind != SRC_FOLDER) return;
    /* songs from the folders: a new playlist in the turntable's order, this song first */
    if (rb->playlist_create(NULL, NULL) < 0) return;
    for (int k = 0; k < n_user; k++) {
        i = dec_order[(hand_song + k) % n_user];
        if (rb->playlist_insert_track(NULL, paths + path_off[i], PLAYLIST_INSERT_LAST, false, false) < 0) break;
        if ((k & 31) == 31) rb->yield();
    }
    rb->playlist_sync(NULL);
    rb->plugin_release_audio_buffer();
    rb->playlist_start(0, hand_ms, 0);
}

static bool rpm45_now, rpm45_at_start;
static void cfg_save_45(bool rpm45);
static enum plugin_status finish(void)
{
    stop_all();
    if (rpm45_now != rpm45_at_start) cfg_save_45(rpm45_now);
    if (!pending_sys && hand_song >= 0) hand_over();
    if (pending_sys) {
        /* after USB, Rockbox loads the playlist again and needs the memory */
        rb->plugin_release_audio_buffer();
        if (rb->default_event_handler(pending_sys) == SYS_USB_CONNECTED)
            return PLUGIN_USB_CONNECTED;
    }
    return PLUGIN_OK;
}

/* the plugin's own file: only the 33 / 45 switch is kept between runs */
#define CFG_FILE PLUGIN_APPS_DATA_DIR "/turntable.cfg"
static bool cfg_load_45(void)
{
    char c = 0;
    int fd = rb->open(CFG_FILE, O_RDONLY);
    if (fd < 0) return false;
    bool ok = rb->read(fd, &c, 1) == 1;
    rb->close(fd);
    return ok && c == '4';
}
static void cfg_save_45(bool rpm45)
{
    int fd = rb->open(CFG_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) return;
    rb->write(fd, rpm45 ? "45\n" : "33\n", 3);
    rb->close(fd);
}
static uint32_t intro_spin_at(int f)
{
    if (f < SPIN_N) return intro_spin[f];
    return intro_spin[SPIN_N - 1] + (uint32_t)(((int64_t)(f - SPIN_N + 1) * REV24_Q8 + 128) >> 8);
}

/* opening: sleeve, record out, brush while loading, needle drop.
   Returns false if menu was pressed (quit at once). */
static bool play_intro(void)
{
    const int clean1 = INTRO_CLEAN + LOAD_FRAMES;
    const int touch = clean1 + INTRO_TOUCH_AFTER_CLEAN, last = clean1 + INTRO_POST_N - 1;
    static uint8_t dust[N_SPECK];
    long t0 = *rb->current_tick;
    int shown = -1;
    bool started = false;
    while (shown < last) {
        long btn = rb->button_get_w_tmo(1);
        if ((btn & ~BUTTON_REPEAT) == BUTTON_MENU || sys_quit(btn)) return false;
        int f = (int)((*rb->current_tick - t0) * FPS / HZ);
        if (f > last) f = last;
        if (f == shown) continue;
        shown = f;
        const struct anim_f *F = f <= INTRO_CLEAN ? &intro_pre[f]
                               : f < clean1 ? &intro_pre[INTRO_CLEAN] : &intro_post[f - clean1];
        uint32_t spin = intro_spin_at(f);
        tt_intro_dust(dust, f, INTRO_CLEAN, LOAD_FRAMES, clean1 + INTRO_BRUSH_OUT_AFTER_CLEAN,
                      spin, intro_spin_at(INTRO_CLEAN));
        tt_compose(screen, F, spin, dust);
        tt_dim(screen, F->dim);
        show_full();
        if (f >= touch && !started) {          /* the needle touches: the song starts */
            started = true;
            want_motor = SE_ONE;
        }
        if (started && needle_up && load_poll()) needle_down();
        rec_ang = (spin + 128) >> 8;
    }
    return true;
}

/* closing: needle up, arm home, record winds down and goes back in the sleeve */
static void play_outro(void)
{
    uint32_t a0 = rec_ang << 8;
    long t0 = *rb->current_tick;
    int shown = -1;
    rb->mixer_channel_stop(PCM_MIXER_CHAN_PLAYBACK);   /* the needle leaves the groove */
    while (shown < OUTRO_N - 1) {
        long btn = rb->button_get_w_tmo(1);
        if ((btn & ~BUTTON_REPEAT) == BUTTON_MENU && shown > 2) return;
        if (sys_quit(btn)) return;
        int f = (int)((*rb->current_tick - t0) * FPS / HZ);
        if (f > OUTRO_N - 1) f = OUTRO_N - 1;
        if (f == shown) continue;
        shown = f;
        tt_compose(screen, &outro_f[f], a0 + outro_spin[f], NULL);
        tt_dim(screen, outro_f[f].dim);
        show_full();
    }
}

/* after a volume change the tape shows it for a moment, then the title again */
static long vol_until = -1;
static uint32_t vol_cp[24];
static int vol_n, vol_key;

/* play screen: the tape (laid down, then the title typed) when something changed */
static void tape_update(long now)
{
    if (vol_until >= 0 && now < vol_until && now - reveal_t0 >= TAPE_T) {
        if (vol_key == tape_key) return;
        tape_key = vol_key;
        tt_tape(screen, TAPE_BX, vol_cp, vol_n, vol_n, 0);
#if SCALED
        blit(TAPE_BX, TAPE_BY, TAPE_BW, TAPE_BH);
#else
        rb->lcd_bitmap_part(screen, TAPE_BX, TAPE_BY, STRIDE(SCREEN_MAIN, GFX_W, GFX_H),
                            TAPE_BX, TAPE_BY, TAPE_BW, TAPE_BH);
        rb->lcd_update_rect(TAPE_BX, TAPE_BY, TAPE_BW, TAPE_BH);
#endif
        return;
    }
    int edge = TAPE_BX;
    if (now - reveal_t0 < TAPE_T)
        edge = TAPE_BX + TAPE_BW - (int)(TAPE_BW * (now - reveal_t0) / TAPE_T);
    int shown = 0, scroll = 0;
    if (now >= type_t0) tt_type_at(title_cp, title_n, (int)((now - type_t0) * FPS / HZ), &shown, &scroll);
    int key = (edge * 128 + shown) * 1024 + scroll;
    if (key == tape_key) return;
    tape_key = key;
    tt_tape(screen, edge, title_cp, title_n, shown, scroll);
#if SCALED
    blit(TAPE_BX, TAPE_BY, TAPE_BW, TAPE_BH);
#else
    rb->lcd_bitmap_part(screen, TAPE_BX, TAPE_BY, STRIDE(SCREEN_MAIN, GFX_W, GFX_H),
                        TAPE_BX, TAPE_BY, TAPE_BW, TAPE_BH);
    rb->lcd_update_rect(TAPE_BX, TAPE_BY, TAPE_BW, TAPE_BH);
#endif
}

/* the play screen from the stored background, record at its angle */
static void show_play_screen(void)
{
    rb->memcpy(screen, gfx_bg, sizeof(screen));
    tt_tape(screen, TAPE_BX + TAPE_BW, title_cp, 0, 0, 0);       /* no tape yet */
    tt_draw_record(screen, (uint16_t)rec_ang);
    put_knob();
    show_full();
    tape_key = -1;
}

/* fwd / back: needle up, the record slides out, the next one in, needle down.
   The next song loads while the needle is up. Returns false on menu (quit). */
static bool play_change(int dir)
{
    if (n_songs() < 2) return true;
    int to = (song + dir + n_songs()) % n_songs();
    needle_up = 1;
    want_touch = 0;
    const uint16_t *lab0 = label565[song % LABEL_N], *lab1 = label565[to % LABEL_N];
    const uint16_t *art0 = tt_art;
    uint32_t spin0 = rec_ang << 8;
    long t0 = *rb->current_tick;
    int shown = -1;
    bool loading = false, ready = false;
    while (shown < CHANGE_N - 1) {
        long btn = rb->button_get_w_tmo(1);
        if ((btn & ~BUTTON_REPEAT) == BUTTON_MENU || sys_quit(btn)) return false;
        long now = *rb->current_tick;
        int f = (int)((now - t0) * FPS / HZ);
        if (!loading && f >= CHANGE_LIFT_END) {
            loading = true;
            load_begin(to, dir);
            /* a big cover takes a moment: the animation waits, it does not jump */
            t0 += *rb->current_tick - now;
        }
        if (loading && !ready) ready = load_poll();
        if (!ready && f > CHANGE_DROP) {            /* wait with the record landed, needle up */
            t0 += (long)(f - CHANGE_DROP) * HZ / FPS;
            f = CHANGE_DROP;
        }
        if (f > CHANGE_N - 1) f = CHANGE_N - 1;
        if (f == shown) continue;
        shown = f;
        uint32_t spin = spin0 + (uint32_t)(((int64_t)f * REV24_Q8 + 128) >> 8);
        tt_compose_change(screen, &change_f[f], dir, spin, lab0, lab1,
                          art0, user ? art_of(art_new) : NULL);
        tt_tape(screen, TAPE_BX, title_cp, title_n, tt_wipe_at(title_n, f), 0);
        tt_dim(screen, change_f[f].dim);
        show_full();
        rec_ang = (spin + 128) >> 8;
    }
    needle_down();
    show_play_screen();
    reveal_t0 = *rb->current_tick - TAPE_T;
    type_t0 = *rb->current_tick;
    tape_update(type_t0);
    return true;
}

/* hold fwd / back: the volume, one step at a time (kept, like the volume
   buttons of the music player) */
#if PLUGIN_API_VERSION >= 273
#define TT_VOLUME rb->global_status->volume
#else
#define TT_VOLUME rb->global_settings->volume
#endif
static void volume_step(int d)
{
    int v = TT_VOLUME + d;
    int lo = rb->sound_min(SOUND_VOLUME), hi = rb->sound_max(SOUND_VOLUME);
    if (v < lo) v = lo;
    if (v > hi) v = hi;
    TT_VOLUME = v;
    rb->sound_set(SOUND_VOLUME, v);
    char t[24];
    rb->snprintf(t, sizeof t, "VOL %d DB", v);
    vol_n = tt_utf8(t, vol_cp, 24);
    vol_key = -1000 - (v + 500);                 /* never a title key (those are >= 0) */
    vol_until = *rb->current_tick + HZ * 3 / 2;
}

static int16_t knob_from_to(int16_t from, int16_t to, long t, long dur)
{
    /* 4/6 of the time to cross with a small overshoot, then settle */
    if (t >= dur) return to;
    int32_t u = (int32_t)(t * 1000 / dur);               /* 0..1000 */
    int32_t e;
    if (u < 700) { int32_t q = u * 1000 / 700; e = q < 500 ? 2 * q * q / 1000 : 1000 - 2 * (1000 - q) * (1000 - q) / 1000; e = e * 108 / 100; }
    else { int32_t q = (u - 700) * 1000 / 300; int32_t s = q < 500 ? 2 * q * q / 1000 : 1000 - 2 * (1000 - q) * (1000 - q) / 1000; e = 1080 - 80 * s / 1000; }
    return (int16_t)(from + (to - from) * e / 1000);
}

static void draw(bool rpm45, int16_t knob)
{
    /* how far the record moved since the last frame, across the loop seam too */
    int32_t f = now_frame, d = f - last_frame;
    if (jumped) { jumped = 0; d = 0; }               /* back to the start of the song */
    if (d > S.len / 2) d -= S.len;
    if (d < -S.len / 2) d += S.len;
    last_frame = f;
    /* at 45 the label turns a bit more than the sound (approved look: 2x) */
    int64_t step = (int64_t)d * 65536 * 10 / (SR * 18);
    if (rpm45) step = step * 200 / 135;
    rec_ang += (uint32_t)step;
    tt_draw_record(screen, (uint16_t)rec_ang);
#if SCALED
    blit(REC_X, REC_Y, REC_WH, REC_WH);
#else
    rb->lcd_bitmap_part(screen, REC_X, REC_Y, STRIDE(SCREEN_MAIN, GFX_W, GFX_H), REC_X, REC_Y, REC_WH, REC_WH);
    rb->lcd_update_rect(REC_X, REC_Y, REC_WH, REC_WH);
#endif
    /* knob: nearest stored frame */
    int best = 0;
    for (int i = 1; i < KNOB_N; i++)
        if (ABS(knob_k[i] - knob) < ABS(knob_k[best] - knob)) best = i;
    if (best != knob_shown) {
        knob_shown = best;
        tt_knob_px = knob_px[best];
#if SCALED
        put_knob();
        blit(KNOB_X, KNOB_Y, KNOB_W, KNOB_H);
#else
        rb->lcd_bitmap((const fb_data *)knob_px[best], KNOB_X, KNOB_Y, KNOB_W, KNOB_H);
        rb->lcd_update_rect(KNOB_X, KNOB_Y, KNOB_W, KNOB_H);
#endif
    }
}

enum plugin_status plugin_start(const void *parameter)
{
    (void)parameter;
#if SCALED
    scale_init();
    {   /* the space around the picture: dark, like the frame */
        unsigned bg = rb->lcd_get_background();
        rb->lcd_set_background(LCD_RGBPACK(20, 17, 14));
        rb->lcd_clear_display();
        rb->lcd_update();
        rb->lcd_set_background(bg);
    }
#endif
    abuf = rb->plugin_get_audio_buffer(&abuf_size);   /* stops the music player */
    rb->audio_stop();
    if (!dec_setup(abuf, abuf_size)) {
        rb->splash(HZ * 3, "not enough memory");
        return PLUGIN_ERROR;
    }
    int first = dec_list_playlist();                  /* the playlist, from its song */
    if (first < 0) { dec_list_folders(); first = 0; } /* else every song in the folders */
    user = src_kind != SRC_NONE;
    if (user) {                                       /* random order, each song once */
        dec_shuffle(-1, (uint32_t)*rb->current_tick * 2654435761u ^ (uint32_t)n_user);
        first = 0;
    }
    needle_up = 1;
    load_begin(first, 1);
    set_song(song_next);                              /* the label of the first record */

    rpm45_at_start = rpm45_now = cfg_load_45();
    bool motor = true, rpm45 = rpm45_at_start;
    long knob_t0 = -1000;
    want_motor = 0; want_touch = 0; pend_clicks = 0; pend_gap = SR / 20; snap_vel = 0;

    rb->mixer_set_frequency(SR);
    /* the playback channel starts muted until the music player fades it in */
    rb->mixer_channel_set_amplitude(PCM_MIXER_CHAN_PLAYBACK, MIX_AMP_UNITY);
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    rb->cpu_boost(true);
#endif
#ifdef HAVE_WHEEL_POSITION
    rb->wheel_send_events(false);                /* get_more reads the wheel itself */
#endif
#if TT_NEW_API
    rb->mixer_channel_play_data(PCM_MIXER_CHAN_PLAYBACK, &cbs, NULL, 0);
#else
    rb->mixer_channel_play_data(PCM_MIXER_CHAN_PLAYBACK, get_more, NULL, 0);
#endif

    if (rpm45_at_start) {                             /* the knob starts at 45 */
        for (int i = 0; i < KNOB_N; i++)
            if (knob_k[i] == 100) { knob_shown = i; tt_knob_px = knob_px[i]; }
    }
    if (!play_intro()) return finish();
    show_play_screen();
    last_frame = now_frame;
    reveal_t0 = *rb->current_tick;
    type_t0 = reveal_t0 + TAPE_T;                    /* the title is typed once the tape is down */

    long last_click = 0;
    bool vol_held = false, sel_held = false;
    long awake_t = 0;
    while (true) {
        long btn = rb->button_get_w_tmo(HZ / 50);
        long now = *rb->current_tick;
        int dir = 0;
        {   /* fwd / back: a short press changes the song (on release), holding
               it changes the volume */
            long b = btn & ~(BUTTON_REPEAT | BUTTON_REL);
            if (b == BUTTON_RIGHT || b == BUTTON_LEFT) {
                int d = b == BUTTON_RIGHT ? 1 : -1;
                if (btn & BUTTON_REL) {
                    bool held = vol_held;
                    vol_held = false;
                    if (!held) {
                        if (!play_change(d)) return finish();
                        last_click = 0;
                        continue;
                    }
                } else if (btn & BUTTON_REPEAT) {
                    vol_held = true;
                    volume_step(d);
                } else {
                    vol_held = false;
                }
                btn = BUTTON_NONE;
            }
        }
        switch (btn & ~BUTTON_REPEAT) {
            case BUTTON_SCROLL_FWD:  dir = 1;  break;
            case BUTTON_SCROLL_BACK: dir = -1; break;
            case BUTTON_SELECT:
                /* the press stops the motor; still held, the record is spun back */
                if (!(btn & BUTTON_REPEAT)) { motor = !motor; sel_held = false; }
                else if (!sel_held && !needle_up) {
                    sel_held = true;
                    motor = true;
                    want_touch = 0;
                    want_spin = 1;
                }
                break;
            case BUTTON_PLAY:
                if (!(btn & BUTTON_REPEAT)) { rpm45 = !rpm45; rpm45_now = rpm45; knob_t0 = now; }
                break;
            case BUTTON_MENU:
                if (btn & BUTTON_REPEAT) break;
                if (user && motor && !needle_up) {           /* the music goes on after */
                    hand_song = song;
                    hand_ms = (unsigned long)((int64_t)now_frame * 1000 / SR);
                }
                play_outro();
                return finish();
            default:
                if (sys_quit(btn)) return finish();
                break;
        }
        if (dir) {
            long gap = now - last_click;          /* ticks of 10 ms */
            pend_gap = (int32_t)(gap * (SR / HZ));
            pend_clicks += dir;
            want_touch = 1;
            last_click = now;
        } else if (want_touch && now - last_click > HZ / 7) {
            want_touch = 0;                       /* thumb left the wheel */
        }
        want_motor = motor ? (rpm45 ? SE_ONE * 135 / 100 : SE_ONE) : 0;
        int16_t knob = knob_from_to(rpm45 ? 0 : 100, rpm45 ? 100 : 0, now - knob_t0, HZ / 4);
        if (needle_up && load_poll()) needle_down();        /* the first song was slow */
        /* the song ran out: the next one, like fwd */
        if (user && !needle_up && !dec_running && S.at_end && motor && !want_touch && !S.touch
            && dec_frames > SR && now - song_t0 > HZ) {
            if (!play_change(1)) return finish();
            continue;
        }
        draw(rpm45, knob);
        tape_update(now);
        /* the music player is stopped, so Rockbox counts the time to its idle
           power-off from the last key. While a record plays, keep it awake. */
        if (motor && !needle_up && now - awake_t > HZ * 5) {
            rb->reset_poweroff_timer();
            awake_t = now;
        }
    }
}
