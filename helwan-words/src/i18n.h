//i18n.h
#ifndef HELWAN_WORDS_I18N_H
#define HELWAN_WORDS_I18N_H

#include "game.h"

typedef struct {
    const char *title;
    const char *score, *streak, *best, *extra;
    const char *hint_fmt;      /* %u = cost  */
    const char *buy_fmt;       /* %u = cost  */
    const char *new_game, *next_word, *help, *about;
    const char *ready, *hit, *miss, *repeat;
    const char *win_fmt;       /* %u = points */
    const char *flawless_fmt;  /* %u = points */
    const char *lose_fmt;      /* %s = word   */
    const char *hint_used, *bought, *need_points;
    const char *no_words, *no_words_detail;
    const char *help_title, *help_text;
} Strings;

static const Strings strings_ar = {
    "كلمات حلوان",
    "النقاط", "التتابع", "الأفضل", "محاولات إضافية",
    "تلميح  (%u)", "محاولة إضافية  (%u)",
    "لعبة جديدة", "الكلمة التالية", "مساعدة", "حول",
    "اختر حرفًا، أو اكتبه من لوحة المفاتيح.",
    "أحسنت!", "الحرف غير موجود في الكلمة.", "جرّبت هذا الحرف من قبل.",
    "رائع! +%u نقاط",
    "بلا أخطاء! +%u نقاط",
    "الكلمة كانت: %s",
    "ظهر لك حرف.", "تمت إضافة محاولة.", "نقاطك لا تكفي.",
    "لا توجد كلمات", "أضف كلمات إلى ملف اللغة المختارة.",
    "طريقة اللعب",
    "خمّن حروف الكلمة السرية قبل أن تذوب قطعة الجليد تحت البطريق.\n\n"
    "• كل حرف خاطئ يُذيب جزءًا من الجليد ويأخذ منك قلبًا.\n"
    "• يمكنك الكتابة من لوحة المفاتيح بدل الضغط على الأزرار.\n"
    "• الكلمة الصحيحة تعطيك 2 نقطة، و+1 إن لم تخطئ ولم تستخدم تلميحًا، "
    "و+1 عندما يصل تتابع فوزك إلى 3 أو أكثر.\n"
    "• التلميح يكشف حرفًا واحدًا لكل كلمة ويكلّف %u نقاط.\n"
    "• المحاولة الإضافية تكلّف %u نقاط وتبقى معك حتى نهاية اللعبة.\n"
    "• الهمزات والتاء المربوطة والألف المقصورة تُحسب مع الأحرف الأساسية.\n"
    "• Enter أو المسافة تنتقل إلى الكلمة التالية."
};

static const Strings strings_en = {
    "Helwan Words",
    "Score", "Streak", "Best", "Extra attempts",
    "Hint  (%u)", "Extra attempt  (%u)",
    "New game", "Next word", "Help", "About",
    "Pick a letter, or just type it.",
    "Nice one!", "That letter is not in the word.",
    "You already tried that letter.",
    "Solved! +%u points",
    "Flawless! +%u points",
    "The word was: %s",
    "A letter was revealed.", "Extra attempt added.",
    "Not enough points.",
    "No words available", "Add words to the selected language file.",
    "How to play",
    "Guess the secret word before the ice melts under the penguin.\n\n"
    "• Every wrong letter melts the ice and costs a heart.\n"
    "• You can type letters on your keyboard instead of clicking.\n"
    "• A solved word gives 2 points, +1 if you made no mistakes and used "
    "no hint, and +1 once your streak reaches 3.\n"
    "• A hint reveals one letter per word and costs %u points.\n"
    "• An extra attempt costs %u points and lasts for the whole game.\n"
    "• Accents are ignored in Spanish, and hamza / ta marbuta forms "
    "share a button with their base letter in Arabic.\n"
    "• Press Enter or Space to jump to the next word."
};

static const Strings strings_es = {
    "Palabras Helwan",
    "Puntos", "Racha", "Mejor", "Intentos extra",
    "Pista  (%u)", "Intento extra  (%u)",
    "Nueva partida", "Siguiente", "Ayuda", "Acerca de",
    "Elige una letra, o simplemente escríbela.",
    "¡Bien!", "Esa letra no está en la palabra.",
    "Ya probaste esa letra.",
    "¡Resuelta! +%u puntos",
    "¡Perfecto! +%u puntos",
    "La palabra era: %s",
    "Se reveló una letra.", "Intento extra añadido.",
    "No tienes puntos suficientes.",
    "No hay palabras", "Añade palabras al archivo del idioma elegido.",
    "Cómo jugar",
    "Adivina la palabra secreta antes de que el hielo se derrita bajo "
    "el pingüino.\n\n"
    "• Cada letra incorrecta derrite el hielo y cuesta un corazón.\n"
    "• Puedes escribir las letras con el teclado.\n"
    "• Una palabra resuelta da 2 puntos, +1 si no fallas ni usas pista, "
    "y +1 cuando tu racha llega a 3.\n"
    "• Una pista revela una letra por palabra y cuesta %u puntos.\n"
    "• Un intento extra cuesta %u puntos y dura toda la partida.\n"
    "• Los acentos se ignoran.\n"
    "• Pulsa Enter o Espacio para pasar a la siguiente palabra."
};

static inline const Strings *strings_for(GameLanguage lang)
{
    switch (lang) {
    case GAME_LANG_AR: return &strings_ar;
    case GAME_LANG_ES: return &strings_es;
    default:           return &strings_en;
    }
}

#endif
