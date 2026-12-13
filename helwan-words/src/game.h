//game.h
#ifndef HELWAN_WORDS_GAME_H
#define HELWAN_WORDS_GAME_H

#include <glib.h>

#define INITIAL_MAX_WRONG_GUESSES 6
#define MAX_WORD_LENGTH 128

/* Shop prices (in points) */
#define BUY_ATTEMPT_COST 10
#define HINT_COST 4

typedef enum {
    GAME_LANG_AR,
    GAME_LANG_EN,
    GAME_LANG_ES
} GameLanguage;

typedef enum {
    GAME_PLAYING,
    GAME_WON,
    GAME_LOST
} GameState;

typedef enum {
    GUESS_INVALID,   /* Not a letter, or the round is over   */
    GUESS_REPEAT,    /* Letter was already tried             */
    GUESS_HIT,       /* Letter is in the word                */
    GUESS_MISS       /* Letter is not in the word            */
} GuessResult;

typedef struct {
    gchar *word;

    /* One entry per character of the current word. */
    GPtrArray *chars;      /* gchar*: the character as written   */
    GArray    *keys;       /* gunichar: canonical letter, 0 = free */

    GHashTable *guessed_letters;   /* set of canonical gunichar keys */

    guint wrong_guesses;
    guint correct_guesses;
    guint max_wrong_guesses;
    guint hints_used;

    guint score;
    guint streak;
    guint best_streak;
    guint best_score;
    guint last_points;     /* points earned by the last win */
    guint words_solved;

    GameLanguage language;
    GameState state;

    GPtrArray *all_words;
    GArray *deck;          /* shuffled indices into all_words */
    guint deck_pos;
} Game;

Game *game_new(GameLanguage language);
void game_free(Game *game);

gboolean game_load_words(Game *game, const gchar *filename);
gboolean game_next_round(Game *game);

/*
 * Maps a character to the letter button that represents it:
 * case is folded, Arabic hamza/ta marbuta/alef maksura variants are
 * merged with their base letters and Latin accents are stripped
 * (n-tilde is kept).  Returns 0 for characters that are not letters
 * the player has to guess (spaces, hyphens, hamza on its own, ...).
 */
gunichar game_canonical_char(gunichar ch);

GuessResult game_guess(Game *game, const gchar *letter);

/* Reveals one random missing letter.  Returns the canonical letter, or 0. */
gunichar game_hint(Game *game);
gboolean game_can_hint(const Game *game);

gboolean game_letter_was_guessed(const Game *game, const gchar *letter);
gboolean game_is_complete(const Game *game);

guint game_get_word_length(const Game *game);
const gchar *game_get_char_at(const Game *game, guint index);
gboolean game_is_revealed(const Game *game, guint index);

const gchar *game_get_word(const Game *game);
guint game_get_wrong_guesses(const Game *game);
guint game_get_remaining_guesses(const Game *game);
guint game_get_max_guesses(const Game *game);
guint game_get_score(const Game *game);
guint game_get_streak(const Game *game);
guint game_get_extra_attempts(const Game *game);
gboolean game_buy_extra_attempt(Game *game);
GameState game_get_state(const Game *game);

#endif
