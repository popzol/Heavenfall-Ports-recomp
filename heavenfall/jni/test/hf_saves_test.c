/* Tests of the saves layer (../hf_saves.c) over fixtures/saves (make_save_fixtures.py): on a copy of the phone's save
 * left by Heavenfall Beta's earlier sets, each operation must leave the save folder's every file as Heavenfall's PC
 * program leaves it, byte for byte (expected.txt), and keep its own rules (never twice, never over a played own save,
 * nothing half made left). Usage: hf_saves_test <fixtures folder> <scratch folder>; the exit code is the number of
 * tests that failed. */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "hf_saves.h"
#include "sha256.h"

#define PATH 1024
#define TEXT 4096
#define MAX_LINES 512

static const char *fixtures, *scratch;
static int failures, checks_failed;
static char own_hex[16];

typedef struct {
    char kase[32], path[256], sha[65];
    long size;
} Line;
static Line expected[MAX_LINES];
static int expected_count;

#define CHECK(cond, ...)                                                                                              \
    do {                                                                                                              \
        if (!(cond)) {                                                                                                \
            checks_failed++;                                                                                          \
            printf("  FAIL %s:%d: ", __FILE__, __LINE__);                                                             \
            printf(__VA_ARGS__);                                                                                      \
            printf("\n");                                                                                             \
        }                                                                                                             \
    } while (0)

static void begin(void) { checks_failed = 0; }
static void end(const char *name) {
    printf("%s %s\n", checks_failed ? "FAIL" : "ok  ", name);
    if (checks_failed) failures++;
}

static int is_dir(const char *p) {
    struct stat st;
    return stat(p, &st) == 0 && S_ISDIR(st.st_mode);
}

static void make_dir(const char *p) {
#ifdef _WIN32
    mkdir(p);
#else
    mkdir(p, 0770);
#endif
}

static void make_dirs(const char *path) {
    char p[PATH];
    size_t i, n = strlen(path);
    memcpy(p, path, n + 1);
    for (i = 1; i <= n; i++) {
        if (p[i] != '/' && p[i] != 0) continue;
        p[i] = 0;
        if (!is_dir(p)) make_dir(p);
        p[i] = path[i];
    }
}

static void rmtree(const char *path) {
    DIR *d = opendir(path);
    struct dirent *e;
    if (!d) {
        unlink(path);
        return;
    }
    while ((e = readdir(d)) != NULL) {
        char child[PATH];
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        snprintf(child, sizeof child, "%s/%s", path, e->d_name);
        if (is_dir(child)) rmtree(child);
        else unlink(child);
    }
    closedir(d);
    rmdir(path);
}

static uint8_t *slurp(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    uint8_t *buf;
    long n;
    *len = 0;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    buf = (uint8_t *)malloc(n > 0 ? (size_t)n : 1);
    if (buf && n > 0 && fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    *len = (size_t)n;
    return buf;
}

static void spill(const char *path, const void *data, size_t n) {
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fwrite(data, 1, n, f);
    fclose(f);
}

static void copy_tree(const char *from, const char *to) {
    DIR *d = opendir(from);
    struct dirent *e;
    make_dirs(to);
    if (!d) return;
    while ((e = readdir(d)) != NULL) {
        char a[PATH], b[PATH];
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        snprintf(a, sizeof a, "%s/%s", from, e->d_name);
        snprintf(b, sizeof b, "%s/%s", to, e->d_name);
        if (is_dir(a)) {
            copy_tree(a, b);
        } else {
            size_t n;
            uint8_t *data = slurp(a, &n);
            spill(b, data, n);
            free(data);
        }
    }
    closedir(d);
}

static void sha_hex(const uint8_t *data, size_t n, char hex[65]) {
    uint8_t digest[32];
    int i;
    sha256_buf(data, n, digest);
    for (i = 0; i < 32; i++) sprintf(hex + 2 * i, "%02x", digest[i]);
}

static void load_expected(void) {
    char path[PATH], line[512];
    FILE *f;
    snprintf(path, sizeof path, "%s/saves/expected.txt", fixtures);
    if (!(f = fopen(path, "r"))) {
        printf("no %s\n", path);
        exit(99);
    }
    while (fgets(line, sizeof line, f)) {
        Line *l = &expected[expected_count];
        if (sscanf(line, "own %15s", own_hex) == 1) continue;
        if (expected_count < MAX_LINES && sscanf(line, "tree %31s %255s %ld %64s", l->kase, l->path, &l->size, l->sha) == 4)
            expected_count++;
    }
    fclose(f);
}

/* A case's folders: <scratch>/<name>/{sdmc, backups, state}, the sdmc a copy of the start save. */
typedef struct {
    char root[PATH], sdmc[PATH], backups[PATH], state[PATH];
    HfSavePlaces p;
} Case;

static void fresh(Case *c, const char *name) {
    char start[PATH];
    snprintf(c->root, sizeof c->root, "%s/%s", scratch, name);
    rmtree(c->root);
    snprintf(c->sdmc, sizeof c->sdmc, "%s/sdmc", c->root);
    snprintf(c->backups, sizeof c->backups, "%s/backups", c->root);
    snprintf(c->state, sizeof c->state, "%s/state", c->root);
    snprintf(start, sizeof start, "%s/saves/start", fixtures);
    copy_tree(start, c->sdmc);
    c->p.sdmc = c->sdmc;
    c->p.title = "00126300";
    c->p.own_id = (uint32_t)strtoul(own_hex, NULL, 16);
    c->p.backups = c->backups;
    c->p.state = c->state;
}

/* A key's value in an operation's text ("" when it is not there). */
static const char *field(const char *text, const char *key, char *out, size_t cap) {
    size_t n = strlen(key);
    const char *at = text;
    out[0] = 0;
    while (at && *at) {
        if (!strncmp(at, key, n) && at[n] == '=') {
            const char *v = at + n + 1, *eol = strchr(v, '\n');
            size_t len = eol ? (size_t)(eol - v) : strlen(v);
            if (len >= cap) len = cap - 1;
            memcpy(out, v, len);
            out[len] = 0;
            return out;
        }
        at = strchr(at, '\n');
        if (at) at++;
    }
    return out;
}

static int field_int(const char *text, const char *key) {
    char v[64];
    field(text, key, v, sizeof v);
    return v[0] ? atoi(v) : -9999;
}

/* Every file under `dir` (relative to `base`), checked against the case's expected lines; `seen` counts them. */
static void walk(const char *base, const char *rel, const char *kase, int *seen) {
    char dir[PATH];
    DIR *d;
    struct dirent *e;
    snprintf(dir, sizeof dir, "%s%s%s", base, rel[0] ? "/" : "", rel);
    if (!(d = opendir(dir))) return;
    while ((e = readdir(d)) != NULL) {
        char sub[PATH], full[PATH];
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        snprintf(sub, sizeof sub, "%s%s%s", rel, rel[0] ? "/" : "", e->d_name);
        snprintf(full, sizeof full, "%s/%s", base, sub);
        if (is_dir(full)) {
            walk(base, sub, kase, seen);
        } else {
            int i, found = 0;
            size_t n;
            uint8_t *data = slurp(full, &n);
            char hex[65];
            sha_hex(data, n, hex);
            free(data);
            for (i = 0; i < expected_count; i++) {
                if (strcmp(expected[i].kase, kase) || strcmp(expected[i].path, sub)) continue;
                found = 1;
                CHECK((long)n == expected[i].size && !strcmp(hex, expected[i].sha), "%s: %s differs from the PC's", kase,
                      sub);
            }
            CHECK(found, "%s: %s is not in the PC's result", kase, sub);
            (*seen)++;
        }
    }
    closedir(d);
}

static void check_tree(const Case *c, const char *kase) {
    int i, want = 0, seen = 0;
    for (i = 0; i < expected_count; i++) want += !strcmp(expected[i].kase, kase);
    CHECK(want > 0, "no expected tree %s", kase);
    walk(c->sdmc, "", kase, &seen);
    CHECK(seen == want, "%s: %d files, the PC's %d", kase, seen, want);
}

static void own_path(const Case *c, const char *tail, char *out, size_t cap) {
    snprintf(out, cap, "%s/extdata/00000000/%08X%s", c->sdmc, (unsigned)c->p.own_id, tail);
}

/* ---- the tests ---- */

static void test_the_move_is_the_pc_s_byte_for_byte(void) {
    Case c;
    char text[TEXT], partial[PATH];
    begin();
    fresh(&c, "move");
    hf_saves_move(&c.p, text, sizeof text);
    CHECK(field_int(text, "code") == 0 && field_int(text, "done") == 1 && field_int(text, "made") == 1, "move: %s",
          text);
    CHECK(field_int(text, "s1.slot") == 3 && field_int(text, "s2.slot") == 3 && field_int(text, "s3.slot") == 0,
          "slots: %s", text);
    CHECK(field_int(text, "export_code") == 0, "export: %s", text);
    check_tree(&c, "move");
    own_path(&c, "/user.partial", partial, sizeof partial);
    CHECK(!is_dir(partial), "the staging folder is left");
    hf_saves_undo(&c.p, text, sizeof text);
    CHECK(field_int(text, "code") == 0, "undo: %s", text);
    check_tree(&c, "move_undo");
    end("the move after the update and its Restore leave every file as the PC's");
}

static void test_the_move_is_never_made_twice_or_over_a_played_save(void) {
    Case c;
    char text[TEXT];
    begin();
    fresh(&c, "move_twice");
    hf_saves_move(&c.p, text, sizeof text);
    CHECK(field_int(text, "code") == 0, "first: %s", text);
    hf_saves_move(&c.p, text, sizeof text);   /* the own save holds the hunters now: nothing is written */
    CHECK(field_int(text, "taken") == 1 && field_int(text, "done") == 1, "second: %s", text);
    check_tree(&c, "move");
    end("a second move finds the own save played and writes nothing");
}

static void test_a_move_with_nothing_to_move(void) {
    Case c;
    char text[TEXT], path[PATH], own[PATH];
    begin();
    fresh(&c, "move_empty");
    snprintf(path, sizeof path, "%s/title/00040000/00126300/data/00000001/user1", c.sdmc);
    unlink(path);
    snprintf(path, sizeof path, "%s/title/00040000/00126300/data/00000001/user2", c.sdmc);
    unlink(path);
    hf_saves_move(&c.p, text, sizeof text);
    own_path(&c, "", own, sizeof own);
    CHECK(field_int(text, "due") == 0 && field_int(text, "done") == 1, "empty: %s", text);
    CHECK(!is_dir(own), "the own save was made with nothing to move");
    c.p.own_id = 0;   /* a set that plays on MH4U's save */
    hf_saves_move(&c.p, text, sizeof text);
    CHECK(field_int(text, "done") == 1 && field_int(text, "code") == HF_SAVES_E_NO_OWN, "no own: %s", text);
    end("no hunter or no own save: nothing is made and the mark goes");
}

static void test_a_move_cut_while_making_the_own_save_is_cleared(void) {
    Case c;
    char text[TEXT], partial[PATH], file[PATH], journal[PATH];
    begin();
    fresh(&c, "move_cut");
    own_path(&c, "/user.partial", partial, sizeof partial);
    make_dirs(partial);
    snprintf(file, sizeof file, "%s/user1", partial);
    spill(file, "half", 4);
    make_dirs(c.state);
    snprintf(journal, sizeof journal, "%s/bring_journal", c.state);
    spill(journal, "junk", 4);
    hf_saves_slots(&c.p, text, sizeof text);   /* any operation settles it first; the slots' too */
    hf_saves_move(&c.p, text, sizeof text);
    CHECK(field_int(text, "code") == 0 && field_int(text, "partial_removed") == 1, "move: %s", text);
    check_tree(&c, "move");
    end("a move cut while it made the own save leaves nothing half made: the next one starts clean");
}

static void test_bring_and_take_are_the_pc_s_byte_for_byte(void) {
    Case c;
    char text[TEXT];
    begin();
    fresh(&c, "bring1");
    hf_saves_bring_common(&c.p, text, sizeof text);   /* no own save yet: a hunter first, as the PC */
    CHECK(field_int(text, "code") == -2, "common first: %s", text);
    hf_saves_bring(&c.p, 1, 0, text, sizeof text);
    CHECK(field_int(text, "code") == 0 && field_int(text, "made") == 1 && field_int(text, "joined") == 1, "bring: %s",
          text);
    check_tree(&c, "bring1");
    hf_saves_bring(&c.p, 1, 0, text, sizeof text);   /* the slot holds a hunter now: asked first */
    CHECK(field_int(text, "code") == -4, "taken: %s", text);
    check_tree(&c, "bring1");
    hf_saves_bring_common(&c.p, text, sizeof text);
    CHECK(field_int(text, "code") == 0, "common: %s", text);
    check_tree(&c, "bring1_common");
    fresh(&c, "bring1_export1");
    hf_saves_bring(&c.p, 1, 0, text, sizeof text);
    hf_saves_export(&c.p, 1, 0, text, sizeof text);   /* MH4U's slot holds the hunter: asked first */
    CHECK(field_int(text, "code") == -4 && field_int(text, "other") == 0, "export asked: %s", text);
    check_tree(&c, "bring1");
    hf_saves_export(&c.p, 1, 1, text, sizeof text);
    CHECK(field_int(text, "code") == 0, "export: %s", text);
    check_tree(&c, "bring1_export1");
    end("Bring, the shared files and Take to MH4U leave every file as the PC's");
}

static void test_the_slots_say_both_sides(void) {
    Case c;
    char text[TEXT], v[64];
    begin();
    fresh(&c, "slots");
    hf_saves_slots(&c.p, text, sizeof text);
    CHECK(field_int(text, "world") == 0 && field_int(text, "mh4u") == 1, "places: %s", text);
    CHECK(!strcmp(field(text, "s1.mh4u", v, sizeof v), "hunter") && field_int(text, "s1.sidecars") == 1, "s1: %s", text);
    CHECK(!strcmp(field(text, "s2.mh4u.name", v, sizeof v), "Otra"), "s2 name: %s", text);
    CHECK(!strcmp(field(text, "s3.mh4u", v, sizeof v), "empty") && !strcmp(field(text, "s1.own", v, sizeof v), "empty"),
          "s3: %s", text);
    hf_saves_move(&c.p, text, sizeof text);
    hf_saves_slots(&c.p, text, sizeof text);
    CHECK(field_int(text, "world") == 1 && !strcmp(field(text, "s1.own", v, sizeof v), "hunter"), "after: %s", text);
    CHECK(field(text, "undo", v, sizeof v)[0] != 0, "the move's export can be undone: %s", text);
    end("the slots page reads both saves");
}

static void test_nothing_without_places(void) {
    HfSavePlaces p = {NULL, "00126300", 0x69694, "b", "s"};
    char text[TEXT];
    begin();
    hf_saves_slots(&p, text, sizeof text);
    CHECK(field_int(text, "code") == HF_SAVES_E_ARG, "no sdmc: %s", text);
    p.sdmc = "x";
    p.title = "126300";
    hf_saves_bring(&p, 1, 0, text, sizeof text);
    CHECK(field_int(text, "code") == HF_SAVES_E_ARG, "bad title: %s", text);
    end("a place missing or wrong is refused before anything is read");
}

int main(int argc, char **argv) {
    if (argc < 3) {
        printf("usage: hf_saves_test <fixtures> <scratch>\n");
        return 99;
    }
    fixtures = argv[1];
    scratch = argv[2];
    make_dirs(scratch);
    load_expected();
    test_the_move_is_the_pc_s_byte_for_byte();
    test_the_move_is_never_made_twice_or_over_a_played_save();
    test_a_move_with_nothing_to_move();
    test_a_move_cut_while_making_the_own_save_is_cleared();
    test_bring_and_take_are_the_pc_s_byte_for_byte();
    test_the_slots_say_both_sides();
    test_nothing_without_places();
    printf("%d failed\n", failures);
    return failures;
}
