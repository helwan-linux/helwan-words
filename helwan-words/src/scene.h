//scene.h
#ifndef HELWAN_WORDS_SCENE_H
#define HELWAN_WORDS_SCENE_H

#include <gtk/gtk.h>

typedef enum {
    SCENE_EVENT_NEW_ROUND,
    SCENE_EVENT_HIT,
    SCENE_EVENT_MISS,
    SCENE_EVENT_WIN,
    SCENE_EVENT_LOSE
} SceneEvent;

/* An animated picture of the penguin and its melting ice floe. */
GtkWidget *scene_new(void);

/* Tell the scene how many mistakes were made out of how many allowed. */
void scene_set_progress(GtkWidget *scene, guint wrong, guint max_wrong);

void scene_trigger(GtkWidget *scene, SceneEvent event);

#endif
