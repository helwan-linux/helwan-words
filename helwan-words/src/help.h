//help.h
#ifndef HELWAN_WORDS_HELP_H
#define HELWAN_WORDS_HELP_H

#include <gtk/gtk.h>
#include "i18n.h"

static inline void show_help_dialog(GtkWindow *parent, GameLanguage lang)
{
    const Strings *t = strings_for(lang);

    GtkWidget *dialog = gtk_message_dialog_new(
        parent,
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        GTK_MESSAGE_INFO,
        GTK_BUTTONS_OK,
        "%s", t->title
    );

    gchar *body = g_strdup_printf(t->help_text,
                                  (guint)HINT_COST,
                                  (guint)BUY_ATTEMPT_COST);

    gtk_message_dialog_format_secondary_text(
        GTK_MESSAGE_DIALOG(dialog), "%s", body);
    g_free(body);

    gtk_window_set_title(GTK_WINDOW(dialog), t->help_title);
    gtk_dialog_run(GTK_DIALOG(dialog));
    gtk_widget_destroy(dialog);
}

#endif
