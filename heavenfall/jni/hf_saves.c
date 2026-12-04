/* The app's saves over Heavenfall's save core: hf_saves.h says what and why. */
#include "hf_saves.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#ifdef _WIN32
#include <io.h>
#include <windows.h>
#endif

#include "export.h"

#ifndef O_BINARY
#define O_BINARY 0
#endif

#define PARTIAL "user.partial"   /* the own save being made, beside the `user` it becomes */
#define TEMP_SUFFIX ".hf-new"    /* a file being written, renamed over its name once whole */

typedef struct {
    char dir[HF_BRING_CONTAINERS][HF_SAVES_PATH];
    char own_root[HF_SAVES_PATH];   /* extdata/00000000/<own id> */
    char mh4u_root[HF_SAVES_PATH];  /* extdata/00000000/<MH4U's id> */
    char stamp[HF_BRING_STAMP];
    const char *console;
    int exporting;                  /* an export runs: MH4U's files may be written (hf_export_writable's names) */
} Io;

typedef struct {
    char *buf;
    size_t cap, len;
} Out;

static void put(Out *o, const char *fmt, ...) {
    va_list ap;
    int n;
    if (!o->buf || o->len + 1 >= o->cap) return;
    va_start(ap, fmt);
    n = vsnprintf(o->buf + o->len, o->cap - o->len, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    o->len += (size_t)n < o->cap - o->len ? (size_t)n : o->cap - o->len - 1;
}

/* ---- files and folders (POSIX on the phone; the host tests' MinGW too) ---- */

static int is_dir(const char *path) {
    struct stat st;
    return path[0] && stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static int exists(const char *path) {
    struct stat st;
    return stat(path, &st) == 0;
}

static int make_dir(const char *path) {
#ifdef _WIN32
    return mkdir(path);
#else
    return mkdir(path, 0770);
#endif
}

/* The folder and every missing parent. 0 when it is there. */
static int make_dirs(const char *path) {
    char p[HF_SAVES_PATH];
    size_t i, n = strlen(path);
    if (n == 0 || n >= sizeof p) return -1;
    memcpy(p, path, n + 1);
    for (i = 1; i <= n; i++) {
        if (p[i] != '/' && p[i] != 0) continue;
        p[i] = 0;
        if (!is_dir(p) && make_dir(p) != 0 && !is_dir(p)) return -1;
        p[i] = path[i];
    }
    return 0;
}

static int sync_fd(int fd) {
#ifdef _WIN32
    return _commit(fd);
#else
    return fsync(fd);
#endif
}

/* A folder's entries made lasting (a rename into it, a file made in it). */
static void sync_dir(const char *path) {
#ifndef _WIN32
    int fd = open(path, O_RDONLY);
    if (fd < 0) return;
    fsync(fd);
    close(fd);
#else
    (void)path;
#endif
}

/* `from` takes `to`'s place, `to` replaced if it is there. */
static int replace_file(const char *from, const char *to) {
#ifdef _WIN32
    return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) ? 0 : -1;
#else
    return rename(from, to);
#endif
}

static int join_path(char *out, size_t cap, const char *dir, const char *name) {
    int n = snprintf(out, cap, "%s/%s", dir, name);
    return n < 0 || (size_t)n >= cap ? -1 : 0;
}

/* A whole file into a new buffer: 0, 1 missing, -1 failed. */
static int load(const char *path, uint8_t **buf, uint32_t *size) {
    struct stat st;
    int fd;
    uint32_t at = 0;
    *buf = NULL;
    *size = 0;
    if (stat(path, &st) != 0) return errno == ENOENT ? 1 : -1;
    if (!S_ISREG(st.st_mode) || st.st_size > (off_t)HF_BRING_MAX_FILE) return -1;
    if ((fd = open(path, O_RDONLY | O_BINARY)) < 0) return -1;
    *size = (uint32_t)st.st_size;
    *buf = (uint8_t *)malloc(*size ? *size : 1);
    while (*buf && at < *size) {
        ssize_t got = read(fd, *buf + at, *size - at);
        if (got <= 0) break;
        at += (uint32_t)got;
    }
    close(fd);
    if (!*buf || at != *size) {
        free(*buf);
        *buf = NULL;
        return -1;
    }
    return 0;
}

/* `size` bytes as the whole file `path`: written beside it, made lasting, then renamed over it. 0 done. */
static int store(const char *path, const uint8_t *buf, uint32_t size) {
    char temp[HF_SAVES_PATH + 8], dir[HF_SAVES_PATH];
    const char *slash = strrchr(path, '/');
    uint32_t at = 0;
    int fd, bad = 0;
    if (snprintf(temp, sizeof temp, "%s%s", path, TEMP_SUFFIX) >= (int)sizeof temp || !slash ||
        (size_t)(slash - path) >= sizeof dir)
        return -1;
    memcpy(dir, path, (size_t)(slash - path));
    dir[slash - path] = 0;
    if ((fd = open(temp, O_WRONLY | O_CREAT | O_TRUNC | O_BINARY, 0660)) < 0) return -1;
    while (!bad && at < size) {
        ssize_t put_n = write(fd, buf + at, size - at);
        if (put_n <= 0) bad = 1;
        else at += (uint32_t)put_n;
    }
    if (sync_fd(fd) != 0) bad = 1;
    if (close(fd) != 0) bad = 1;
    if (bad || replace_file(temp, path) != 0) {
        unlink(temp);
        return -1;
    }
    sync_dir(dir);
    return 0;
}

static int copy_file(const char *from, const char *to) {
    uint8_t *buf;
    uint32_t size;
    int rc = load(from, &buf, &size);
    if (rc) return -1;
    rc = store(to, buf, size);
    free(buf);
    return rc;
}

/* A folder this layer made (the own save being made) and all it holds. */
static void remove_tree(const char *path) {
    DIR *d = opendir(path);
    struct dirent *e;
    if (!d) {
        unlink(path);
        return;
    }
    while ((e = readdir(d)) != NULL) {
        char child[HF_SAVES_PATH];
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        if (join_path(child, sizeof child, path, e->d_name)) continue;
        if (is_dir(child)) remove_tree(child);
        else unlink(child);
    }
    closedir(d);
    rmdir(path);
}

/* ---- the core's containers (bring.h HfSaveIo) ---- */

static int plain_name(const char *name) {
    return name && name[0] && !strchr(name, '/') && !strchr(name, '\\') && strcmp(name, ".") && strcmp(name, "..");
}

static int path_of(const Io *io, int c, const char *name, char *out, size_t cap) {
    if (c < 0 || c >= HF_BRING_CONTAINERS || !io->dir[c][0] || !plain_name(name)) return -1;
    return join_path(out, cap, io->dir[c], name);
}

static int io_has(void *ctx, int c) {
    const Io *io = (const Io *)ctx;
    return c >= 0 && c < HF_BRING_CONTAINERS && is_dir(io->dir[c]);
}

static int io_size(void *ctx, int c, const char *name, uint32_t *size) {
    const Io *io = (const Io *)ctx;
    char path[HF_SAVES_PATH];
    struct stat st;
    if (c >= 0 && c < HF_BRING_CONTAINERS && !io->dir[c][0]) return 1;   /* no such place (no own save): no file */
    if (path_of(io, c, name, path, sizeof path)) return -1;
    if (stat(path, &st) != 0) return errno == ENOENT || errno == ENOTDIR ? 1 : -1;
    if (!S_ISREG(st.st_mode) || st.st_size > (off_t)HF_BRING_MAX_FILE) return -1;
    *size = (uint32_t)st.st_size;
    return 0;
}

static int io_read(void *ctx, int c, const char *name, uint8_t *buf, uint32_t size) {
    const Io *io = (const Io *)ctx;
    char path[HF_SAVES_PATH];
    uint32_t at = 0;
    int fd;
    if (path_of(io, c, name, path, sizeof path) || (fd = open(path, O_RDONLY | O_BINARY)) < 0) return 1;
    while (at < size) {
        ssize_t got = read(fd, buf + at, size - at);
        if (got <= 0) break;
        at += (uint32_t)got;
    }
    close(fd);
    return at != size;
}

/* The one guard of every write and delete: MH4U's two places only in an export and only its names; the earlier save
 * and the restore's set never; the own save only where it is (never made here: create_world makes it). */
static int writable(const Io *io, int c, const char *name) {
    switch (c) {
    case HF_BRING_MH4U_SAVE:
    case HF_BRING_MH4U_EXTDATA:
        return io->exporting && hf_export_writable(c, name);
    case HF_BRING_HEAVENFALL:
        return is_dir(io->dir[c]);
    case HF_BRING_BACKUP:
    case HF_BRING_STATE:
        return make_dirs(io->dir[c]) == 0;
    default:
        return 0;
    }
}

static int io_write(void *ctx, int c, const char *name, const uint8_t *buf, uint32_t size) {
    const Io *io = (const Io *)ctx;
    char path[HF_SAVES_PATH];
    if (path_of(io, c, name, path, sizeof path) || !writable(io, c, name)) return 1;
    return store(path, buf, size) != 0;
}

static int io_remove(void *ctx, int c, const char *name) {
    const Io *io = (const Io *)ctx;
    char path[HF_SAVES_PATH];
    if (c == HF_BRING_BACKUP || path_of(io, c, name, path, sizeof path) || !writable(io, c, name)) return 1;
    if (unlink(path) != 0 && errno != ENOENT) return 1;
    if (c != HF_BRING_STATE) sync_dir(io->dir[c]);
    return 0;
}

static HfSaveIo io_of(Io *io) {
    HfSaveIo s;
    memset(&s, 0, sizeof s);
    s.ctx = io;
    s.has = io_has;
    s.size = io_size;
    s.read = io_read;
    s.write = io_write;
    s.remove = io_remove;
    s.stamp = io->stamp;
    s.console = io->console;
    s.commit = NULL;   /* plain folders: every write is made lasting by itself */
    return s;
}

/* ---- the places ---- */

static int hex8(const char *s) {
    int i;
    if (!s || strlen(s) != 8) return 0;
    for (i = 0; i < 8; i++)
        if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f') || (s[i] >= 'A' && s[i] <= 'F'))) return 0;
    return 1;
}

static int setup(Io *io, const HfSavePlaces *p) {
    int eur, bad = 0;
    memset(io, 0, sizeof *io);
    if (!p || !p->sdmc || !p->sdmc[0] || !hex8(p->title) || !p->backups || !p->backups[0] || !p->state || !p->state[0])
        return HF_SAVES_E_ARG;
    eur = !strcmp(p->title, "00126100");
    io->console = eur ? "EUR" : "USA";
    bad |= snprintf(io->dir[HF_BRING_MH4U_SAVE], HF_SAVES_PATH, "%s/title/00040000/%s/data/00000001", p->sdmc,
                    p->title) >= HF_SAVES_PATH;
    memcpy(io->dir[HF_BRING_EARLIER], io->dir[HF_BRING_MH4U_SAVE], HF_SAVES_PATH);
    bad |= snprintf(io->mh4u_root, HF_SAVES_PATH, "%s/extdata/00000000/%08X", p->sdmc,
                    eur ? HF_MH4U_EXTDATA_EUR : HF_MH4U_EXTDATA_USA) >= HF_SAVES_PATH;
    bad |= join_path(io->dir[HF_BRING_MH4U_EXTDATA], HF_SAVES_PATH, io->mh4u_root, "user");
    if (p->own_id) {
        bad |= snprintf(io->own_root, HF_SAVES_PATH, "%s/extdata/00000000/%08X", p->sdmc, (unsigned)p->own_id) >=
               HF_SAVES_PATH;
        bad |= join_path(io->dir[HF_BRING_HEAVENFALL], HF_SAVES_PATH, io->own_root, "user");
    }
    bad |= snprintf(io->dir[HF_BRING_STATE], HF_SAVES_PATH, "%s", p->state) >= HF_SAVES_PATH;
    return bad ? HF_SAVES_E_ARG : 0;
}

/* A new backup set <backups>/<stamp>, claimed by making its folder (an operation in the same second waits for the
 * next one), and the container pointed at its `which` folder. 0 done. */
static int claim_stamp(Io *io, const HfSavePlaces *p, const char *which) {
    char dir[HF_SAVES_PATH];
    int tries;
    if (make_dirs(p->backups)) return HF_SAVES_E_STAMP;
    for (tries = 0; tries < 40; tries++) {
        time_t now = time(NULL);
        struct tm *tm = localtime(&now);
        if (tm && strftime(io->stamp, sizeof io->stamp, "%Y-%m-%d_%H%M%S", tm) &&
            !join_path(dir, sizeof dir, p->backups, io->stamp) && !exists(dir) && make_dir(dir) == 0) {
            return snprintf(io->dir[HF_BRING_BACKUP], HF_SAVES_PATH, "%s/%s", dir, which) >= HF_SAVES_PATH
                       ? HF_SAVES_E_STAMP
                       : 0;
        }
#ifdef _WIN32
        Sleep(100);
#else
        {
            struct timespec wait = {0, 100000000L};
            nanosleep(&wait, NULL);
        }
#endif
    }
    io->stamp[0] = 0;
    return HF_SAVES_E_STAMP;
}

/* The same set's other folder (the move: its Bring's set, then its export's). */
static int beside_stamp(Io *io, const HfSavePlaces *p, const char *which) {
    return snprintf(io->dir[HF_BRING_BACKUP], HF_SAVES_PATH, "%s/%s/%s", p->backups, io->stamp, which) >=
                   HF_SAVES_PATH
               ? HF_SAVES_E_STAMP
               : 0;
}

/* A set that kept nothing is not left behind (its empty folders removed). */
static void tidy_stamp(const Io *io, const HfSavePlaces *p) {
    char dir[HF_SAVES_PATH], sub[HF_SAVES_PATH];
    if (!io->stamp[0] || join_path(dir, sizeof dir, p->backups, io->stamp)) return;
    if (!join_path(sub, sizeof sub, dir, "heavenfall")) rmdir(sub);
    if (!join_path(sub, sizeof sub, dir, "original")) rmdir(sub);
    rmdir(dir);
}

static void put_backup(Out *o, const Io *io, const HfSavePlaces *p) {
    char dir[HF_SAVES_PATH];
    put(o, "backup=%s\n", io->stamp[0] && !join_path(dir, sizeof dir, p->backups, io->stamp) && is_dir(dir) ? dir : "");
}

/* ---- the own save made, as core/save/bring.py create_world ---- */

/* A file of MH4U's extdata that never goes into the own save: the hunters' files (they come by a Bring), `system`
 * (MH4U's save archive's goes), Heavenfall Beta's sidecars, the earlier system's files, and anything named with a
 * dot (a file being written). */
static int not_copied(const char *name) {
    static const char *const per_slot[] = {HF_SIDECAR_ORIGINAL_USER_FMT, HF_SIDECAR_KEPT_EXTRAS_FMT,
                                           HF_SIDECAR_HEAV_FMT, HF_LEGACY_USER_FMT, HF_LEGACY_CARD_FMT,
                                           HF_LEGACY_RECORD_FMT, "user%d", "card%d"};
    char made[HF_BRING_NAME];
    int slot, k, gen;
    if (strchr(name, '.') || !strcmp(name, HF_FILE_SYSTEM_NAME)) return 1;
    for (slot = 1; slot <= HF_SAVE_SLOTS; slot++) {
        for (k = 0; k < (int)(sizeof per_slot / sizeof per_slot[0]); k++) {
            snprintf(made, sizeof made, per_slot[k], slot);
            if (!strcmp(name, made)) return 1;
        }
        for (gen = 0; gen < 2; gen++) {
            snprintf(made, sizeof made, HF_SIDECAR_USER_EXTRAS_FMT, slot, gen ? 'b' : 'a');
            if (!strcmp(name, made)) return 1;
            snprintf(made, sizeof made, HF_SIDECAR_CARD_EXTRAS_FMT, slot, gen ? 'b' : 'a');
            if (!strcmp(name, made)) return 1;
        }
    }
    return 0;
}

/* Every plain file of `from` (but those `skip` names) into `to`, a file `to` already holds kept when `keep`. */
static int copy_files(const char *from, const char *to, int (*skip)(const char *), int keep, char failed[]) {
    DIR *d = opendir(from);
    struct dirent *e;
    int rc = 0;
    if (!d) return -1;
    while (!rc && (e = readdir(d)) != NULL) {
        char src[HF_SAVES_PATH], dst[HF_SAVES_PATH];
        struct stat st;
        if (e->d_name[0] == '.' || (skip && skip(e->d_name))) continue;
        if (join_path(src, sizeof src, from, e->d_name) || join_path(dst, sizeof dst, to, e->d_name) ||
            stat(src, &st) != 0 || !S_ISREG(st.st_mode))
            continue;
        if (keep && exists(dst)) continue;
        if (copy_file(src, dst)) {
            snprintf(failed, HF_BRING_NAME, "%s", e->d_name);
            rc = -1;
        }
    }
    closedir(d);
    return rc;
}

/* The own save's files made in `stage` (made empty first): MH4U's extdata without what never goes, MH4U's `system`;
 * the folder's own files (its format record, its icon) beside `user`, when it has none. 0, or HF_SAVES_E_*. */
static int make_world(Io *io, const char *stage, char failed[]) {
    static const char *const needed[] = {HF_FILE_SYSTEM_NAME, HF_FILE_CARDBOX_NAME, HF_FILE_QUEST1_NAME,
                                         HF_FILE_QUEST2_NAME, HF_FILE_QUEST3_NAME,  HF_FILE_QUEST4_NAME,
                                         HF_FILE_QUEST5_NAME, HF_FILE_OTOMO1_NAME};
    char system_from[HF_SAVES_PATH], system_to[HF_SAVES_PATH], path[HF_SAVES_PATH];
    int k;
    failed[0] = 0;
    if (!is_dir(io->dir[HF_BRING_MH4U_EXTDATA]) ||
        join_path(system_from, sizeof system_from, io->dir[HF_BRING_MH4U_SAVE], HF_FILE_SYSTEM_NAME) ||
        !exists(system_from))
        return HF_SAVES_E_NO_MH4U;
    if (make_dirs(io->own_root)) {
        snprintf(failed, HF_BRING_NAME, "%s", "extdata");
        return HF_SAVES_E_WORLD;
    }
    remove_tree(stage);
    if (make_dir(stage) != 0 || copy_files(io->mh4u_root, io->own_root, NULL, 1, failed) ||
        copy_files(io->dir[HF_BRING_MH4U_EXTDATA], stage, not_copied, 0, failed) ||
        join_path(system_to, sizeof system_to, stage, HF_FILE_SYSTEM_NAME) || copy_file(system_from, system_to)) {
        if (!failed[0]) snprintf(failed, HF_BRING_NAME, "%s", HF_FILE_SYSTEM_NAME);
        remove_tree(stage);
        return HF_SAVES_E_WORLD;
    }
    for (k = 0; k < (int)(sizeof needed / sizeof needed[0]); k++) {
        if (!join_path(path, sizeof path, stage, needed[k]) && exists(path)) continue;
        snprintf(failed, HF_BRING_NAME, "%s", needed[k]);
        remove_tree(stage);
        return HF_SAVES_E_LACKS;
    }
    sync_dir(stage);
    return 0;
}

/* The staged save takes its place (the game finds it from now on). 0 done. */
static int publish_world(Io *io, const char *stage) {
    char user[HF_SAVES_PATH];
    if (join_path(user, sizeof user, io->own_root, "user") || exists(user) || rename(stage, user) != 0) return -1;
    sync_dir(io->own_root);
    snprintf(io->dir[HF_BRING_HEAVENFALL], HF_SAVES_PATH, "%s", user);
    return 0;
}

/* A move cut while it made the own save leaves `user.partial` (never found by the game) and maybe the journal of
 * its Bring into it: both go, as nothing of them was ever in place. Then a Bring cut in place is undone. */
static void settle(Io *io, const HfSavePlaces *p, const HfBlowfish *bf, Out *o) {
    char stage[HF_SAVES_PATH], stamp[HF_BRING_STAMP];
    HfSaveIo s = io_of(io);
    HfBringRecovery v;
    if (io->own_root[0] && !join_path(stage, sizeof stage, io->own_root, PARTIAL) && exists(stage)) {
        remove_tree(stage);
        io_remove(io, HF_BRING_STATE, HF_BRING_JOURNAL);
        put(o, "partial_removed=1\n");
    }
    if (!hf_bring_journal_stamp(&s, stamp)) return;
    if (snprintf(io->dir[HF_BRING_BACKUP], HF_SAVES_PATH, "%s/%s/heavenfall", p->backups, stamp) >= HF_SAVES_PATH)
        return;
    hf_bring_recover(&s, bf, &v);
    put(o, "recover_code=%d\nrecovered=%d\nrecover_kept=%d\n", v.code, v.restored, v.kept);
    io->dir[HF_BRING_BACKUP][0] = 0;
}

/* ---- the operations ---- */

typedef struct {
    Io io;
    HfBlowfish bf;
    Out out;
} Run;

static Run *begin(const HfSavePlaces *p, char *text, size_t cap, int *code) {
    Run *r;
    if (text && cap) text[0] = 0;
    if (!(r = (Run *)calloc(1, sizeof *r))) {
        if (text && cap) snprintf(text, cap, "code=%d\n", HF_BRING_E_MEMORY);
        return NULL;
    }
    r->out.buf = text;
    r->out.cap = cap;
    *code = setup(&r->io, p);
    hf_blowfish_init(&r->bf);
    return r;
}

static void side_text(Out *o, int slot, const char *which, const HfBringSide *s) {
    char name[sizeof s->name];
    size_t i;
    const char *state = !s->present || (s->readable && !s->hunter) ? "empty" : !s->readable ? "damaged" : "hunter";
    snprintf(name, sizeof name, "%s", s->name);
    for (i = 0; name[i]; i++)
        if ((unsigned char)name[i] < 0x20) name[i] = ' ';   /* one line each */
    put(o, "s%d.%s=%s\n", slot, which, state);
    if (strcmp(state, "hunter")) return;
    put(o, "s%d.%s.name=%s\ns%d.%s.hr=%u\ns%d.%s.time=%u\n", slot, which, name, slot, which, (unsigned)s->hr, slot,
        which, (unsigned)s->play_time);
}

void hf_saves_slots(const HfSavePlaces *p, char *text, size_t cap) {
    int code, slot;
    char stamp[HF_BRING_STAMP];
    HfSaveIo s;
    Run *r = begin(p, text, cap, &code);
    if (!r) return;
    if (code) {
        put(&r->out, "code=%d\n", code);
        free(r);
        return;
    }
    s = io_of(&r->io);
    put(&r->out, "code=0\nconsole=%s\nworld=%d\nmh4u=%d\nundo=%s\n", r->io.console, io_has(&r->io, HF_BRING_HEAVENFALL),
        io_has(&r->io, HF_BRING_MH4U_SAVE) && io_has(&r->io, HF_BRING_MH4U_EXTDATA),
        hf_export_record_stamp(&s, stamp) ? stamp : "");
    for (slot = 1; slot <= HF_SAVE_SLOTS; slot++) {
        HfBringSlot info;
        if (hf_bring_slot_info(&s, &r->bf, HF_BRING_MH4U_SAVE, slot, &info)) {
            put(&r->out, "s%d.mh4u=damaged\ns%d.own=damaged\ns%d.sidecars=0\n", slot, slot, slot);
            continue;
        }
        side_text(&r->out, slot, "mh4u", &info.mh4u);
        side_text(&r->out, slot, "own", &info.heavenfall);
        put(&r->out, "s%d.sidecars=%d\n", slot, info.sidecars);
    }
    free(r);
}

static void bring_text(Out *o, const HfBringResult *b) {
    put(o, "code=%d\njoined=%d\nleft_over=%u\nbacked_up=%d\nwritten=%d\nrolled_back=%d\nfailed=%s\n", b->code, b->joined,
        (unsigned)b->left_over, b->backed_up, b->written, b->rolled_back, b->failed);
}

static void export_text(Out *o, const HfExportResult *e) {
    put(o, "code=%d\nother=%d\nnewer=%d\nset_aside=%d\nbacked_up=%d\nwritten=%d\nrolled_back=%d\nfailed=%s\n", e->code,
        e->other, e->newer, e->set_aside, e->backed_up, e->written, e->rolled_back, e->failed);
}

/* The own save there, made when the game has not made it (`made` set). 0, or HF_SAVES_E_*. */
static int ensure_world(Io *io, int *made, char failed[]) {
    char stage[HF_SAVES_PATH];
    int rc;
    *made = 0;
    if (io_has(io, HF_BRING_HEAVENFALL)) return 0;
    if (join_path(stage, sizeof stage, io->own_root, PARTIAL)) return HF_SAVES_E_ARG;
    if ((rc = make_world(io, stage, failed))) return rc;
    if (publish_world(io, stage)) {
        remove_tree(stage);
        snprintf(failed, HF_BRING_NAME, "%s", "user");
        return HF_SAVES_E_WORLD;
    }
    *made = 1;
    return 0;
}

static void bring_op(const HfSavePlaces *p, int slot, int replace, int common, char *text, size_t cap) {
    int code, made = 0;
    char failed[HF_BRING_NAME] = "";
    HfBringResult b;
    HfSaveIo s;
    Run *r = begin(p, text, cap, &code);
    if (!r) return;
    if (!code && !p->own_id) code = HF_SAVES_E_NO_OWN;
    if (!code) settle(&r->io, p, &r->bf, &r->out);
    if (!code && common && !io_has(&r->io, HF_BRING_HEAVENFALL)) code = HF_BRING_E_NO_WORLD;   /* a hunter first */
    if (!code && !common) code = ensure_world(&r->io, &made, failed);
    if (!code) code = claim_stamp(&r->io, p, "heavenfall");
    if (code) {
        put(&r->out, "code=%d\nmade=%d\nfailed=%s\n", code, made, failed);
        free(r);
        return;
    }
    s = io_of(&r->io);
    memset(&b, 0, sizeof b);
    if (common) hf_bring_common(&s, &b);
    else hf_bring_slot(&s, &r->bf, HF_BRING_MH4U_SAVE, slot, replace ? HF_BRING_REPLACE : 0, &b);
    bring_text(&r->out, &b);
    put(&r->out, "made=%d\n", made);
    tidy_stamp(&r->io, p);
    put_backup(&r->out, &r->io, p);
    free(r);
}

void hf_saves_bring(const HfSavePlaces *p, int slot, int replace, char *text, size_t cap) {
    bring_op(p, slot, replace, 0, text, cap);
}

void hf_saves_bring_common(const HfSavePlaces *p, char *text, size_t cap) { bring_op(p, 0, 0, 1, text, cap); }

/* kind: 0 a slot, 1 the shared files, 2 the undo. */
static void export_op(const HfSavePlaces *p, int kind, int slot, int replace, char *text, size_t cap) {
    int code;
    char restore[HF_BRING_STAMP];
    HfExportResult e;
    HfSaveIo s;
    Run *r = begin(p, text, cap, &code);
    if (!r) return;
    if (!code && !p->own_id && kind != 2) code = HF_SAVES_E_NO_OWN;
    if (!code) settle(&r->io, p, &r->bf, &r->out);
    s = io_of(&r->io);
    if (!code && kind == 2) {
        if (!hf_export_record_stamp(&s, restore)) code = HF_EXPORT_E_NOTHING;
        else if (snprintf(r->io.dir[HF_BRING_RESTORE], HF_SAVES_PATH, "%s/%s/original", p->backups, restore) >=
                 HF_SAVES_PATH)
            code = HF_SAVES_E_ARG;
    }
    if (!code) code = claim_stamp(&r->io, p, "original");
    if (code) {
        put(&r->out, "code=%d\n", code);
        free(r);
        return;
    }
    s = io_of(&r->io);
    memset(&e, 0, sizeof e);
    r->io.exporting = 1;
    if (kind == 0) hf_export_slot(&s, &r->bf, slot, replace ? HF_EXPORT_REPLACE : 0, &e);
    else if (kind == 1) hf_export_common(&s, &e);
    else hf_export_undo(&s, &e);
    r->io.exporting = 0;
    export_text(&r->out, &e);
    tidy_stamp(&r->io, p);
    put_backup(&r->out, &r->io, p);
    free(r);
}

void hf_saves_export(const HfSavePlaces *p, int slot, int replace, char *text, size_t cap) {
    export_op(p, 0, slot, replace, text, cap);
}

void hf_saves_export_common(const HfSavePlaces *p, char *text, size_t cap) { export_op(p, 1, 0, 0, text, cap); }

void hf_saves_undo(const HfSavePlaces *p, char *text, size_t cap) { export_op(p, 2, 0, 0, text, cap); }

void hf_saves_move(const HfSavePlaces *p, char *text, size_t cap) {
    int code, slot, brought = 0, staged = 0, made = 0, done;
    char stage[HF_SAVES_PATH], failed[HF_BRING_NAME] = "";
    HfMove m;
    HfSaveIo s;
    Run *r = begin(p, text, cap, &code);
    if (!r) return;
    memset(&m, 0, sizeof m);
    if (!code && !p->own_id) code = HF_SAVES_E_NO_OWN;
    if (code) {   /* nothing this layer can ever move: the mark goes */
        put(&r->out, "due=0\ncode=%d\ndone=1\n", code);
        free(r);
        return;
    }
    settle(&r->io, p, &r->bf, &r->out);
    /* the phone's own rule of when (the app's mark), not the console's record: the record only stops a repeat */
    io_remove(&r->io, HF_BRING_STATE, HF_MOVE_RECORD);
    s = io_of(&r->io);
    if (!hf_move_due(&s, &r->bf)) {
        put(&r->out, "due=0\ncode=0\ndone=1\n");
        free(r);
        return;
    }
    if (!io_has(&r->io, HF_BRING_HEAVENFALL)) {   /* the game has not made it: made here, in place only with hunters */
        if (join_path(stage, sizeof stage, r->io.own_root, PARTIAL)) code = HF_SAVES_E_ARG;
        if (!code) code = make_world(&r->io, stage, failed);
        if (!code) {
            snprintf(r->io.dir[HF_BRING_HEAVENFALL], HF_SAVES_PATH, "%s", stage);
            staged = 1;
        }
    }
    if (!code) code = claim_stamp(&r->io, p, "heavenfall");
    if (code) {   /* MH4U's save cannot make one (no extdata, a file missing): nothing to try again */
        if (staged) remove_tree(stage);
        done = code == HF_SAVES_E_NO_MH4U || code == HF_SAVES_E_LACKS;
        put(&r->out, "due=1\ncode=%d\nmade=0\nfailed=%s\ndone=%d\n", code, failed, done);
        free(r);
        return;
    }
    s = io_of(&r->io);
    hf_move_bring(&s, &r->bf, &m);
    for (slot = 0; slot < HF_SAVE_SLOTS; slot++) brought |= m.slot[slot] & HF_MOVE_BROUGHT;
    if (staged) {
        if (!m.code && brought && publish_world(&r->io, stage) == 0) {
            made = 1;
        } else {
            if (!m.code && brought) {   /* brought, but not put in place: nothing moved */
                m.code = HF_EXPORT_E_WRITE;
                snprintf(m.failed, sizeof m.failed, "%s", "user");
            }
            remove_tree(stage);
            r->io.dir[HF_BRING_HEAVENFALL][0] = 0;
            if (m.code) memset(m.slot, 0, sizeof m.slot);
            brought = 0;
        }
    }
    if (!m.code && brought && !beside_stamp(&r->io, p, "original")) {
        s = io_of(&r->io);
        r->io.exporting = 1;
        hf_move_export(&s, &r->bf, &m);
        r->io.exporting = 0;
    }
    /* done: moved (whatever the export did: the hunters are in), taken (Bring them by hand), or nothing could come;
       a read or write that failed changed nothing: tried again */
    done = m.code == 0;
    put(&r->out, "due=%d\ncode=%d\ntaken=%d\nmade=%d\n", m.due, m.code, m.taken, made);
    for (slot = 1; slot <= HF_SAVE_SLOTS; slot++)
        put(&r->out, "s%d.slot=%d\ns%d.kept=%d\n", slot, m.slot[slot - 1], slot, m.kept[slot - 1]);
    put(&r->out, "export_code=%d\nrolled_back=%d\nunrecorded=%d\nfailed=%s\ndone=%d\n", m.export_code, m.rolled_back,
        m.unrecorded, m.failed, done);
    tidy_stamp(&r->io, p);
    put_backup(&r->out, &r->io, p);
    free(r);
}
