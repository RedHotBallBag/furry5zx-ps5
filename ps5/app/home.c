/*
 * The front end: the boot screen, your own games, the online library and its downloads.
 *
 * Copyright (C) 2026 RedHotBallBag
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "app_int.h"

#include <ctype.h>
#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define ROWS 14
#define ROW_H 54.0f
#define LIST_Y 226.0f
#define TYPE_COLS 10

static char const *const sort_names[DB_SORTS] = {"Name", "Rating", "Newest"};
static char const *const filter_names[FILTER_COUNT] = {"All games", "Favourites", "Recently played"};
static char const type_keys[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
#define TYPE_COUNT ((int)sizeof(type_keys) - 1 + 4) /* then space, delete, clear, done */

static int
clampi(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

/* ------------------------------------------------------------ favourites */

static void
favourite_key(uint32_t id, char const *name, char *out, size_t cap)
{
    if (id)
        snprintf(out, cap, "db:%u", id);
    else
        snprintf(out, cap, "file:%s", name);
}

static int
favourite_find(struct app const *a, char const *key)
{
    for (int i = 0; i < a->favourite_count; i++)
        if (!strcmp(a->favourites[i], key))
            return i;
    return -1;
}

static bool
is_favourite(struct app const *a, uint32_t id, char const *name)
{
    char key[270];
    favourite_key(id, name, key, sizeof(key));
    return favourite_find(a, key) >= 0;
}

static void
favourites_load(struct app *a)
{
    char path[320], line[270];
    snprintf(path, sizeof(path), "%s/config/favourites.txt", a->env.data_dir);
    FILE *f = fopen(path, "r");
    a->favourite_count = 0;
    if (!f)
        return;
    while (a->favourite_count < MAX_FAVOURITES && fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0])
            snprintf(a->favourites[a->favourite_count++], sizeof(a->favourites[0]), "%s", line);
    }
    fclose(f);
}

static void
favourite_toggle(struct app *a, uint32_t id, char const *name)
{
    char key[270], path[320], tmp[330];
    favourite_key(id, name, key, sizeof(key));
    int at = favourite_find(a, key);
    if (at >= 0)
        memcpy(a->favourites[at], a->favourites[--a->favourite_count], sizeof(a->favourites[0]));
    else if (a->favourite_count < MAX_FAVOURITES)
        snprintf(a->favourites[a->favourite_count++], sizeof(a->favourites[0]), "%s", key);
    app_toast(a, at >= 0 ? "Removed from favourites" : "Added to favourites");
    snprintf(path, sizeof(path), "%s/config/favourites.txt", a->env.data_dir);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (!f)
        return;
    for (int i = 0; i < a->favourite_count; i++)
        fprintf(f, "%s\n", a->favourites[i]);
    fclose(f);
    rename(tmp, path);
}

/* ------------------------------------------------------- recently played */

static int
recent_find(struct app const *a, char const *key)
{
    for (int i = 0; i < a->recent_count; i++)
        if (!strcmp(a->recent[i], key))
            return i;
    return -1;
}

static void
recent_load(struct app *a)
{
    char path[320], line[270];
    snprintf(path, sizeof(path), "%s/config/recent.txt", a->env.data_dir);
    FILE *f = fopen(path, "r");
    a->recent_count = 0;
    if (!f)
        return;
    while (a->recent_count < MAX_RECENT && fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0])
            snprintf(a->recent[a->recent_count++], sizeof(a->recent[0]), "%s", line);
    }
    fclose(f);
}

/* Puts a title at the front of the list. */
static void
recent_add(struct app *a, uint32_t id, char const *name)
{
    char key[270], path[320], tmp[330];
    favourite_key(id, name, key, sizeof(key));
    int at = recent_find(a, key);
    if (at < 0)
        at = a->recent_count < MAX_RECENT ? a->recent_count++ : MAX_RECENT - 1;
    memmove(a->recent[1], a->recent[0], (size_t)at * sizeof(a->recent[0]));
    snprintf(a->recent[0], sizeof(a->recent[0]), "%s", key);
    snprintf(path, sizeof(path), "%s/config/recent.txt", a->env.data_dir);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (!f)
        return;
    for (int i = 0; i < a->recent_count; i++)
        fprintf(f, "%s\n", a->recent[i]);
    fclose(f);
    rename(tmp, path);
}

/* -------------------------------------------------------------- my games */

static bool
loadable(char const *name)
{
    static char const *const ext[] = {".tap", ".tzx", ".pzx", ".csw", ".z80", ".sna", ".szx", ".dsk", ".zip", ".gz",
                                      ".scr", ".rom"};
    char const *dot = strrchr(name, '.');
    if (!dot || name[0] == '.')
        return false;
    for (size_t i = 0; i < sizeof(ext) / sizeof(ext[0]); i++) {
        char const *x = ext[i], *y = dot;
        while (*x && tolower((unsigned char)*y) == *x)
            x++, y++;
        if (!*x && !*y)
            return true;
    }
    return false;
}

/* The two built-in rows first, then favourites, then by title. */
static int
mine_order(void const *x, void const *y)
{
    struct mine const *a = x, *b = y;
    int fa = a->kind <= MINE_WELCOME, fb = b->kind <= MINE_WELCOME;
    if (fa || fb)
        return fa && fb ? (int)a->kind - (int)b->kind : fb - fa;
    if (a->favourite != b->favourite)
        return b->favourite - a->favourite;
    char const *s = a->title, *t = b->title;
    while (*s && tolower((unsigned char)*s) == tolower((unsigned char)*t))
        s++, t++;
    return tolower((unsigned char)*s) - tolower((unsigned char)*t);
}

static struct mine *
mine_add(struct app *a, enum mine_kind kind, char const *name, char const *title)
{
    if (a->mine_count >= MAX_MINE)
        return NULL;
    struct mine *m = &a->mine[a->mine_count++];
    memset(m, 0, sizeof(*m));
    m->kind = (uint8_t)kind;
    snprintf(m->name, sizeof(m->name), "%s", name);
    snprintf(m->title, sizeof(m->title), "%s", title);
    return m;
}

/* Downloads are named "Title [id mMODEL].ext". */
static void
scan_folder(struct app *a, char const *dir, enum mine_kind kind, int usb)
{
    DIR *d = opendir(dir);
    if (!d)
        return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!loadable(e->d_name))
            continue;
        if (kind == MINE_USB) { /* once copied to the console it is shown from there */
            char mine_path[700];
            struct stat st;
            snprintf(mine_path, sizeof(mine_path), "%s/roms/%s", a->env.data_dir, e->d_name);
            if (!stat(mine_path, &st))
                continue;
        }
        struct mine *m = mine_add(a, kind, e->d_name, e->d_name);
        if (!m)
            break;
        if (kind == MINE_DOWNLOAD) {
            char *tag = NULL;
            for (char *p = m->title; (p = strstr(p, " [")); p++)
                tag = p;
            unsigned id = 0, model = 0;
            if (tag && sscanf(tag, " [%u m%u]", &id, &model) == 2) {
                m->id = id;
                m->model = (uint16_t)model;
                *tag = 0;
                int i = a->db ? db_find(a->db, id) : -1;
                if (i >= 0)
                    snprintf(m->title, sizeof(m->title), "%s", db_get(a->db, i)->title);
            }
        }
        m->usb = (uint8_t)usb;
        m->favourite = is_favourite(a, m->id, m->name);
        if (kind == MINE_FILE || kind == MINE_USB) { /* the list shows names without ".tzx" and ".zip" */
            for (int pass = 0; pass < 2; pass++) {
                char *dot = strrchr(m->title, '.');
                if (dot && dot != m->title && strlen(dot) <= 5 && !strchr(dot, ' '))
                    *dot = 0;
            }
        }
        if ((kind == MINE_FILE || kind == MINE_USB) && a->db) {
            int i = db_match(a->db, m->name);
            if (i >= 0)
                m->match = db_get(a->db, i)->number;
        }
    }
    closedir(d);
}

static void
usb_folder(int port, char *out, size_t cap)
{
    snprintf(out, cap, "%s%d/Furry5ZX", F5_USB_ROOT, port);
}

/* One bit for each stick that has our folder on it. */
static unsigned
usb_present(void)
{
    unsigned mask = 0;
    for (int i = 0; i < USB_PORTS; i++) {
        char dir[320];
        usb_folder(i, dir, sizeof(dir));
        DIR *d = opendir(dir);
        if (d) {
            mask |= 1u << i;
            closedir(d);
        }
    }
    return mask;
}

/* Where a title stands in the filtered shelf: -1 leaves it off. */
static int
filter_place(struct app const *a, struct mine const *m)
{
    char key[270];
    if (a->set.filter == FILTER_ALL)
        return 0;
    if (m->kind <= MINE_WELCOME)
        return -1;
    if (a->set.filter == FILTER_FAVOURITES)
        return m->favourite ? 0 : -1;
    favourite_key(m->id, m->name, key, sizeof(key));
    return recent_find(a, key);
}

static void
scan_mine(struct app *a)
{
    char keep[256] = "";
    if (a->mine_row < a->mine_count)
        snprintf(keep, sizeof(keep), "%s", a->mine[a->mine_row].name);
    a->mine_count = 0;
    mine_add(a, MINE_BASIC, "basic", "Spectrum BASIC");
    mine_add(a, MINE_WELCOME, "welcome.tap", "Furry5ZX welcome program");
    char dir[320];
    snprintf(dir, sizeof(dir), "%s/roms", a->env.data_dir);
    scan_folder(a, dir, MINE_FILE, 0);
    snprintf(dir, sizeof(dir), "%s/downloads", a->env.data_dir);
    scan_folder(a, dir, MINE_DOWNLOAD, 0);
    a->usb_seen = usb_present();
    for (int i = 0; i < USB_PORTS; i++)
        if (a->usb_seen & (1u << i)) {
            usb_folder(i, dir, sizeof(dir));
            scan_folder(a, dir, MINE_USB, i);
        }
    qsort(a->mine, (size_t)a->mine_count, sizeof(a->mine[0]), mine_order);
    int found = a->mine_count - 2;
    if (a->set.filter != FILTER_ALL) {
        int kept = 0;
        for (int i = 0; i < a->mine_count; i++)
            if (filter_place(a, &a->mine[i]) >= 0)
                a->mine[kept++] = a->mine[i];
        a->mine_count = kept;
    }
    if (a->set.filter == FILTER_RECENT) /* newest first */
        for (int i = 1; i < a->mine_count; i++)
            for (int j = i; j > 0 && filter_place(a, &a->mine[j]) < filter_place(a, &a->mine[j - 1]); j--) {
                struct mine t = a->mine[j];
                a->mine[j] = a->mine[j - 1];
                a->mine[j - 1] = t;
            }
    a->mine_row = clampi(a->mine_row, 0, a->mine_count ? a->mine_count - 1 : 0);
    for (int i = 0; i < a->mine_count; i++)
        if (!strcmp(a->mine[i].name, keep))
            a->mine_row = i;
    a->mine_top = clampi(a->mine_top, 0, a->mine_row);
    a->env.log("my games: %d files, sticks %02x, showing %d", found, a->usb_seen, a->mine_count);
}

/* --------------------------------------------------------------- library */

static void
search(struct app *a)
{
    if (!a->db || !a->results)
        return;
    a->result_count = db_search(a->db, &a->query, a->results);
    a->lib_row = a->lib_top = 0;
}

void
home_init(struct app *a)
{
    favourites_load(a);
    recent_load(a);
    a->query.sort = (enum db_sort)a->set.sort;
    a->tab = a->set.tab ? TAB_LIBRARY : TAB_MINE;
    a->screen_image = -1;
    a->welcome_image = a->basic_image = -1;
}

void
home_welcome(struct app *a, bool startup)
{
    char path[600];
    snprintf(path, sizeof(path), "%s/demo/welcome.tap", a->env.asset_dir);
    int chosen = a->set.model;
    if (startup) /* a 48K program: at start-up it gets a 48K, whatever machine is chosen */
        a->set.model = 0;
    app_play(a, path, "Furry5ZX welcome program", 48, 0);
    a->set.model = chosen;
    emu_classic_loading(false); /* no waiting for this one's tape */
}

void
home_ready(struct app *a)
{
    if (a->db) {
        a->results = malloc((size_t)db_count(a->db) * sizeof(int));
        search(a);
        a->env.log("database: %d titles, %d to download", db_count(a->db), db_playable(a->db));
    } else {
        a->env.log("database: could not be loaded");
    }
}

void
home_open(struct app *a)
{
    a->popup = POP_NONE;
    a->at_welcome = false;
    scan_mine(a);
    app_go(a, SC_HOME);
}

/* The title shown in the side panel: its database number, or 0. */
static uint32_t
in_view(struct app const *a)
{
    if (a->tab == TAB_MINE)
        return a->mine_row < a->mine_count
                   ? (a->mine[a->mine_row].id ? a->mine[a->mine_row].id : a->mine[a->mine_row].match)
                   : 0;
    if (!a->db || a->lib_row >= a->result_count)
        return 0;
    return db_get(a->db, a->results[a->lib_row])->number;
}

static void
download_path(struct app *a, struct db_entry const *e, char const *server, char *out, size_t cap)
{
    char safe[120];
    size_t n = 0;
    for (char const *p = e->title; *p && n + 1 < sizeof(safe); p++) {
        unsigned char c = (unsigned char)*p;
        safe[n++] = (c < 32 || strchr("/\\:*?\"<>|[]", c)) ? '-' : (char)c;
    }
    safe[n] = 0;
    /* keep ".tap.zip" and the like, so the loader and the list know what it is */
    char const *base = strrchr(server, '/');
    char const *ext = base ? strrchr(base, '.') : NULL;
    if (ext && ext - base > 4) {
        char const *inner = ext - 4;
        if (*inner == '.')
            ext = inner;
    }
    snprintf(out, cap, "%s/downloads/%s [%u m%u]%s", a->env.data_dir, safe, e->number, e->model, ext ? ext : ".zip");
}

static void
choose_library(struct app *a)
{
    if (!a->db || a->lib_row >= a->result_count)
        return;
    int index = a->results[a->lib_row];
    struct db_entry const *e = db_get(a->db, index);
    char server[600];
    if (e->state == DB_DENIED) {
        app_toast(a, "Not available: the owner does not allow downloads");
        return;
    }
    if (!db_download(a->db, index, server, sizeof(server))) {
        app_toast(a, "No file that Furry5ZX can run is held for this title");
        return;
    }
    download_path(a, e, server, a->want_file, sizeof(a->want_file));
    snprintf(a->want_title, sizeof(a->want_title), "%s", e->title);
    a->want_id = e->number;
    a->want_model = e->model;
    struct stat st;
    if (!stat(a->want_file, &st) && st.st_size > 0) {
        recent_add(a, a->want_id, "");
        app_play(a, a->want_file, a->want_title, a->want_model, a->want_id);
        return;
    }
    fetch_game_clear();
    fetch_request_game(e->number, server, a->want_file);
    a->popup = POP_DOWNLOAD;
}

static void
choose_mine(struct app *a)
{
    if (a->mine_row >= a->mine_count)
        return;
    struct mine const *m = &a->mine[a->mine_row];
    char path[600], dir[320];
    if (m->kind > MINE_WELCOME)
        recent_add(a, m->id, m->name);
    switch (m->kind) {
    case MINE_BASIC:
        emu_reset(a->set.model ? a->set.model : 48);
        a->loaded[0] = 0;
        play_set_game(a, "basic", 0);
        app_go(a, SC_PLAY);
        return;
    case MINE_WELCOME: home_welcome(a, false); return;
    case MINE_FILE: snprintf(path, sizeof(path), "%s/roms/%s", a->env.data_dir, m->name); break;
    case MINE_USB:
        usb_folder(m->usb, dir, sizeof(dir));
        snprintf(path, sizeof(path), "%s/%s", dir, m->name);
        break;
    default: snprintf(path, sizeof(path), "%s/downloads/%s", a->env.data_dir, m->name); break;
    }
    app_play(a, path, m->title, m->model, m->id);
}

/* Only games we fetched can be deleted here: they can be fetched again. Your own files are left. */
static void
ask_delete(struct app *a)
{
    if (a->mine_row >= a->mine_count)
        return;
    struct mine const *m = &a->mine[a->mine_row];
    if (m->kind != MINE_DOWNLOAD) {
        app_toast(a, "Only downloaded games can be deleted here");
        return;
    }
    snprintf(a->doomed, sizeof(a->doomed), "%s", m->name);
    a->popup = POP_DELETE;
}

static void
delete_download(struct app *a)
{
    char path[600];
    snprintf(path, sizeof(path), "%s/downloads/%s", a->env.data_dir, a->doomed);
    bool gone = !remove(path);
    a->env.log("delete %s -> %d", path, gone);
    app_toast(a, gone ? "Deleted. Saved states are kept." : "The game could not be deleted");
    scan_mine(a); /* the row keeps its number, so the next tape takes its place */
}

static void
switch_tab(struct app *a, enum tab t);

void
home_import(struct app *a)
{
    char games[320];
    home_open(a);
    a->tab = TAB_MINE;
    a->set.tab = 0;
    snprintf(games, sizeof(games), "%s/roms", a->env.data_dir);
    a->imported = false;
    import_start(F5_USB_ROOT, games, a->env.log, a->env.threaded);
    a->popup = POP_IMPORT;
}

static void
switch_tab(struct app *a, enum tab t)
{
    a->tab = t;
    a->set.tab = t == TAB_LIBRARY;
    app_settings_save(a);
    if (t == TAB_MINE)
        scan_mine(a);
}

static void
type_text(struct app *a, char c)
{
    size_t n = strlen(a->query.text);
    if (c == '\b') {
        if (!n)
            return;
        a->query.text[n - 1] = 0;
    } else {
        if (n >= 40 || (c == ' ' && !n))
            return;
        a->query.text[n] = c;
        a->query.text[n + 1] = 0;
    }
    search(a);
}

static void
popup_input(struct app *a, struct nav const *n)
{
    if (a->popup == POP_DOWNLOAD) {
        if (n->back) {
            net_abort();
            a->want_id = 0;
            a->popup = POP_NONE;
        }
        return;
    }
    if (a->popup == POP_IMPORT) {
        struct import_status s;
        import_status(&s);
        if (!s.done) {
            if (n->back)
                import_cancel();
        } else if (n->ok || n->back || n->erase) {
            import_end();
            a->popup = POP_NONE;
        }
        return;
    }
    if (a->popup == POP_DELETE) {
        if (n->ok) {
            a->popup = POP_NONE;
            delete_download(a);
        } else if (n->back || n->erase || n->search) {
            a->popup = POP_NONE;
        }
        return;
    }
    if (a->popup == POP_GENRE) {
        int count = db_category_count(a->db);
        if (n->up) a->pop_row = (a->pop_row + count - 1) % count;
        if (n->down) a->pop_row = (a->pop_row + 1) % count;
        if (n->ok) {
            a->query.category = a->pop_row;
            search(a);
        }
        if (n->ok || n->back || n->genre)
            a->popup = POP_NONE;
        return;
    }
    /* the on-screen keyboard; a real keyboard types straight through it */
    if (n->left) a->pop_row = (a->pop_row + TYPE_COUNT - 1) % TYPE_COUNT;
    if (n->right) a->pop_row = (a->pop_row + 1) % TYPE_COUNT;
    if (n->up) a->pop_row = a->pop_row >= TYPE_COLS ? a->pop_row - TYPE_COLS : a->pop_row;
    if (n->down) a->pop_row = clampi(a->pop_row + TYPE_COLS, 0, TYPE_COUNT - 1);
    for (int i = 0; i < n->typed_count; i++)
        type_text(a, n->typed[i]);
    if (n->erase || n->favourite)
        type_text(a, '\b');
    if (n->ok) {
        int letters = (int)sizeof(type_keys) - 1, k = a->pop_row - letters;
        if (k < 0)
            type_text(a, type_keys[a->pop_row]);
        else if (k == 0)
            type_text(a, ' ');
        else if (k == 1)
            type_text(a, '\b');
        else if (k == 2) {
            a->query.text[0] = 0;
            search(a);
        } else
            a->popup = POP_NONE;
    }
    if (n->back || n->search)
        a->popup = POP_NONE;
}

void
home_input(struct app *a, struct nav const *n)
{
    if (a->popup != POP_NONE) {
        popup_input(a, n);
        return;
    }
    if (n->menu) {
        app_open_menu(a);
        return;
    }
    if (n->tab || (n->tab_prev && a->tab == TAB_LIBRARY) || (n->tab_next && a->tab == TAB_MINE)) {
        switch_tab(a, a->tab == TAB_MINE ? TAB_LIBRARY : TAB_MINE);
        return;
    }
    bool mine = a->tab == TAB_MINE;
    if (mine && (n->import || n->tab_prev)) { /* F10 or L1 */
        home_import(a);
        return;
    }
    if (mine && n->genre) { /* F2 or L3: which games are shown */
        a->set.filter = (a->set.filter + 1) % FILTER_COUNT;
        app_settings_save(a);
        a->mine_row = a->mine_top = 0;
        a->mine_count = 0; /* nothing to hold on to: start at the front */
        scan_mine(a);
        return;
    }
    if (mine && (n->search || n->remove)) { /* Triangle or Delete */
        ask_delete(a);
        return;
    }
    if (mine && n->sort) { /* F3 or R3: tapes or list */
        a->set.view = !a->set.view;
        app_settings_save(a);
        return;
    }
    if (mine && !a->set.view) {
        flow_input(a, n);
        if (n->favourite && a->mine_row < a->mine_count && a->mine[a->mine_row].kind > MINE_WELCOME) {
            struct mine *m = &a->mine[a->mine_row];
            favourite_toggle(a, m->id, m->name);
            m->favourite = is_favourite(a, m->id, m->name);
            if (a->set.filter == FILTER_FAVOURITES)
                scan_mine(a);
        }
        if (n->extras)
            extras_open(a, in_view(a));
        else if (n->ok)
            choose_mine(a);
        return;
    }
    int *row = mine ? &a->mine_row : &a->lib_row, *top = mine ? &a->mine_top : &a->lib_top;
    int count = mine ? a->mine_count : a->result_count;
    if (count) {
        if (n->up) *row = (*row + count - 1) % count;
        if (n->down) *row = (*row + 1) % count;
        if (n->left || n->page_up) *row = clampi(*row - ROWS, 0, count - 1);
        if (n->right || n->page_down) *row = clampi(*row + ROWS, 0, count - 1);
    }
    *top = clampi(*top, *row - ROWS + 1, *row);
    if (*top < 0)
        *top = 0;
    if (n->favourite) {
        if (mine && a->mine_row < a->mine_count && a->mine[a->mine_row].kind > MINE_WELCOME) {
            struct mine *m = &a->mine[a->mine_row];
            favourite_toggle(a, m->id, m->name);
            m->favourite = is_favourite(a, m->id, m->name);
            if (a->set.filter == FILTER_FAVOURITES) {
                scan_mine(a);
                return;
            }
        } else if (!mine && in_view(a)) {
            favourite_toggle(a, in_view(a), "");
        }
    }
    if (n->extras) {
        extras_open(a, in_view(a));
        return;
    }
    if (mine) {
        if (n->ok)
            choose_mine(a);
        return;
    }
    if (!a->db)
        return;
    for (int i = 0; i < n->typed_count; i++)
        type_text(a, n->typed[i]);
    if (n->erase)
        type_text(a, '\b');
    if (n->search) {
        a->popup = POP_TYPE;
        a->pop_row = 0;
    }
    if (n->genre) {
        a->popup = POP_GENRE;
        a->pop_row = a->query.category;
    }
    if (n->sort) {
        a->query.sort = (enum db_sort)((a->query.sort + 1) % DB_SORTS);
        a->set.sort = a->query.sort;
        app_settings_save(a);
        search(a);
    }
    if (n->back) {
        if (a->query.text[0]) {
            a->query.text[0] = 0;
            search(a);
        } else {
            switch_tab(a, TAB_MINE);
        }
    }
    if (n->ok)
        choose_library(a);
}

/* Downloads that finish, and the picture of whatever has stayed in view for a moment. */
void
home_update(struct app *a)
{
    if (a->popup == POP_IMPORT) {
        struct import_status s;
        import_tick();
        import_status(&s);
        if (s.done && !a->imported) {
            a->imported = true;
            scan_mine(a); /* the new games are on the shelf behind the message */
        }
    }
    /* a stick put in or taken out while the shelf is up */
    if (a->tab == TAB_MINE && a->popup == POP_NONE && a->now - a->usb_look > 2.0) {
        a->usb_look = a->now;
        unsigned now_there = usb_present();
        if (now_there != a->usb_seen) {
            app_toast(a, now_there > a->usb_seen ? "USB games added" : "USB games removed");
            scan_mine(a);
        }
    }
    if (a->popup == POP_DOWNLOAD) {
        struct fetch_game g;
        fetch_game_status(&g);
        if (g.id == a->want_id && g.state == FETCH_DONE) {
            a->popup = POP_NONE;
            fetch_game_clear();
            recent_add(a, a->want_id, "");
            app_play(a, a->want_file, a->want_title, a->want_model, a->want_id);
        } else if (g.id == a->want_id && g.state == FETCH_FAILED) {
            char text[200];
            a->popup = POP_NONE;
            snprintf(text, sizeof(text), "Download failed: %.150s", g.error);
            fetch_game_clear();
            app_toast(a, text);
        } else if (g.state != FETCH_BUSY) {
            /* an abandoned download was still busy when this one was asked for: ask again */
            fetch_game_clear();
            char server[600];
            int i = a->db ? db_find(a->db, a->want_id) : -1;
            if (i >= 0 && db_download(a->db, i, server, sizeof(server)))
                fetch_request_game(a->want_id, server, a->want_file);
        }
    }
    uint32_t id = a->tab == TAB_MINE && !a->set.view ? 0 : in_view(a); /* the tapes show their own covers */
    if (id != a->view_id) {
        a->view_id = id;
        a->view_since = a->now;
        a->view_asked = false;
    }
    if (id && !a->view_asked && a->popup != POP_DOWNLOAD && a->now - a->view_since > 0.35) {
        char server[600];
        int i = a->db ? db_find(a->db, id) : -1;
        a->view_asked = true;
        if (i >= 0 && db_screen(a->db, i, server, sizeof(server)))
            fetch_request_screen(id, server);
    }
}

/* ---------------------------------------------------------------- drawing */

/* A 6912-byte Spectrum screen to pixels. */
void
home_screen_pixels(uint8_t const *scr, uint32_t *out)
{
    for (int y = 0; y < 192; y++) {
        int line = ((y & 0xc0) << 5) | ((y & 7) << 8) | ((y & 0x38) << 2);
        for (int x = 0; x < 256; x++) {
            uint8_t attr = scr[6144 + (y / 8) * 32 + x / 8];
            int on = (scr[line + x / 8] >> (7 - (x & 7))) & 1;
            int colour = on ? attr & 7 : (attr >> 3) & 7;
            int level = (attr & 0x40) ? 255 : 200;
            out[y * 256 + x] = VKR_RGB((colour & 2) ? level : 0, (colour & 4) ? level : 0, (colour & 1) ? level : 0);
        }
    }
}

static void
draw_preview(struct app *a, struct vkr *r, float x, float y)
{
    static uint32_t pixels[256 * 192];
    struct fetch_screen s;
    fetch_screen_status(&s);
    if (s.state == FETCH_DONE && s.id != a->screen_image_id) {
        home_screen_pixels(s.data, pixels);
        if (a->screen_image < 0)
            a->screen_image = vkr_image_create(r, 256, 192, pixels);
        else
            vkr_image_update(r, a->screen_image, pixels);
        a->screen_image_id = s.id;
    }
    float const w = 576.0f, h = 432.0f;
    vkr_rect(r, x - 6, y - 6, w + 12, h + 12, VKR_RGB(0, 0, 0));
    if (a->view_id && a->screen_image >= 0 && a->screen_image_id == a->view_id) {
        vkr_image_pixels(r, a->screen_image, x, y, w, h, 0.0f);
        return;
    }
    vkr_rect_grad(r, x, y, w, h, VKR_RGB(26, 28, 42), VKR_RGB(12, 12, 20));
    ui_stripes(r, x + 190, y + 130, 38, 130);
    char const *text = !a->view_id                                          ? ""
                       : s.id == a->view_id && s.state == FETCH_FAILED      ? "Picture not available"
                       : a->view_asked && s.id != a->view_id                ? "No picture held"
                                                                            : "Fetching the loading screen...";
    ui_text_centre(r, VKR_SANS, 24, x + w * 0.5f, y + 330, DIM, text);
}

static void
draw_details(struct app *a, struct vkr *r)
{
    float const x = 1266.0f, w = 576.0f;
    char line[400], authors[220], title[220];
    vkr_rrect(r, 1242, 150, 624, 866, 18, PANEL);
    draw_preview(a, r, x, 176);
    struct mine const *m = a->tab == TAB_MINE && a->mine_row < a->mine_count ? &a->mine[a->mine_row] : NULL;
    int index = a->db && a->view_id ? db_find(a->db, a->view_id) : -1;
    float y = 634.0f;
    if (index < 0) {
        if (!m)
            return;
        y = ui_wrap(r, VKR_SANS_BOLD, 36, x, y, w, 2, WHITE, m->title) + 8;
        char const *about = m->kind == MINE_BASIC   ? "Start the machine at its BASIC prompt and type."
                            : m->kind == MINE_WELCOME ? "A small program of our own: colour, sound and your keys."
                                                      : "Your own file. Choose it to load it.";
        ui_wrap(r, VKR_SANS, 26, x, y, w, 3, DIM, about);
        return;
    }
    struct db_entry const *e = db_get(a->db, index);
    snprintf(title, sizeof(title), "%s", e->title);
    y = ui_wrap(r, VKR_SANS_BOLD, 36, x, y, w, 2, WHITE, title) + 6;
    if (e->year)
        snprintf(line, sizeof(line), "%u  %s", e->year, e->publisher);
    else
        snprintf(line, sizeof(line), "%s", e->publisher);
    y = ui_wrap(r, VKR_SANS, 26, x, y, w, 1, WHITE, line) + 4;
    db_authors(a->db, index, authors, sizeof(authors));
    if (authors[0])
        y = ui_wrap(r, VKR_SANS, 23, x, y, w, 2, DIM, authors) + 4;
    y = ui_wrap(r, VKR_SANS, 23, x, y, w, 1, DIM, e->genre) + 2;
    y = ui_wrap(r, VKR_SANS, 23, x, y, w, 1, DIM, e->machine) + 2;
    if (e->score > 0.0f) {
        snprintf(line, sizeof(line), "Rated %.1f out of 10", e->score);
        vkr_text(r, VKR_SANS, 23, x, y, DIM, line);
    }
    struct stat st;
    char server[600], path[700];
    bool held = m && m->kind == MINE_DOWNLOAD;
    if (!held && db_download(a->db, index, server, sizeof(server))) {
        download_path(a, e, server, path, sizeof(path));
        held = !stat(path, &st);
    }
    char const *state = held                      ? "Downloaded: ready to play"
                        : e->state == DB_PLAYABLE ? "Enter or Cross downloads and plays it"
                        : e->state == DB_DENIED   ? "Not available for download"
                                                  : "No file we can run";
    vkr_text(r, VKR_SANS_BOLD, 24, x, 968, held ? GOOD : e->state == DB_PLAYABLE ? ACCENT : BAD, state);
}

static void
draw_list(struct app *a, struct vkr *r)
{
    bool mine = a->tab == TAB_MINE;
    int count = mine ? a->mine_count : a->result_count, row = mine ? a->mine_row : a->lib_row,
        top = mine ? a->mine_top : a->lib_top;
    char name[260], side[40];
    vkr_rrect(r, 54, 150, 1164, 866, 18, PANEL);
    if (mine) {
        if (a->set.filter == FILTER_ALL)
            snprintf(name, sizeof(name), "%s: %d of your own, USB and downloaded files", filter_names[a->set.filter],
                     a->mine_count - 2);
        else
            snprintf(name, sizeof(name), "%s: %d", filter_names[a->set.filter], a->mine_count);
        vkr_text(r, VKR_SANS, 25, 90, 172, DIM, name);
        ui_text_right(r, VKR_SANS, 22, 1186, 175, WHITE, "L1 / F10: import from USB");
    } else {
        vkr_rrect(r, 82, 164, 640, 46, 10, VKR_RGB(8, 9, 14));
        if (a->query.text[0]) {
            snprintf(name, sizeof(name), "%s%s", a->query.text, ((int)(a->now * 2) & 1) ? "_" : "");
            vkr_text(r, VKR_SANS_BOLD, 27, 100, 171, WHITE, name);
        } else {
            vkr_text(r, VKR_SANS, 25, 100, 172, FAINT, "Type to search, or press Triangle");
        }
        snprintf(name, sizeof(name), "%s   by %s   %d", db_category_name(a->db, a->query.category),
                 sort_names[a->query.sort], a->result_count);
        ui_text_right(r, VKR_SANS, 24, 1186, 173, DIM, name);
    }
    if (!count)
        vkr_text(r, VKR_SANS, 28, 96, 250, DIM,
                 !mine                                ? "Nothing matches. Backspace to change the search."
                 : a->set.filter == FILTER_FAVOURITES ? "No favourites yet. F4 or Square marks one."
                                                      : "Nothing played yet.");
    for (int k = 0; k < ROWS && top + k < count; k++) {
        int i = top + k;
        float y = LIST_Y + (float)k * ROW_H;
        bool on = i == row;
        if (on)
            vkr_rrect(r, 72, y - 6, 1128, 50, 10, ACCENT);
        uint32_t c = on ? INK_DARK : WHITE, dim = on ? INK_DARK : DIM;
        char const *title;
        bool favourite, faded = false;
        side[0] = 0;
        if (mine) {
            struct mine const *m = &a->mine[i];
            title = m->title;
            favourite = m->favourite;
            snprintf(side, sizeof(side), "%s", m->kind == MINE_BASIC || m->kind == MINE_WELCOME ? "built in"
                                               : m->kind == MINE_DOWNLOAD ? "downloaded"
                                               : m->kind == MINE_USB      ? "USB"
                                                                          : "your file");
        } else {
            struct db_entry const *e = db_get(a->db, a->results[i]);
            title = e->title;
            favourite = is_favourite(a, e->number, "");
            faded = e->state != DB_PLAYABLE;
            if (e->year)
                snprintf(side, sizeof(side), "%u", e->year);
        }
        if (favourite)
            ui_star(r, 102, y + 19, 13, on ? INK_DARK : ACCENT);
        ui_fit(r, on ? VKR_SANS_BOLD : VKR_SANS, 28, 880, title, name, sizeof(name));
        vkr_text(r, on ? VKR_SANS_BOLD : VKR_SANS, 28, 128, y + 2, faded && !on ? FAINT : c, name);
        ui_text_right(r, VKR_SANS, 24, 1176, y + 5, dim, side);
    }
}

static void
draw_popup(struct app *a, struct vkr *r)
{
    char line[300];
    vkr_rect(r, 0, 0, VKR_W, VKR_H, VKR_RGBA(2, 2, 8, 190));
    if (a->popup == POP_DOWNLOAD) {
        struct fetch_game g;
        fetch_game_status(&g);
        vkr_rrect(r, 560, 390, 800, 300, 22, PANEL_SOLID);
        ui_stripes(r, 1180, 390, 26, 70);
        vkr_text(r, VKR_SANS_BOLD, 36, 600, 418, WHITE, "Downloading");
        ui_wrap(r, VKR_SANS, 30, 600, 484, 720, 2, WHITE, a->want_title);
        snprintf(line, sizeof(line), "%zu KB from spectrumcomputing.co.uk", g.received / 1024);
        vkr_text(r, VKR_SANS, 25, 600, 574, DIM, line);
        float t = (float)(a->now - (double)(long long)a->now);
        vkr_rrect(r, 600, 616, 720, 12, 6, VKR_RGB(40, 42, 56));
        vkr_rrect(r, 600 + t * 560.0f, 616, 160, 12, 6, ACCENT);
        vkr_text(r, VKR_SANS, 22, 600, 646, DIM, "Esc or Circle: cancel");
        return;
    }
    if (a->popup == POP_IMPORT) {
        struct import_status s;
        import_status(&s);
        vkr_rrect(r, 510, 340, 900, 400, 22, PANEL_SOLID);
        ui_stripes(r, 1230, 340, 26, 70);
        vkr_text(r, VKR_SANS_BOLD, 36, 550, 368, WHITE, "Import games from USB");
        if (!s.done) {
            if (s.copied + s.had + s.failed)
                snprintf(line, sizeof(line), "Copying %d of %d", s.copied + s.had + s.failed + 1, s.found);
            else
                snprintf(line, sizeof(line), "Looking through your drive... %d games found", s.found);
            vkr_text(r, VKR_SANS_BOLD, 30, 550, 460, ACCENT, line);
            float t = (float)(a->now - (double)(long long)a->now);
            vkr_rrect(r, 550, 540, 820, 12, 6, VKR_RGB(40, 42, 56));
            vkr_rrect(r, 550 + t * 660.0f, 540, 160, 12, 6, ACCENT);
            vkr_text(r, VKR_SANS, 22, 550, 692, DIM, "Esc or Circle: stop");
            return;
        }
        char const *head = s.copied              ? "Done"
                           : !s.drives           ? "No USB drive found"
                           : !s.found            ? "No Spectrum games found on the drive"
                           : s.had == s.found    ? "You already have all of them"
                           : s.stopped           ? "Stopped"
                                                 : "Nothing could be copied";
        vkr_text(r, VKR_SANS_BOLD, 30, 550, 454, ACCENT, head);
        if (s.found) {
            snprintf(line, sizeof(line), "%d copied to My Games,  %d already there,  %d failed", s.copied, s.had, s.failed);
            vkr_text(r, VKR_SANS, 27, 550, 520, WHITE, line);
        }
        ui_wrap(r, VKR_SANS, 24, 550, 580, 820, 3, DIM,
                !s.drives ? "Plug the drive in and try again. FAT32 and exFAT drives are the ones to use."
                : !s.found
                    ? "TAP, TZX, PZX, CSW, Z80, SNA, SZX and DSK files are looked for, in any folder, zipped or not."
                    : "The copies stay on the console, so you can take the drive out.");
        vkr_text(r, VKR_SANS_BOLD, 25, 550, 686, WHITE, "Enter or Cross: close");
        return;
    }
    if (a->popup == POP_DELETE) {
        char const *title = a->doomed;
        for (int i = 0; i < a->mine_count; i++)
            if (a->mine[i].kind == MINE_DOWNLOAD && !strcmp(a->mine[i].name, a->doomed))
                title = a->mine[i].title;
        vkr_rrect(r, 560, 360, 800, 360, 22, PANEL_SOLID);
        ui_stripes(r, 1180, 360, 26, 70);
        vkr_text(r, VKR_SANS_BOLD, 36, 600, 388, WHITE, "Delete this game?");
        ui_wrap(r, VKR_SANS_BOLD, 30, 600, 462, 720, 2, ACCENT, title);
        ui_wrap(r, VKR_SANS, 25, 600, 560, 720, 2, DIM,
                "It leaves your shelf. Saved states are kept, and you can download it again from the Library.");
        vkr_text(r, VKR_SANS_BOLD, 25, 600, 662, WHITE, "Enter or Cross: delete     Esc or Circle: keep it");
        return;
    }
    if (a->popup == POP_GENRE) {
        int count = db_category_count(a->db);
        float h = 130.0f + (float)count * 58.0f, y0 = (VKR_H - h) * 0.5f;
        vkr_rrect(r, 660, y0, 600, h, 22, PANEL_SOLID);
        vkr_text(r, VKR_SANS_BOLD, 36, 700, y0 + 28, WHITE, "Genre");
        for (int i = 0; i < count; i++) {
            float y = y0 + 104.0f + (float)i * 58.0f;
            if (i == a->pop_row)
                vkr_rrect(r, 686, y - 8, 548, 52, 10, ACCENT);
            vkr_text(r, VKR_SANS, 29, 710, y, i == a->pop_row ? INK_DARK : WHITE, db_category_name(a->db, i));
        }
        return;
    }
    vkr_rrect(r, 460, 250, 1000, 580, 22, PANEL_SOLID);
    vkr_text(r, VKR_SANS_BOLD, 36, 500, 278, WHITE, "Search the library");
    vkr_rrect(r, 500, 342, 920, 62, 10, VKR_RGB(8, 9, 14));
    vkr_text(r, VKR_SANS_BOLD, 32, 520, 354, WHITE, a->query.text);
    snprintf(line, sizeof(line), "%d titles", a->result_count);
    ui_text_right(r, VKR_SANS, 24, 1420, 285, DIM, line);
    int letters = (int)sizeof(type_keys) - 1;
    static char const *const words[4] = {"Space", "Delete", "Clear", "Done"};
    for (int i = 0; i < TYPE_COUNT; i++) {
        float x = 500.0f + (float)(i % TYPE_COLS) * 92.0f, y = 432.0f + (float)(i / TYPE_COLS) * 74.0f, w = 82.0f;
        if (i >= letters) { /* the four words share the last row's room */
            x = 500.0f + (float)(i - letters) * 230.0f;
            y = 728.0f;
            w = 220.0f;
        }
        bool on = i == a->pop_row;
        vkr_rrect(r, x, y, w, 64, 10, on ? ACCENT : VKR_RGB(44, 47, 62));
        char key[2] = {i < letters ? type_keys[i] : 0, 0};
        ui_text_centre(r, VKR_SANS_BOLD, 28, x + w * 0.5f, y + 16, on ? INK_DARK : WHITE, i < letters ? key : words[i - letters]);
    }
    vkr_text(r, VKR_SANS, 22, 500, 802, DIM, "Cross: type     Square: delete     Circle: close");
}

void
home_draw(struct app *a, struct vkr *r, struct app_input const *in)
{
    vkr_rect_grad(r, 0, 0, VKR_W, VKR_H, VKR_RGB(14, 15, 26), VKR_RGB(4, 4, 9));
    ui_stripes(r, 1730, 0, 34, 112);
    vkr_text(r, VKR_SANS_BOLD, 52, 58, 40, WHITE, "Furry5ZX");
    static char const *const tabs[2] = {"My Games", "Library"};
    float x = 420.0f;
    for (int i = 0; i < 2; i++) {
        bool on = (int)a->tab == i;
        float w = vkr_text_width(r, VKR_SANS_BOLD, 32, tabs[i]) + 60.0f;
        vkr_rrect(r, x, 44, w, 62, 31, on ? ACCENT : VKR_RGB(34, 36, 50));
        vkr_text(r, VKR_SANS_BOLD, 32, x + 30, 55, on ? INK_DARK : DIM, tabs[i]);
        x += w + 18.0f;
    }
    ui_text_right(r, VKR_SANS, 23, 1690, 46, in->kbd.connected ? GOOD : FAINT,
                  in->kbd.connected ? "Keyboard connected" : "No keyboard");
    ui_text_right(r, VKR_SANS, 23, 1690, 78, in->connected ? GOOD : FAINT,
                  in->connected ? "Controller connected" : "No controller");
    if (a->tab == TAB_LIBRARY && !a->db) {
        vkr_rrect(r, 54, 150, 1812, 866, 18, PANEL);
        vkr_text(r, VKR_SANS, 30, 96, 200, BAD, "The games database could not be loaded.");
    } else if (a->tab == TAB_MINE && !a->set.view) {
        flow_draw(a, r);
        /* which games are on the shelf */
        float fx = VKR_W * 0.5f - 330.0f;
        for (int i = 0; i < FILTER_COUNT; i++) {
            bool on = i == a->set.filter;
            vkr_rrect(r, fx, 140, 204, 44, 22, on ? VKR_RGB(58, 62, 90) : VKR_RGBA(34, 36, 50, 140));
            ui_text_centre(r, on ? VKR_SANS_BOLD : VKR_SANS, 22, fx + 102, 149, on ? ACCENT : DIM, filter_names[i]);
            fx += 228.0f;
        }
        vkr_rrect(r, 1500, 140, 360, 44, 22, VKR_RGBA(34, 36, 50, 220));
        ui_text_centre(r, VKR_SANS, 22, 1680, 149, WHITE, "L1 / F10: import from USB");
        if (!a->mine_count)
            ui_text_centre(r, VKR_SANS, 32, VKR_W * 0.5f, 460, DIM,
                           a->set.filter == FILTER_FAVOURITES ? "No favourites yet. F4 or Square marks one."
                                                              : "Nothing played yet.");
    } else {
        draw_list(a, r);
        draw_details(a, r);
    }
    vkr_text(r, VKR_SANS, 22, 62, 1036, DIM,
             a->tab == TAB_MINE
                 ? "Enter / Cross: play   F2 / L3: show   F3 / R3: view   F4 / Square: favourite   Del / Triangle: delete   F5 / touchpad: extras   Tab / R1: library   F1 / Options: menu"
                 : "Enter / Cross: play     F2 / L3: genre     F3 / R3: sort     F4 / Square: favourite     F5 / touchpad: extras     Tab / L1: my games     F1 / Options: settings");
    if (a->popup != POP_NONE)
        draw_popup(a, r);
}

void
boot_draw(struct app *a, struct vkr *r)
{
    char line[120];
    vkr_rect(r, 0, 0, VKR_W, VKR_H, VKR_RGB(4, 4, 9));
    ui_stripes(r, 1500, 760, 80, 320);
    ui_text_centre(r, VKR_SANS_BOLD, 130, VKR_W * 0.5f, 300, WHITE, "Furry5ZX");
    ui_text_centre(r, VKR_SANS, 32, VKR_W * 0.5f, 468, DIM, "ZX Spectrum for PS5");
    int progress = a->db_done ? 100 : a->db_progress;
    float shown = (float)(a->now - a->boot_started) / 1.2f;
    if (shown * 100.0f < (float)progress)
        progress = (int)(shown * 100.0f);
    if (progress < 0)
        progress = 0;
    vkr_rrect(r, 560, 620, 800, 18, 9, VKR_RGB(32, 34, 48));
    if (progress > 2)
        vkr_rrect(r, 560, 620, 8.0f * (float)progress, 18, 9, ACCENT);
    if (a->db_done && a->db)
        snprintf(line, sizeof(line), "Games database: %d titles", db_count(a->db));
    else if (a->db_done)
        snprintf(line, sizeof(line), "The games database could not be loaded");
    else
        snprintf(line, sizeof(line), "Loading the games database... %d%%", progress);
    ui_text_centre(r, VKR_SANS, 28, VKR_W * 0.5f, 662, WHITE, line);
    snprintf(line, sizeof(line), "v%s beta, build %02d", F5_VERSION, F5_BUILD);
    ui_text_centre(r, VKR_MONO, 20, VKR_W * 0.5f, 990, FAINT, line);
    ui_text_centre(r, VKR_SANS, 20, VKR_W * 0.5f, 1022, FAINT,
                   "Emulator: Spectral by r-lyeh.  Database: ZXDB (Open Database License).  ROMs: Amstrad.");
}
