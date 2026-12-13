//ui.c
#include "ui.h"
#include "help.h"
#include "about.h"
#include "i18n.h"
#include "scene.h"

#include <gdk/gdkkeysyms.h>

#define DATA_DIR "/usr/share/helwan-words/data"
#define INSTALLED_ICON_PATH \
    "/usr/share/icons/hicolor/512x512/apps/helwan-words.png"
#define LOCAL_ICON_PATH "data/icons/helwan-words.png"
#define INSTALLED_LOGO_PATH "/usr/share/helwan-words/helwan-words-logo.png"
#define LOCAL_LOGO_PATH "data/icons/helwan-words-logo.png"
#define INSTALLED_CSS_PATH "/usr/share/helwan-words/helwan-words.css"
#define LOCAL_CSS_PATH "resources/helwan-words.css"

#define WIN_DELAY_MS 1800
#define FRESH_MS 480

typedef enum {
    EV_NEW_ROUND, EV_HIT, EV_MISS, EV_REPEAT, EV_WIN, EV_LOSE,
    EV_HINT, EV_BUY, EV_NO_POINTS, EV_REFRESH
} UiEvent;

typedef struct {
    GtkWidget *window;
    GtkWidget *lang_buttons[3];
    GtkWidget *scene;
    GtkWidget *tiles_box;
    GtkWidget *status_label;
    GtkWidget *keyboard;
    GtkWidget *title_label;

    GtkWidget *chip_caption[4];
    GtkWidget *chip_value[4];

    GtkWidget *hint_button;
    GtkWidget *buy_button;
    GtkWidget *new_button;
    GtkWidget *next_button;
    GtkWidget *help_button;
    GtkWidget *about_button;

    GPtrArray *tiles;        /* GtkLabel* per character   */
    GArray *shown;           /* guint8: tile already shown */
    GHashTable *keys;        /* gunichar -> GtkButton*    */

    guint advance_id;
    guint fresh_id;

    guint saved_best_score;
    guint saved_best_streak;
    gboolean building;

    Game *game;
    GameLanguage language;
} AppUI;

static const gchar *english_letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
static const gchar *spanish_letters = "ABCDEFGHIJKLMNÑOPQRSTUVWXYZ";
static const gchar *arabic_letters =
    "ابتثجحخدذرزسشصضطظعغفقكلمنهوي";

static void refresh(AppUI *ui, UiEvent ev);
static void start_round(AppUI *ui);

/* ------------------------------------------------------------------ */
/* Resources                                                           */
/* ------------------------------------------------------------------ */

static const gchar *pick_path(const gchar *local, const gchar *installed)
{
    if (g_file_test(local, G_FILE_TEST_IS_REGULAR))
        return local;

    if (g_file_test(installed, G_FILE_TEST_IS_REGULAR))
        return installed;

    return NULL;
}

static void load_css(void)
{
    const gchar *path = pick_path(LOCAL_CSS_PATH, INSTALLED_CSS_PATH);

    if (!path) {
        g_warning("Could not find Helwan Words CSS file.");
        return;
    }

    GtkCssProvider *provider = gtk_css_provider_new();
    GError *error = NULL;

    gtk_css_provider_load_from_path(provider, path, &error);

    if (error) {
        g_warning("Could not load CSS: %s", error->message);
        g_error_free(error);
    } else if (gdk_screen_get_default()) {
        gtk_style_context_add_provider_for_screen(
            gdk_screen_get_default(),
            GTK_STYLE_PROVIDER(provider),
            GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    }

    g_object_unref(provider);
}

static gchar *get_word_file(GameLanguage language)
{
    const gchar *filename =
        language == GAME_LANG_AR ? "ar.txt" :
        language == GAME_LANG_ES ? "es.txt" : "en.txt";

    gchar *installed = g_build_filename(DATA_DIR, filename, NULL);
    gchar *local = g_build_filename("data", filename, NULL);

    /* Prefer the source tree when running from it. */
    if (g_file_test(local, G_FILE_TEST_IS_REGULAR)) {
        g_free(installed);
        return local;
    }

    g_free(local);
    return installed;
}

/* ------------------------------------------------------------------ */
/* Saved records                                                       */
/* ------------------------------------------------------------------ */

static gchar *stats_path(void)
{
    return g_build_filename(g_get_user_data_dir(), "helwan-words",
                            "stats.ini", NULL);
}

static void load_stats(AppUI *ui)
{
    gchar *path = stats_path();
    GKeyFile *kf = g_key_file_new();

    if (g_key_file_load_from_file(kf, path, G_KEY_FILE_NONE, NULL)) {
        ui->saved_best_score =
            g_key_file_get_integer(kf, "records", "best_score", NULL);
        ui->saved_best_streak =
            g_key_file_get_integer(kf, "records", "best_streak", NULL);
    }

    g_key_file_free(kf);
    g_free(path);
}

static void save_stats(AppUI *ui)
{
    gchar *path = stats_path();
    gchar *dir = g_path_get_dirname(path);
    GKeyFile *kf = g_key_file_new();

    g_key_file_set_integer(kf, "records", "best_score",
                           (gint)ui->saved_best_score);
    g_key_file_set_integer(kf, "records", "best_streak",
                           (gint)ui->saved_best_streak);

    g_mkdir_with_parents(dir, 0700);
    g_key_file_save_to_file(kf, path, NULL);

    g_key_file_free(kf);
    g_free(dir);
    g_free(path);
}

static void update_records(AppUI *ui)
{
    if (!ui->game)
        return;

    gboolean changed = FALSE;

    if (ui->game->best_score > ui->saved_best_score) {
        ui->saved_best_score = ui->game->best_score;
        changed = TRUE;
    }

    if (ui->game->best_streak > ui->saved_best_streak) {
        ui->saved_best_streak = ui->game->best_streak;
        changed = TRUE;
    }

    if (changed)
        save_stats(ui);
}

/* ------------------------------------------------------------------ */
/* Helpers                                                             */
/* ------------------------------------------------------------------ */

static const Strings *T(AppUI *ui)
{
    return strings_for(ui->language);
}

static void set_class(GtkWidget *w, const gchar *cls, gboolean on)
{
    GtkStyleContext *ctx = gtk_widget_get_style_context(w);

    if (on)
        gtk_style_context_add_class(ctx, cls);
    else
        gtk_style_context_remove_class(ctx, cls);
}

static void set_status(AppUI *ui, const gchar *text, const gchar *cls)
{
    static const gchar *all[] = {
        "status-info", "status-ok", "status-bad",
        "status-win", "status-lose"
    };

    for (guint i = 0; i < G_N_ELEMENTS(all); i++)
        set_class(ui->status_label, all[i], FALSE);

    set_class(ui->status_label, cls, TRUE);
    gtk_label_set_text(GTK_LABEL(ui->status_label), text);
}

static void cancel_timers(AppUI *ui)
{
    if (ui->advance_id) {
        g_source_remove(ui->advance_id);
        ui->advance_id = 0;
    }

    if (ui->fresh_id) {
        g_source_remove(ui->fresh_id);
        ui->fresh_id = 0;
    }
}

/* ------------------------------------------------------------------ */
/* Word tiles                                                          */
/* ------------------------------------------------------------------ */

static void build_tiles(AppUI *ui)
{
    GList *kids = gtk_container_get_children(GTK_CONTAINER(ui->tiles_box));

    for (GList *i = kids; i; i = i->next)
        gtk_widget_destroy(GTK_WIDGET(i->data));

    g_list_free(kids);
    g_ptr_array_set_size(ui->tiles, 0);
    g_array_set_size(ui->shown, 0);

    guint n = game_get_word_length(ui->game);

    set_class(ui->tiles_box, "small", n > 10);

    for (guint i = 0; i < n; i++) {
        GtkWidget *tile = gtk_label_new("");
        guint8 zero = 0;

        gtk_style_context_add_class(
            gtk_widget_get_style_context(tile), "tile");
        gtk_box_pack_start(GTK_BOX(ui->tiles_box), tile, FALSE, FALSE, 0);
        gtk_widget_show(tile);

        g_ptr_array_add(ui->tiles, tile);
        g_array_append_val(ui->shown, zero);
    }
}

static gboolean fresh_timeout(gpointer data)
{
    AppUI *ui = data;

    ui->fresh_id = 0;

    for (guint i = 0; i < ui->tiles->len; i++)
        set_class(g_ptr_array_index(ui->tiles, i), "fresh", FALSE);

    return G_SOURCE_REMOVE;
}

static void show_char(AppUI *ui, GtkWidget *tile, guint i)
{
    const gchar *c = game_get_char_at(ui->game, i);
    gchar *text = ui->language == GAME_LANG_AR ? g_strdup(c)
                                               : g_utf8_strup(c, -1);

    gtk_label_set_text(GTK_LABEL(tile), text);
    g_free(text);
}

static void update_tiles(AppUI *ui, gboolean animate)
{
    gboolean lost = game_get_state(ui->game) == GAME_LOST;
    gboolean won = game_get_state(ui->game) == GAME_WON;
    gboolean any_fresh = FALSE;

    for (guint i = 0; i < ui->tiles->len; i++) {
        GtkWidget *tile = g_ptr_array_index(ui->tiles, i);
        guint8 *shown = &g_array_index(ui->shown, guint8, i);
        gboolean revealed = game_is_revealed(ui->game, i);

        if (revealed && !*shown) {
            show_char(ui, tile, i);
            *shown = 1;
            set_class(tile, "filled", TRUE);

            if (animate) {
                set_class(tile, "fresh", TRUE);
                any_fresh = TRUE;
            }
        } else if (!revealed && lost && !*shown) {
            show_char(ui, tile, i);
            set_class(tile, "missed", TRUE);
            *shown = 1;
        }

        set_class(tile, "won", won);
    }

    if (any_fresh) {
        if (ui->fresh_id)
            g_source_remove(ui->fresh_id);

        ui->fresh_id = g_timeout_add(FRESH_MS, fresh_timeout, ui);
    }
}

/* ------------------------------------------------------------------ */
/* Keyboard                                                            */
/* ------------------------------------------------------------------ */

static void do_guess(AppUI *ui, gunichar key);

static void on_letter_clicked(GtkButton *button, gpointer data)
{
    AppUI *ui = data;

    do_guess(ui, GPOINTER_TO_UINT(
        g_object_get_data(G_OBJECT(button), "key")));
}

static void build_keyboard(AppUI *ui)
{
    GList *kids = gtk_container_get_children(GTK_CONTAINER(ui->keyboard));

    for (GList *i = kids; i; i = i->next)
        gtk_widget_destroy(GTK_WIDGET(i->data));

    g_list_free(kids);
    g_hash_table_remove_all(ui->keys);

    const gchar *letters =
        ui->language == GAME_LANG_AR ? arabic_letters :
        ui->language == GAME_LANG_ES ? spanish_letters :
                                       english_letters;

    gint cols = ui->language == GAME_LANG_AR ? 7 : 9;
    gint pos = 0;

    for (const gchar *p = letters; *p; p = g_utf8_next_char(p)) {
        gunichar ch = g_utf8_get_char(p);
        gchar label[8];

        label[g_unichar_to_utf8(ch, label)] = '\0';

        GtkWidget *button = gtk_button_new_with_label(label);
        gunichar key = game_canonical_char(ch);

        gtk_style_context_add_class(
            gtk_widget_get_style_context(button), "key");
        gtk_widget_set_can_focus(button, FALSE);
        g_object_set_data(G_OBJECT(button), "key", GUINT_TO_POINTER(key));

        g_signal_connect(button, "clicked",
                         G_CALLBACK(on_letter_clicked), ui);

        gtk_grid_attach(GTK_GRID(ui->keyboard), button,
                        pos % cols, pos / cols, 1, 1);
        gtk_widget_show(button);

        g_hash_table_insert(ui->keys, GUINT_TO_POINTER(key), button);
        pos++;
    }
}

static void reset_keyboard(AppUI *ui)
{
    GHashTableIter it;
    gpointer k, v;

    g_hash_table_iter_init(&it, ui->keys);

    while (g_hash_table_iter_next(&it, &k, &v)) {
        GtkWidget *b = v;

        set_class(b, "hit", FALSE);
        set_class(b, "miss", FALSE);
        set_class(b, "hinted", FALSE);
        gtk_widget_set_sensitive(b, TRUE);
    }
}

static void lock_keyboard(AppUI *ui)
{
    GHashTableIter it;
    gpointer k, v;

    g_hash_table_iter_init(&it, ui->keys);

    while (g_hash_table_iter_next(&it, &k, &v))
        gtk_widget_set_sensitive(GTK_WIDGET(v), FALSE);
}

/* ------------------------------------------------------------------ */
/* Refresh                                                             */
/* ------------------------------------------------------------------ */

static void set_chip(AppUI *ui, gint i, const gchar *caption, guint value)
{
    gchar *text = g_strdup_printf("%u", value);

    gtk_label_set_text(GTK_LABEL(ui->chip_caption[i]), caption);
    gtk_label_set_text(GTK_LABEL(ui->chip_value[i]), text);
    g_free(text);
}

static void apply_texts(AppUI *ui)
{
    const Strings *t = T(ui);
    gchar *s;

    gtk_label_set_text(GTK_LABEL(ui->title_label), t->title);
    gtk_window_set_title(GTK_WINDOW(ui->window), t->title);

    s = g_strdup_printf(t->hint_fmt, (guint)HINT_COST);
    gtk_button_set_label(GTK_BUTTON(ui->hint_button), s);
    g_free(s);

    s = g_strdup_printf(t->buy_fmt, (guint)BUY_ATTEMPT_COST);
    gtk_button_set_label(GTK_BUTTON(ui->buy_button), s);
    g_free(s);

    gtk_button_set_label(GTK_BUTTON(ui->new_button), t->new_game);
    gtk_button_set_label(GTK_BUTTON(ui->next_button), t->next_word);
    gtk_button_set_label(GTK_BUTTON(ui->help_button), t->help);
    gtk_button_set_label(GTK_BUTTON(ui->about_button), t->about);
}

static void refresh(AppUI *ui, UiEvent ev)
{
    if (!ui->game)
        return;

    const Strings *t = T(ui);
    Game *g = ui->game;
    GameState state = game_get_state(g);
    gchar *msg = NULL;

    update_records(ui);

    set_chip(ui, 0, t->score, game_get_score(g));
    set_chip(ui, 1, t->streak, game_get_streak(g));
    set_chip(ui, 2, t->best, ui->saved_best_score);
    set_chip(ui, 3, t->extra, game_get_extra_attempts(g));

    update_tiles(ui, ev != EV_NEW_ROUND);

    scene_set_progress(ui->scene, game_get_wrong_guesses(g),
                       game_get_max_guesses(g));

    gtk_widget_set_sensitive(
        ui->hint_button, game_can_hint(g));
    gtk_widget_set_sensitive(
        ui->buy_button,
        state == GAME_PLAYING && game_get_score(g) >= BUY_ATTEMPT_COST);
    gtk_widget_set_visible(ui->next_button, state == GAME_LOST);

    switch (ev) {
    case EV_NEW_ROUND:
    case EV_REFRESH:
        if (state == GAME_PLAYING)
            set_status(ui, t->ready, "status-info");
        break;
    case EV_HIT:
        set_status(ui, t->hit, "status-ok");
        break;
    case EV_MISS:
        set_status(ui, t->miss, "status-bad");
        break;
    case EV_REPEAT:
        set_status(ui, t->repeat, "status-info");
        break;
    case EV_HINT:
        set_status(ui, t->hint_used, "status-ok");
        break;
    case EV_BUY:
        set_status(ui, t->bought, "status-ok");
        break;
    case EV_NO_POINTS:
        set_status(ui, t->need_points, "status-bad");
        break;
    case EV_WIN:
        msg = g_strdup_printf(
            g->wrong_guesses == 0 && g->hints_used == 0
                ? t->flawless_fmt : t->win_fmt,
            g->last_points);
        set_status(ui, msg, "status-win");
        break;
    case EV_LOSE:
        msg = g_strdup_printf(t->lose_fmt, game_get_word(g));
        set_status(ui, msg, "status-lose");
        break;
    }

    g_free(msg);

    if (state == GAME_LOST)
        lock_keyboard(ui);
}

/* ------------------------------------------------------------------ */
/* Actions                                                             */
/* ------------------------------------------------------------------ */

static gboolean advance_timeout(gpointer data)
{
    AppUI *ui = data;

    ui->advance_id = 0;

    if (ui->game && game_get_state(ui->game) == GAME_WON)
        start_round(ui);

    return G_SOURCE_REMOVE;
}

static void start_round(AppUI *ui)
{
    cancel_timers(ui);

    if (!game_next_round(ui->game))
        return;

    reset_keyboard(ui);
    build_tiles(ui);
    scene_trigger(ui->scene, SCENE_EVENT_NEW_ROUND);
    refresh(ui, EV_NEW_ROUND);
}

static void do_guess(AppUI *ui, gunichar key)
{
    if (!ui->game || game_get_state(ui->game) != GAME_PLAYING)
        return;

    gchar letter[8];
    letter[g_unichar_to_utf8(key, letter)] = '\0';

    GuessResult r = game_guess(ui->game, letter);

    if (r == GUESS_INVALID)
        return;

    GtkWidget *button = g_hash_table_lookup(ui->keys,
                                            GUINT_TO_POINTER(key));

    if (r == GUESS_REPEAT) {
        refresh(ui, EV_REPEAT);
        return;
    }

    if (button) {
        set_class(button, r == GUESS_HIT ? "hit" : "miss", TRUE);
        gtk_widget_set_sensitive(button, FALSE);
    }

    GameState state = game_get_state(ui->game);

    if (state == GAME_WON) {
        scene_trigger(ui->scene, SCENE_EVENT_WIN);
        refresh(ui, EV_WIN);
        lock_keyboard(ui);
        ui->advance_id = g_timeout_add(WIN_DELAY_MS, advance_timeout, ui);
    } else if (state == GAME_LOST) {
        scene_trigger(ui->scene, SCENE_EVENT_LOSE);
        refresh(ui, EV_LOSE);
    } else {
        scene_trigger(ui->scene, r == GUESS_HIT ? SCENE_EVENT_HIT
                                                : SCENE_EVENT_MISS);
        refresh(ui, r == GUESS_HIT ? EV_HIT : EV_MISS);
    }
}

static void new_game(AppUI *ui)
{
    cancel_timers(ui);

    gchar *filename = get_word_file(ui->language);

    if (ui->game)
        game_free(ui->game);

    ui->game = game_new(ui->language);
    ui->game->best_score = ui->saved_best_score;
    ui->game->best_streak = ui->saved_best_streak;

    gboolean loaded = game_load_words(ui->game, filename);

    g_free(filename);

    build_keyboard(ui);
    apply_texts(ui);

    if (!loaded) {
        build_tiles(ui);
        set_status(ui, T(ui)->no_words_detail, "status-bad");
        gtk_widget_set_sensitive(ui->hint_button, FALSE);
        gtk_widget_set_sensitive(ui->buy_button, FALSE);
        lock_keyboard(ui);
        return;
    }

    build_tiles(ui);
    scene_trigger(ui->scene, SCENE_EVENT_NEW_ROUND);
    refresh(ui, EV_NEW_ROUND);
}

static void on_new_clicked(GtkButton *b, gpointer data)
{
    (void)b;
    new_game(data);
}

static void on_next_clicked(GtkButton *b, gpointer data)
{
    (void)b;
    start_round(data);
}

static void on_hint_clicked(GtkButton *b, gpointer data)
{
    (void)b;
    AppUI *ui = data;

    gunichar key = game_hint(ui->game);

    if (!key) {
        refresh(ui, EV_NO_POINTS);
        return;
    }

    GtkWidget *button = g_hash_table_lookup(ui->keys,
                                            GUINT_TO_POINTER(key));

    if (button) {
        set_class(button, "hit", TRUE);
        set_class(button, "hinted", TRUE);
        gtk_widget_set_sensitive(button, FALSE);
    }

    scene_trigger(ui->scene, SCENE_EVENT_HIT);
    refresh(ui, EV_HINT);
}

static void on_buy_clicked(GtkButton *b, gpointer data)
{
    (void)b;
    AppUI *ui = data;

    if (game_buy_extra_attempt(ui->game))
        refresh(ui, EV_BUY);
    else
        refresh(ui, EV_NO_POINTS);
}

static void on_help_clicked(GtkButton *b, gpointer data)
{
    (void)b;
    AppUI *ui = data;

    show_help_dialog(GTK_WINDOW(ui->window), ui->language);
}

static void on_about_clicked(GtkButton *b, gpointer data)
{
    (void)b;
    AppUI *ui = data;

    show_about_dialog(GTK_WINDOW(ui->window));
}

static void on_language_toggled(GtkToggleButton *b, gpointer data)
{
    AppUI *ui = data;

    if (ui->building || !gtk_toggle_button_get_active(b))
        return;

    for (gint i = 0; i < 3; i++) {
        if (GTK_WIDGET(b) == ui->lang_buttons[i])
            ui->language = (GameLanguage)i;
    }

    gtk_widget_set_default_direction(
        ui->language == GAME_LANG_AR ? GTK_TEXT_DIR_RTL
                                     : GTK_TEXT_DIR_LTR);
    new_game(ui);
}

static gboolean on_key_press(GtkWidget *w, GdkEventKey *e, gpointer data)
{
    (void)w;
    AppUI *ui = data;

    if (!ui->game ||
        (e->state & (GDK_CONTROL_MASK | GDK_MOD1_MASK)))
        return FALSE;

    GameState state = game_get_state(ui->game);

    if (e->keyval == GDK_KEY_Return || e->keyval == GDK_KEY_KP_Enter ||
        e->keyval == GDK_KEY_space) {

        if (state == GAME_LOST || state == GAME_WON) {
            start_round(ui);
            return TRUE;
        }

        return FALSE;
    }

    gunichar ch = gdk_keyval_to_unicode(e->keyval);

    if (ch == 0 || !g_unichar_isalpha(ch))
        return FALSE;

    gunichar key = game_canonical_char(ch);

    if (key && g_hash_table_contains(ui->keys, GUINT_TO_POINTER(key))) {
        do_guess(ui, key);
        return TRUE;
    }

    return FALSE;
}

/* ------------------------------------------------------------------ */
/* Layout                                                              */
/* ------------------------------------------------------------------ */

static GtkWidget *make_chip(AppUI *ui, gint index, const gchar *cls)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    ui->chip_caption[index] = gtk_label_new("");
    ui->chip_value[index] = gtk_label_new("0");

    gtk_style_context_add_class(
        gtk_widget_get_style_context(box), "chip");
    gtk_style_context_add_class(
        gtk_widget_get_style_context(box), cls);
    gtk_style_context_add_class(
        gtk_widget_get_style_context(ui->chip_caption[index]),
        "chip-caption");
    gtk_style_context_add_class(
        gtk_widget_get_style_context(ui->chip_value[index]),
        "chip-value");

    gtk_box_pack_start(GTK_BOX(box), ui->chip_value[index],
                       FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), ui->chip_caption[index],
                       FALSE, FALSE, 0);
    gtk_widget_set_hexpand(box, TRUE);

    return box;
}

static GtkWidget *make_header(AppUI *ui)
{
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    const gchar *logo_path = pick_path(LOCAL_LOGO_PATH,
                                       INSTALLED_LOGO_PATH);

    if (logo_path) {
        GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(
            logo_path, 46, 46, TRUE, NULL);

        if (pb) {
            GtkWidget *img = gtk_image_new_from_pixbuf(pb);

            g_object_unref(pb);
            gtk_box_pack_start(GTK_BOX(row), img, FALSE, FALSE, 0);
        }
    }

    ui->title_label = gtk_label_new("");
    gtk_widget_set_name(ui->title_label, "title");
    gtk_box_pack_start(GTK_BOX(row), ui->title_label, FALSE, FALSE, 0);

    /* language switch */
    GtkWidget *langs = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    static const gchar *names[] = { "العربية", "English", "Español" };
    GtkWidget *group = NULL;

    gtk_style_context_add_class(
        gtk_widget_get_style_context(langs), "linked");
    gtk_style_context_add_class(
        gtk_widget_get_style_context(langs), "lang-switch");

    for (gint i = 0; i < 3; i++) {
        GtkWidget *b = group
            ? gtk_radio_button_new_with_label_from_widget(
                  GTK_RADIO_BUTTON(group), names[i])
            : gtk_radio_button_new_with_label(NULL, names[i]);

        if (!group)
            group = b;

        gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(b), FALSE);
        gtk_widget_set_can_focus(b, FALSE);
        gtk_style_context_add_class(
            gtk_widget_get_style_context(b), "lang");
        gtk_box_pack_start(GTK_BOX(langs), b, FALSE, FALSE, 0);
        ui->lang_buttons[i] = b;
    }

    gtk_toggle_button_set_active(
        GTK_TOGGLE_BUTTON(ui->lang_buttons[ui->language]), TRUE);

    for (gint i = 0; i < 3; i++)
        g_signal_connect(ui->lang_buttons[i], "toggled",
                         G_CALLBACK(on_language_toggled), ui);

    GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(spacer, TRUE);
    gtk_box_pack_start(GTK_BOX(row), spacer, TRUE, TRUE, 0);

    ui->help_button = gtk_button_new_with_label("");
    ui->about_button = gtk_button_new_with_label("");

    for (gint i = 0; i < 2; i++) {
        GtkWidget *b = i == 0 ? ui->help_button : ui->about_button;

        gtk_widget_set_can_focus(b, FALSE);
        gtk_style_context_add_class(
            gtk_widget_get_style_context(b), "ghost");
    }

    g_signal_connect(ui->help_button, "clicked",
                     G_CALLBACK(on_help_clicked), ui);
    g_signal_connect(ui->about_button, "clicked",
                     G_CALLBACK(on_about_clicked), ui);

    gtk_box_pack_end(GTK_BOX(row), ui->about_button, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(row), ui->help_button, FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(row), langs, FALSE, FALSE, 8);

    return row;
}

static GtkWidget *make_action_button(AppUI *ui, GtkWidget **slot,
                                     const gchar *cls, GCallback cb)
{
    GtkWidget *b = gtk_button_new_with_label("");

    *slot = b;
    gtk_widget_set_can_focus(b, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(b), "action");
    gtk_style_context_add_class(gtk_widget_get_style_context(b), cls);
    g_signal_connect(b, "clicked", cb, ui);

    return b;
}

static GtkWidget *create_main_layout(AppUI *ui)
{
    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);

    gtk_widget_set_margin_start(outer, 24);
    gtk_widget_set_margin_end(outer, 24);
    gtk_widget_set_margin_top(outer, 16);
    gtk_widget_set_margin_bottom(outer, 18);

    gtk_box_pack_start(GTK_BOX(outer), make_header(ui), FALSE, FALSE, 0);

    GtkWidget *chips = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_set_homogeneous(GTK_BOX(chips), TRUE);
    gtk_box_pack_start(GTK_BOX(chips), make_chip(ui, 0, "chip-score"),
                       TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(chips), make_chip(ui, 1, "chip-streak"),
                       TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(chips), make_chip(ui, 2, "chip-best"),
                       TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(chips), make_chip(ui, 3, "chip-extra"),
                       TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(outer), chips, FALSE, FALSE, 0);

    ui->scene = scene_new();
    gtk_box_pack_start(GTK_BOX(outer), ui->scene, TRUE, TRUE, 0);

    ui->tiles_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(ui->tiles_box, GTK_ALIGN_CENTER);
    gtk_widget_set_name(ui->tiles_box, "tiles");
    gtk_box_pack_start(GTK_BOX(outer), ui->tiles_box, FALSE, FALSE, 4);

    ui->status_label = gtk_label_new("");
    gtk_widget_set_name(ui->status_label, "status");
    gtk_label_set_line_wrap(GTK_LABEL(ui->status_label), TRUE);
    gtk_label_set_justify(GTK_LABEL(ui->status_label), GTK_JUSTIFY_CENTER);
    gtk_box_pack_start(GTK_BOX(outer), ui->status_label, FALSE, FALSE, 0);

    ui->keyboard = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(ui->keyboard), 7);
    gtk_grid_set_column_spacing(GTK_GRID(ui->keyboard), 7);
    gtk_grid_set_row_homogeneous(GTK_GRID(ui->keyboard), TRUE);
    gtk_grid_set_column_homogeneous(GTK_GRID(ui->keyboard), TRUE);
    gtk_widget_set_halign(ui->keyboard, GTK_ALIGN_CENTER);
    gtk_widget_set_name(ui->keyboard, "keyboard");
    gtk_box_pack_start(GTK_BOX(outer), ui->keyboard, FALSE, FALSE, 4);

    GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_halign(actions, GTK_ALIGN_CENTER);

    gtk_box_pack_start(GTK_BOX(actions),
        make_action_button(ui, &ui->hint_button, "hint",
                           G_CALLBACK(on_hint_clicked)), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(actions),
        make_action_button(ui, &ui->buy_button, "buy",
                           G_CALLBACK(on_buy_clicked)), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(actions),
        make_action_button(ui, &ui->new_button, "new",
                           G_CALLBACK(on_new_clicked)), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(actions),
        make_action_button(ui, &ui->next_button, "next",
                           G_CALLBACK(on_next_clicked)), FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(outer), actions, FALSE, FALSE, 0);

    return outer;
}

static void on_window_destroy(GtkWidget *w, gpointer data)
{
    (void)w;
    AppUI *ui = data;

    cancel_timers(ui);

    if (ui->game)
        game_free(ui->game);

    g_ptr_array_free(ui->tiles, TRUE);
    g_array_free(ui->shown, TRUE);
    g_hash_table_destroy(ui->keys);
    g_free(ui);
}

void ui_create(GtkApplication *app)
{
    AppUI *ui = g_new0(AppUI, 1);

    ui->language = GAME_LANG_AR;
    ui->tiles = g_ptr_array_new();
    ui->shown = g_array_new(FALSE, TRUE, sizeof(guint8));
    ui->keys = g_hash_table_new(g_direct_hash, g_direct_equal);
    ui->building = TRUE;

    load_stats(ui);
    load_css();

    gtk_widget_set_default_direction(GTK_TEXT_DIR_RTL);

    ui->window = gtk_application_window_new(app);
    gtk_style_context_add_class(
        gtk_widget_get_style_context(ui->window), "app");

    const gchar *icon = pick_path(LOCAL_ICON_PATH, INSTALLED_ICON_PATH);

    if (icon)
        gtk_window_set_icon_from_file(GTK_WINDOW(ui->window), icon, NULL);

    gtk_window_set_default_size(GTK_WINDOW(ui->window), 720, 840);
    gtk_window_set_resizable(GTK_WINDOW(ui->window), TRUE);

    gtk_container_add(GTK_CONTAINER(ui->window), create_main_layout(ui));

    g_signal_connect(ui->window, "destroy",
                     G_CALLBACK(on_window_destroy), ui);
    g_signal_connect(ui->window, "key-press-event",
                     G_CALLBACK(on_key_press), ui);

    ui->building = FALSE;

    gtk_widget_show_all(ui->window);
    new_game(ui);
    gtk_widget_set_visible(ui->next_button, FALSE);
}
