//game.c
#include "game.h"

/* ------------------------------------------------------------------ */
/* Word list                                                           */
/* ------------------------------------------------------------------ */

static GPtrArray *load_word_file(const gchar *filename)
{
    gchar *contents = NULL;
    gsize length = 0;

    if (!g_file_get_contents(filename, &contents, &length, NULL))
        return NULL;

    GPtrArray *words = g_ptr_array_new_with_free_func(g_free);
    GHashTable *seen = g_hash_table_new(g_str_hash, g_str_equal);
    gchar **lines = g_strsplit(contents, "\n", -1);

    for (gint i = 0; lines[i] != NULL; i++) {
        gchar *word = g_strdup(lines[i]);

        g_strstrip(word);

        if (*word == '\0' ||
            !g_utf8_validate(word, -1, NULL) ||
            g_utf8_strlen(word, -1) > MAX_WORD_LENGTH ||
            g_hash_table_contains(seen, word)) {
            g_free(word);
            continue;
        }

        g_hash_table_add(seen, word);
        g_ptr_array_add(words, word);
    }

    g_hash_table_destroy(seen);
    g_strfreev(lines);
    g_free(contents);

    return words;
}

static void reshuffle_deck(Game *game)
{
    guint n = game->all_words->len;
    guint last = G_MAXUINT;

    if (game->deck && game->deck->len > 0 && game->deck_pos > 0)
        last = g_array_index(game->deck, guint, game->deck_pos - 1);

    if (game->deck)
        g_array_free(game->deck, TRUE);

    game->deck = g_array_sized_new(FALSE, FALSE, sizeof(guint), n);

    for (guint i = 0; i < n; i++)
        g_array_append_val(game->deck, i);

    for (guint i = n; i > 1; i--) {
        guint j = g_random_int_range(0, i);
        guint tmp = g_array_index(game->deck, guint, i - 1);
        g_array_index(game->deck, guint, i - 1) =
            g_array_index(game->deck, guint, j);
        g_array_index(game->deck, guint, j) = tmp;
    }

    /* Do not show the same word twice in a row across two decks. */
    if (n > 1 && g_array_index(game->deck, guint, 0) == last) {
        guint tmp = g_array_index(game->deck, guint, 0);
        g_array_index(game->deck, guint, 0) =
            g_array_index(game->deck, guint, n - 1);
        g_array_index(game->deck, guint, n - 1) = tmp;
    }

    game->deck_pos = 0;
}

/* ------------------------------------------------------------------ */
/* Letters                                                             */
/* ------------------------------------------------------------------ */

gunichar game_canonical_char(gunichar ch)
{
    /* Arabic block */
    if (ch >= 0x0600 && ch <= 0x06FF) {
        switch (ch) {
        case 0x0622: /* آ */
        case 0x0623: /* أ */
        case 0x0625: /* إ */
        case 0x0671: /* ٱ */
            return 0x0627; /* ا */
        case 0x0629:         /* ة */
            return 0x0647;   /* ه */
        case 0x0649:         /* ى */
        case 0x0626:         /* ئ */
            return 0x064A;   /* ي */
        case 0x0624:         /* ؤ */
            return 0x0648;   /* و */
        default:
            break;
        }

        /* hamza alone, tatweel, diacritics and anything else is free */
        if ((ch >= 0x0627 && ch <= 0x063A) ||
            (ch >= 0x0641 && ch <= 0x064A))
            return ch;

        return 0;
    }

    ch = g_unichar_tolower(ch);

    if (!g_unichar_isalpha(ch))
        return 0;

    /* Spanish n-tilde is its own letter. */
    if (ch == 0x00F1)
        return ch;

    /* Strip accents: á -> a, ü -> u ... */
    gunichar base, combining;

    while (g_unichar_decompose(ch, &base, &combining))
        ch = base;

    return g_unichar_tolower(ch);
}

static gunichar first_canonical(const gchar *letter)
{
    if (!letter || !*letter)
        return 0;

    if (g_utf8_strlen(letter, -1) != 1)
        return 0;

    return game_canonical_char(g_utf8_get_char(letter));
}

static gboolean key_in_word(const Game *game, gunichar key)
{
    for (guint i = 0; i < game->keys->len; i++) {
        if (g_array_index(game->keys, gunichar, i) == key)
            return TRUE;
    }

    return FALSE;
}

static gboolean key_guessed(const Game *game, gunichar key)
{
    return g_hash_table_contains(
        game->guessed_letters,
        GUINT_TO_POINTER(key)
    );
}

static gboolean all_letters_found(const Game *game)
{
    for (guint i = 0; i < game->keys->len; i++) {
        gunichar key = g_array_index(game->keys, gunichar, i);

        if (key != 0 && !key_guessed(game, key))
            return FALSE;
    }

    return TRUE;
}

/* Number of different letters still hidden. */
static guint hidden_letter_count(const Game *game)
{
    GHashTable *seen = g_hash_table_new(g_direct_hash, g_direct_equal);

    for (guint i = 0; i < game->keys->len; i++) {
        gunichar key = g_array_index(game->keys, gunichar, i);

        if (key != 0 && !key_guessed(game, key))
            g_hash_table_add(seen, GUINT_TO_POINTER(key));
    }

    guint count = g_hash_table_size(seen);
    g_hash_table_destroy(seen);

    return count;
}

static void split_word(Game *game)
{
    g_ptr_array_set_size(game->chars, 0);
    g_array_set_size(game->keys, 0);

    const gchar *p = game->word;

    while (*p) {
        gunichar ch = g_utf8_get_char(p);
        const gchar *next = g_utf8_next_char(p);

        g_ptr_array_add(game->chars, g_strndup(p, next - p));

        gunichar key = game_canonical_char(ch);
        g_array_append_val(game->keys, key);

        p = next;
    }
}

/* ------------------------------------------------------------------ */
/* Life cycle                                                          */
/* ------------------------------------------------------------------ */

Game *game_new(GameLanguage language)
{
    Game *game = g_new0(Game, 1);

    game->language = language;
    game->state = GAME_PLAYING;
    game->max_wrong_guesses = INITIAL_MAX_WRONG_GUESSES;

    game->chars = g_ptr_array_new_with_free_func(g_free);
    game->keys = g_array_new(FALSE, TRUE, sizeof(gunichar));
    game->guessed_letters =
        g_hash_table_new(g_direct_hash, g_direct_equal);

    return game;
}

void game_free(Game *game)
{
    if (!game)
        return;

    g_free(game->word);

    if (game->chars)
        g_ptr_array_free(game->chars, TRUE);

    if (game->keys)
        g_array_free(game->keys, TRUE);

    if (game->guessed_letters)
        g_hash_table_destroy(game->guessed_letters);

    if (game->all_words)
        g_ptr_array_free(game->all_words, TRUE);

    if (game->deck)
        g_array_free(game->deck, TRUE);

    g_free(game);
}

gboolean game_load_words(Game *game, const gchar *filename)
{
    if (!game || !filename)
        return FALSE;

    if (game->all_words) {
        g_ptr_array_free(game->all_words, TRUE);
        game->all_words = NULL;
    }

    game->all_words = load_word_file(filename);

    if (!game->all_words || game->all_words->len == 0)
        return FALSE;

    if (game->deck) {
        g_array_free(game->deck, TRUE);
        game->deck = NULL;
    }

    return game_next_round(game);
}

gboolean game_next_round(Game *game)
{
    if (!game || !game->all_words || game->all_words->len == 0)
        return FALSE;

    if (!game->deck || game->deck_pos >= game->deck->len)
        reshuffle_deck(game);

    guint index = g_array_index(game->deck, guint, game->deck_pos++);

    gchar *selected =
        g_strdup(g_ptr_array_index(game->all_words, index));

    g_free(game->word);
    game->word = selected;

    split_word(game);

    g_hash_table_remove_all(game->guessed_letters);

    game->wrong_guesses = 0;
    game->correct_guesses = 0;
    game->hints_used = 0;
    game->last_points = 0;
    game->state = GAME_PLAYING;

    /* A word made only of free characters is already solved. */
    if (all_letters_found(game))
        return game_next_round(game);

    return TRUE;
}

/* ------------------------------------------------------------------ */
/* Playing                                                             */
/* ------------------------------------------------------------------ */

static void register_win(Game *game)
{
    gboolean flawless =
        game->wrong_guesses == 0 && game->hints_used == 0;

    game->streak++;
    game->words_solved++;

    guint points = 2;

    if (flawless)
        points += 1;

    if (game->streak >= 3)
        points += 1;

    game->last_points = points;
    game->score += points;
    game->state = GAME_WON;

    if (game->streak > game->best_streak)
        game->best_streak = game->streak;

    if (game->score > game->best_score)
        game->best_score = game->score;
}

GuessResult game_guess(Game *game, const gchar *letter)
{
    if (!game || !game->word || game->state != GAME_PLAYING)
        return GUESS_INVALID;

    gunichar key = first_canonical(letter);

    if (key == 0)
        return GUESS_INVALID;

    if (key_guessed(game, key))
        return GUESS_REPEAT;

    g_hash_table_add(game->guessed_letters, GUINT_TO_POINTER(key));

    GuessResult result;

    if (key_in_word(game, key)) {
        game->correct_guesses++;
        result = GUESS_HIT;
    } else {
        game->wrong_guesses++;
        result = GUESS_MISS;
    }

    if (all_letters_found(game)) {
        register_win(game);
    } else if (game->wrong_guesses >= game->max_wrong_guesses) {
        game->state = GAME_LOST;
        game->streak = 0;
    }

    return result;
}

gboolean game_can_hint(const Game *game)
{
    if (!game || game->state != GAME_PLAYING)
        return FALSE;

    if (game->hints_used > 0 || game->score < HINT_COST)
        return FALSE;

    /* Never give away the very last letter. */
    return hidden_letter_count(game) >= 2;
}

gunichar game_hint(Game *game)
{
    if (!game_can_hint(game))
        return 0;

    GArray *hidden = g_array_new(FALSE, FALSE, sizeof(gunichar));

    for (guint i = 0; i < game->keys->len; i++) {
        gunichar key = g_array_index(game->keys, gunichar, i);

        if (key == 0 || key_guessed(game, key))
            continue;

        gboolean dup = FALSE;

        for (guint j = 0; j < hidden->len; j++) {
            if (g_array_index(hidden, gunichar, j) == key) {
                dup = TRUE;
                break;
            }
        }

        if (!dup)
            g_array_append_val(hidden, key);
    }

    gunichar pick = g_array_index(
        hidden,
        gunichar,
        g_random_int_range(0, hidden->len)
    );

    g_array_free(hidden, TRUE);

    g_hash_table_add(game->guessed_letters, GUINT_TO_POINTER(pick));

    game->score -= HINT_COST;
    game->hints_used++;

    return pick;
}

gboolean game_letter_was_guessed(const Game *game, const gchar *letter)
{
    if (!game)
        return FALSE;

    gunichar key = first_canonical(letter);

    return key != 0 && key_guessed(game, key);
}

gboolean game_is_complete(const Game *game)
{
    if (!game)
        return FALSE;

    return game->state != GAME_PLAYING;
}

/* ------------------------------------------------------------------ */
/* Accessors                                                           */
/* ------------------------------------------------------------------ */

guint game_get_word_length(const Game *game)
{
    return game ? game->chars->len : 0;
}

const gchar *game_get_char_at(const Game *game, guint index)
{
    if (!game || index >= game->chars->len)
        return NULL;

    return g_ptr_array_index(game->chars, index);
}

gboolean game_is_revealed(const Game *game, guint index)
{
    if (!game || index >= game->keys->len)
        return FALSE;

    gunichar key = g_array_index(game->keys, gunichar, index);

    return key == 0 || key_guessed(game, key);
}

const gchar *game_get_word(const Game *game)
{
    return game ? game->word : NULL;
}

guint game_get_wrong_guesses(const Game *game)
{
    return game ? game->wrong_guesses : 0;
}

guint game_get_remaining_guesses(const Game *game)
{
    if (!game || game->wrong_guesses >= game->max_wrong_guesses)
        return 0;

    return game->max_wrong_guesses - game->wrong_guesses;
}

guint game_get_max_guesses(const Game *game)
{
    return game ? game->max_wrong_guesses : INITIAL_MAX_WRONG_GUESSES;
}

guint game_get_score(const Game *game)
{
    return game ? game->score : 0;
}

guint game_get_streak(const Game *game)
{
    return game ? game->streak : 0;
}

guint game_get_extra_attempts(const Game *game)
{
    if (!game || game->max_wrong_guesses <= INITIAL_MAX_WRONG_GUESSES)
        return 0;

    return game->max_wrong_guesses - INITIAL_MAX_WRONG_GUESSES;
}

gboolean game_buy_extra_attempt(Game *game)
{
    if (!game || game->state != GAME_PLAYING)
        return FALSE;

    if (game->score < BUY_ATTEMPT_COST)
        return FALSE;

    game->score -= BUY_ATTEMPT_COST;
    game->max_wrong_guesses++;

    return TRUE;
}

GameState game_get_state(const Game *game)
{
    return game ? game->state : GAME_LOST;
}
