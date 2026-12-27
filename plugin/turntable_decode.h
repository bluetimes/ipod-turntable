/***************************************************************************
 * turntable_decode.h — the user's own songs for the turntable.
 *
 * The song list is the music player's current playlist, or else every song
 * found under /iPod_Control/Music and /Music. A song is decoded with the
 * player's own codec on the codec thread, through the DSP (any rate -> 44.1
 * kHz stereo), mixed down to mono and appended to one buffer, so playback can
 * start after a second while the rest keeps coming in. Files are only read.
 *
 * Include after plugin.h; needs SR.
 * License: GPL-2.0-or-later (same as Rockbox).
 ****************************************************************************/
#ifndef TURNTABLE_DECODE_H
#define TURNTABLE_DECODE_H

/* Rockbox changed a few plugin calls after 4.0 (API 273). TT_NEW_API picks
   the current ones; without it the plugin builds against 4.0 and 3.15. */
#ifndef TT_NEW_API
#if PLUGIN_API_VERSION >= 287
#define TT_NEW_API 1
#else
#define TT_NEW_API 0
#endif
#endif
/* 3.15 (API 237) has no playlist calls for plugins: there the songs come
   from the music folders only. */
#if PLUGIN_API_VERSION >= 273
#define TT_HAS_PLAYLIST 1
#else
#define TT_HAS_PLAYLIST 0
#endif

#define DEC_FILEWIN  (1024 * 1024)          /* compressed file, read in windows */
#define DEC_DSPN     2048                   /* stereo frames per DSP pass */
#define DEC_PATHS    (160 * 1024)           /* folder scan: paths */
#define DEC_MAXSONGS 2000
#define DEC_ALIGN(p) ((void *)(((intptr_t)(p) + 15) & ~(intptr_t)15))

static struct codec_api ci;
static void *dec_codecmem;
static uint8_t *dec_win;
static size_t dec_win_len;
static off_t dec_win_off;
static int16_t *dec_dsp;
static struct mp3entry *dec_id3;
static int dec_fd = -1;
static size_t dec_filesize;
static bool dec_started;

static int16_t *pcm;                        /* the decoded song, mono 44.1 kHz */
static int32_t pcm_cap;                     /* frames that fit */
static volatile int32_t dec_frames;         /* frames decoded so far */
static volatile bool dec_running;
static volatile long dec_action;
static char dec_title[160];

/* song list */
enum { SRC_NONE, SRC_PLAYLIST, SRC_FOLDER };
static int src_kind;
static int n_user;                          /* songs in the list */
#if TT_HAS_PLAYLIST
static struct playlist_info *dec_pl;
static int pl_first;
#endif
static char *paths;
static size_t paths_used;
static uint32_t *path_off;

/* ---- the codec's view of the file ---- */

static bool dec_in_win(size_t size)
{
    off_t start = ci.curpos - dec_win_off;
    return start >= 0 && (size_t)start <= dec_win_len && size <= dec_win_len - (size_t)start;
}

static void dec_fill(off_t at)
{
    rb->lseek(dec_fd, at, SEEK_SET);
    size_t want = dec_filesize - (size_t)at;
    if (want > DEC_FILEWIN) want = DEC_FILEWIN;
    ssize_t n = rb->read(dec_fd, dec_win, want);
    dec_win_off = at;
    dec_win_len = n > 0 ? (size_t)n : 0;
}

static size_t dec_read_filebuf(void *ptr, size_t size)
{
    if (ci.curpos >= (off_t)dec_filesize) return 0;
    size_t real = dec_filesize - (size_t)ci.curpos;
    if (real > size) real = size;
    if (real > DEC_FILEWIN) {                    /* big read: straight from the file */
        rb->lseek(dec_fd, ci.curpos, SEEK_SET);
        ssize_t n = rb->read(dec_fd, ptr, real);
        if (n <= 0) return 0;
        ci.curpos += n;
        return (size_t)n;
    }
    if (!dec_in_win(real)) dec_fill(ci.curpos);
    if (!dec_in_win(real)) return 0;
    rb->memcpy(ptr, dec_win + (ci.curpos - dec_win_off), real);
    ci.curpos += real;
    return real;
}

static void *dec_request_buffer(size_t *realsize, size_t reqsize)
{
    size_t real = ci.curpos < (off_t)dec_filesize ? dec_filesize - (size_t)ci.curpos : 0;
    if (real > reqsize) real = reqsize;
    if (real > DEC_FILEWIN) real = DEC_FILEWIN;
    if (!dec_in_win(real)) dec_fill(ci.curpos);
    if (!dec_in_win(real)) real = 0;
    *realsize = real;
    return dec_win + (ci.curpos - dec_win_off);
}

static void dec_advance_buffer(size_t amount)
{
    ci.curpos += amount;
    ci.id3->offset = ci.curpos;
}

static bool dec_seek_buffer(size_t newpos) { ci.curpos = newpos; return true; }
static void dec_seek_complete(void) { }
static void dec_set_offset(size_t v) { ci.id3->offset = v; }
static void dec_set_elapsed(unsigned long v) { ci.id3->elapsed = v; }
static bool dec_loop_track(void) { return false; }
#if TT_NEW_API
static void dec_strip_filesize(off_t size) { ci.filesize = size; dec_filesize = (size_t)size; }
#endif
static void dec_configure(int setting, intptr_t value) { rb->dsp_configure(ci.dsp, setting, value); }

static long dec_get_command(intptr_t *param)
{
    (void)param;
    rb->yield();
    return dec_action;
}

static void *dec_get_buffer(size_t *size)
{
    *size = CODEC_SIZE;
    return dec_codecmem;
}

/* decoded audio: DSP to 44.1 kHz stereo, then mono at the end of the song buffer */
static void dec_insert(const void *ch1, const void *ch2, int count)
{
    struct dsp_buffer src;
    src.remcount = count;
    src.pin[0] = ch1;
    src.pin[1] = ch2;
    src.proc_mask = 0;
    for (int guard = 0; src.remcount > 0 && guard < 64; guard++) {
        struct dsp_buffer dst;
        dst.remcount = 0;
        dst.p16out = dec_dsp;
        dst.bufcount = DEC_DSPN;
#if TT_NEW_API
        rb->dsp_process(ci.dsp, &src, &dst, true);
#else
        rb->dsp_process(ci.dsp, &src, &dst);
#endif
        int n = dst.remcount;
        int32_t at = dec_frames;
        if (n > pcm_cap - at) n = pcm_cap - at;
        for (int i = 0; i < n; i++)
            pcm[at + i] = (int16_t)(((int32_t)dec_dsp[i * 2] + dec_dsp[i * 2 + 1]) >> 1);
        dec_frames = at + n;                     /* written first, counted after */
        if (dec_frames >= pcm_cap) { dec_action = CODEC_ACTION_HALT; return; }
    }
}

static void dec_init_ci(void)
{
    rb->memset(&ci, 0, sizeof(ci));
    ci.dsp = rb->dsp_get_config(CODEC_IDX_AUDIO);
    ci.codec_get_buffer = dec_get_buffer;
    ci.pcmbuf_insert = dec_insert;
    ci.set_elapsed = dec_set_elapsed;
    ci.read_filebuf = dec_read_filebuf;
    ci.request_buffer = dec_request_buffer;
    ci.advance_buffer = dec_advance_buffer;
    ci.seek_buffer = dec_seek_buffer;
    ci.seek_complete = dec_seek_complete;
    ci.set_offset = dec_set_offset;
    ci.configure = dec_configure;
    ci.get_command = dec_get_command;
    ci.loop_track = dec_loop_track;
#if TT_NEW_API
    ci.strip_filesize = dec_strip_filesize;
#endif
    ci.sleep = rb->sleep;
    ci.yield = rb->yield;
    ci.strcpy = rb->strcpy;
    ci.strlen = rb->strlen;
    ci.strcmp = rb->strcmp;
    ci.strcat = rb->strcat;
    ci.memset = rb->memset;
    ci.memcpy = rb->memcpy;
    ci.memmove = rb->memmove;
    ci.memcmp = rb->memcmp;
    ci.memchr = rb->memchr;
#if defined(DEBUG) || defined(SIMULATOR)
    ci.debugf = rb->debugf;
#endif
#ifdef ROCKBOX_HAS_LOGF
    ci.logf = rb->logf;
#endif
    ci.qsort = rb->qsort;
#ifdef RB_PROFILE
    ci.profile_thread = rb->profile_thread;
    ci.profstop = rb->profstop;
    ci.profile_func_enter = rb->profile_func_enter;
    ci.profile_func_exit = rb->profile_func_exit;
#endif
    ci.commit_dcache = rb->commit_dcache;
    ci.commit_discard_dcache = rb->commit_discard_dcache;
    ci.commit_discard_idcache = rb->commit_discard_idcache;
#if NUM_CORES > 1
    ci.create_thread = rb->create_thread;
    ci.thread_thaw = rb->thread_thaw;
    ci.thread_wait = rb->thread_wait;
    ci.semaphore_init = rb->semaphore_init;
    ci.semaphore_wait = rb->semaphore_wait;
    ci.semaphore_release = rb->semaphore_release;
#endif
#if defined(ARM_NEED_DIV0)
    ci.__div0 = rb->__div0;
#endif
}

static void dec_thread(void)
{
    int res = rb->codec_load_file(rb->get_codec_filename(dec_id3->codectype), &ci);
    if (res >= 0) rb->codec_run_proc();
    rb->codec_close();
    dec_running = false;
}

/* stop the decoder (if any) and close the file; the song buffer stays */
static void dec_stop(void)
{
    if (dec_started) {
        dec_action = CODEC_ACTION_HALT;
        long t0 = *rb->current_tick;
        while (dec_running && *rb->current_tick - t0 < HZ * 3) rb->sleep(1);
        rb->codec_thread_do_callback(NULL, NULL);
        dec_started = false;
    }
    if (dec_fd >= 0) { rb->close(dec_fd); dec_fd = -1; }
}

static void dec_title_from(const char *path)
{
    const char *t = dec_id3->title;
    if (t && *t) {
        rb->strlcpy(dec_title, t, sizeof(dec_title));
        return;
    }
    const char *b = rb->strrchr(path, '/');
    rb->strlcpy(dec_title, b ? b + 1 : path, sizeof(dec_title));
    char *dot = rb->strrchr(dec_title, '.');
    if (dot) *dot = 0;
}

/* ---- the album cover for the label ---- */
#define DEC_ARTWORK (256 * 1024)            /* the picture is decoded in here */
static uint8_t *dec_artwork;
static uint16_t art_px[2][ART_N * ART_N];   /* the record that plays, the one coming in */
static bool art_has[2];
static int art_cur, art_new;

/* find the song's cover (inside the file, or cover.jpg / .bmp next to it) and
   shrink it into slot art_new. Read only. The file must be open in dec_fd and
   its tags in dec_id3; the decoder must not run yet */
static void dec_art_load(void)
{
    art_new = !art_cur;
    art_has[art_new] = false;
#if defined(HAVE_ALBUMART) && defined(HAVE_JPEG)
    static char file[MAX_PATH];
    struct bitmap bm;
    const int fmt = FORMAT_NATIVE | FORMAT_RESIZE;
    int ok = 0;
    rb->memset(&bm, 0, sizeof(bm));
    bm.width = bm.height = ART_N;
    bm.data = dec_artwork;
    if (dec_id3->has_embedded_albumart && dec_id3->albumart.size > 0) {
#if TT_NEW_API
        if ((dec_id3->albumart.type & AA_CLEAR_FLAGS_MASK) == AA_TYPE_JPG) {
            rb->lseek(dec_fd, dec_id3->albumart.pos, SEEK_SET);
            ok = rb->clip_jpeg_fd(dec_fd, dec_id3->albumart.type, dec_id3->albumart.size,
                                  &bm, DEC_ARTWORK, fmt, NULL);
        }
#else
        if (dec_id3->albumart.type == AA_TYPE_JPG) {
            rb->lseek(dec_fd, dec_id3->albumart.pos, SEEK_SET);
            ok = rb->read_jpeg_fd(dec_fd, &bm, DEC_ARTWORK, fmt, NULL);
        }
#endif
    }
    if (ok <= 0 && rb->search_albumart_files(dec_id3, "", file, sizeof(file))) {
        const char *dot = rb->strrchr(file, '.');
        bm.width = bm.height = ART_N;
        bm.data = dec_artwork;
        if (dot && !rb->strcasecmp(dot, ".bmp"))
            ok = rb->read_bmp_file(file, &bm, DEC_ARTWORK, fmt, NULL);
        else
            ok = rb->read_jpeg_file(file, &bm, DEC_ARTWORK, fmt, NULL);
    }
    if (ok <= 0 || bm.width != ART_N || bm.height != ART_N) return;
    const fb_data *src = (const fb_data *)bm.data;
    for (int i = 0; i < ART_N * ART_N; i++) {
        uint16_t c = (uint16_t)src[i];
#if LCD_PIXELFORMAT == RGB565SWAPPED
        c = (uint16_t)((c << 8) | (c >> 8));
#endif
        art_px[art_new][i] = c;
    }
    art_has[art_new] = true;
#endif
}
static const uint16_t *art_of(int slot) { return art_has[slot] ? art_px[slot] : NULL; }

/* start decoding `path` into the song buffer from frame 0 */
static bool dec_start(const char *path)
{
    dec_stop();
    dec_frames = 0;
    dec_fd = rb->open(path, O_RDONLY);
    if (dec_fd < 0) return false;
#if TT_NEW_API
    dec_filesize = rb->ffilesize(dec_fd);
#else
    dec_filesize = rb->filesize(dec_fd);
#endif
    rb->memset(dec_id3, 0, sizeof(*dec_id3));
    if (!rb->get_metadata(dec_id3, dec_fd, path) || dec_id3->codectype == AFMT_UNKNOWN) {
        rb->close(dec_fd); dec_fd = -1;
        return false;
    }
    dec_title_from(path);
    dec_art_load();
    dec_init_ci();
    ci.filesize = dec_filesize;
    ci.id3 = dec_id3;
    ci.curpos = 0;
    dec_win_len = 0;
    dec_win_off = 0;
    rb->dsp_configure(ci.dsp, DSP_RESET, 0);
    rb->dsp_configure(ci.dsp, DSP_SET_OUT_FREQUENCY, SR);
    rb->dsp_configure(ci.dsp, DSP_FLUSH, 0);
    dec_action = CODEC_ACTION_NULL;
    dec_running = true;
    dec_started = true;
    rb->codec_thread_do_callback(dec_thread, NULL);
    return true;
}

/* ---- song list ---- */

static bool dec_is_song(const char *name)
{
    static const char *const ext[] = { "mp3", "m4a", "m4b", "aac", "ogg", "oga", "flac",
                                       "wav", "wma", "opus", "mp2", "mpc", "wv", "ape" };
    const char *dot = rb->strrchr(name, '.');
    if (!dot) return false;
    for (unsigned i = 0; i < sizeof(ext) / sizeof(ext[0]); i++)
        if (!rb->strcasecmp(dot + 1, ext[i])) return true;
    return false;
}

static void dec_scan(char *dir, size_t dlen, int depth)
{
    DIR *d = rb->opendir(dir);
    if (!d) return;
    struct dirent *e;
    while ((e = rb->readdir(d)) && n_user < DEC_MAXSONGS) {
        if (e->d_name[0] == '.') continue;
        size_t nlen = rb->strlen(e->d_name);
        if (dlen + 1 + nlen + 1 > MAX_PATH) continue;
        struct dirinfo info = rb->dir_get_info(d, e);
        dir[dlen] = '/';
        rb->memcpy(dir + dlen + 1, e->d_name, nlen + 1);
        if (info.attribute & ATTR_DIRECTORY) {
            if (depth < 4) dec_scan(dir, dlen + 1 + nlen, depth + 1);
        } else if (dec_is_song(e->d_name) && paths_used + dlen + nlen + 2 <= DEC_PATHS) {
            path_off[n_user++] = (uint32_t)paths_used;
            rb->memcpy(paths + paths_used, dir, dlen + 1 + nlen + 1);
            paths_used += dlen + 1 + nlen + 1;
        }
        dir[dlen] = 0;
    }
    rb->closedir(d);
}

/* the list to use and where to start in it; call before the audio buffer is taken */
static int dec_list_playlist(void)
{
#if !TT_HAS_PLAYLIST
    return -1;
#else
    int n = rb->playlist_amount();
    if (n <= 0) return -1;
    dec_pl = rb->playlist_get_current();
    pl_first = rb->playlist_get_first_index(dec_pl);
    src_kind = SRC_PLAYLIST;
    n_user = n;
    int cur = rb->playlist_get_display_index() - 1;
    return cur >= 0 && cur < n ? cur : 0;
#endif
}

static void dec_list_folders(void)
{
    static char dir[MAX_PATH];
    static const char *const roots[] = { "/iPod_Control/Music", "/Music" };
    n_user = 0;
    paths_used = 0;
    for (unsigned r = 0; r < 2; r++) {
        rb->strlcpy(dir, roots[r], sizeof(dir));
        dec_scan(dir, rb->strlen(dir), 0);
    }
    src_kind = n_user > 0 ? SRC_FOLDER : SRC_NONE;
}

/* the order the records come in: shuffled once, every song once per round,
   so the same song never comes twice in a row. `first` >= 0 stays at the
   front; -1 shuffles them all. */
static uint16_t dec_order[DEC_MAXSONGS];
static void dec_shuffle(int first, uint32_t seed)
{
    if (n_user > DEC_MAXSONGS) n_user = DEC_MAXSONGS;
    for (int i = 0; i < n_user; i++) dec_order[i] = (uint16_t)i;
    int lo = 0;                                         /* first slot that moves */
    if (first >= 0 && first < n_user) {
        dec_order[0] = (uint16_t)first; dec_order[first] = 0; lo = 1;
    }
    uint32_t r = seed | 1;
    for (int i = n_user - 1; i > lo; i--) {             /* Fisher-Yates over lo..n-1 */
        r ^= r << 13; r ^= r >> 17; r ^= r << 5;       /* xorshift32 */
        int j = lo + (int)(r % (uint32_t)(i - lo + 1));
        uint16_t t = dec_order[i]; dec_order[i] = dec_order[j]; dec_order[j] = t;
    }
}

static bool dec_path(int i, char *out)
{
    i = dec_order[i];
#if TT_HAS_PLAYLIST
    if (src_kind == SRC_PLAYLIST) {
        static struct playlist_track_info info;
        if (rb->playlist_get_track_info(dec_pl, (i + pl_first) % n_user, &info) < 0) return false;
        rb->strlcpy(out, info.filename, MAX_PATH);
        return true;
    }
#endif
    if (src_kind == SRC_FOLDER) {
        rb->strlcpy(out, paths + path_off[i], MAX_PATH);
        return true;
    }
    return false;
}

/* split the audio buffer: codec heap, file window, DSP out, paths, metadata, song */
static bool dec_setup(void *buf, size_t size)
{
    uint8_t *p = DEC_ALIGN(buf), *end = (uint8_t *)buf + size;
    dec_codecmem = p;                      p = DEC_ALIGN(p + CODEC_SIZE);
    dec_win = p;                           p = DEC_ALIGN(p + DEC_FILEWIN);
    dec_dsp = (int16_t *)p;                p = DEC_ALIGN(p + DEC_DSPN * 4);
    paths = (char *)p;                     p = DEC_ALIGN(p + DEC_PATHS);
    path_off = (uint32_t *)p;              p = DEC_ALIGN(p + DEC_MAXSONGS * 4);
    dec_id3 = (struct mp3entry *)p;        p = DEC_ALIGN(p + sizeof(struct mp3entry));
    dec_artwork = p;                       p = DEC_ALIGN(p + DEC_ARTWORK);
    if (p + SR * 4 > end) return false;
    pcm = (int16_t *)p;
    pcm_cap = (int32_t)((end - p) / 2);
    return true;
}

#endif
