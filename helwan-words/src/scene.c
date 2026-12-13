//scene.c
#include "scene.h"
#include <math.h>

#define MAX_PARTICLES 160

typedef enum { MODE_IDLE, MODE_WIN, MODE_LOSE } SceneMode;
typedef enum { MOOD_NORMAL, MOOD_WORRIED, MOOD_HAPPY, MOOD_DEAD } Mood;
typedef enum { P_CONFETTI, P_DROP, P_RING, P_BUBBLE } ParticleKind;

typedef struct {
    gboolean on;
    ParticleKind kind;
    double x, y, vx, vy, g;
    double life, max_life;
    double size, rot, vrot;
    double r, gr, b;
} Particle;

typedef struct {
    double t;
    gint64 last_us;

    guint wrong;
    guint max_wrong;

    double floe;
    double floe_target;

    SceneMode mode;
    double mode_t;

    double shake;
    double hop;
    double intro;

    gboolean splashed;
    double fall_y;
    double fall_v;

    gboolean animations;
    Particle parts[MAX_PARTICLES];
} Scene;

typedef struct {
    double w, h, u;
    double hy;       /* horizon           */
    double cx;       /* floe centre x     */
    double floe_y;   /* floe top surface  */
} Layout;

/* Palette ---------------------------------------------------------- */

static const double confetti_colors[][3] = {
    {0.95, 0.72, 0.25},   /* gold   */
    {0.25, 0.78, 0.71},   /* teal   */
    {1.00, 0.44, 0.38},   /* coral  */
    {0.98, 0.95, 0.86},   /* ivory  */
    {0.45, 0.65, 1.00}    /* sky    */
};

/* Crack lines drawn on the ice, in unit-ellipse coordinates. */
static const double cracks[6][8] = {
    { 0.10, -0.55,  0.18, -0.20,  0.06,  0.10,  0.16,  0.55},
    {-0.45, -0.30, -0.25, -0.05, -0.38,  0.25, -0.20,  0.45},
    { 0.55, -0.35,  0.38, -0.10,  0.52,  0.20,  0.36,  0.40},
    {-0.80,  0.05, -0.62,  0.12, -0.55,  0.30, -0.40,  0.22},
    { 0.85,  0.05,  0.68,  0.10,  0.62,  0.28,  0.48,  0.20},
    {-0.10,  0.60, -0.02,  0.40, -0.16,  0.22, -0.05,  0.05}
};

/* Small helpers ---------------------------------------------------- */

static double clampd(double v, double lo, double hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static double rand_range(double lo, double hi)
{
    return lo + g_random_double() * (hi - lo);
}

static void ellipse(cairo_t *cr,
                    double cx, double cy, double rx, double ry)
{
    cairo_save(cr);
    cairo_translate(cr, cx, cy);
    cairo_scale(cr, rx, ry);
    cairo_new_sub_path(cr);
    cairo_arc(cr, 0, 0, 1, 0, 2 * G_PI);
    cairo_restore(cr);
}

static void heart_path(cairo_t *cr, double x, double y, double s)
{
    cairo_new_sub_path(cr);
    cairo_move_to(cr, x, y + s);
    cairo_curve_to(cr, x - s * 1.35, y + s * 0.05,
                       x - s * 0.75, y - s * 0.95,
                       x,            y - s * 0.30);
    cairo_curve_to(cr, x + s * 0.75, y - s * 0.95,
                       x + s * 1.35, y + s * 0.05,
                       x,            y + s);
    cairo_close_path(cr);
}

static double ease_out_bounce(double x)
{
    const double n1 = 7.5625, d1 = 2.75;

    if (x < 1 / d1)
        return n1 * x * x;
    if (x < 2 / d1) {
        x -= 1.5 / d1;
        return n1 * x * x + 0.75;
    }
    if (x < 2.5 / d1) {
        x -= 2.25 / d1;
        return n1 * x * x + 0.9375;
    }
    x -= 2.625 / d1;
    return n1 * x * x + 0.984375;
}

static Layout compute_layout(double w, double h)
{
    Layout l;

    l.w = w;
    l.h = h;
    l.u = fmin(h / 260.0, w / 560.0);

    if (l.u < 0.45)
        l.u = 0.45;

    l.hy = h * 0.46;
    l.cx = w / 2;
    l.floe_y = h * 0.74;

    return l;
}

static Layout widget_layout(GtkWidget *widget)
{
    return compute_layout(gtk_widget_get_allocated_width(widget),
                          gtk_widget_get_allocated_height(widget));
}

/* Particles -------------------------------------------------------- */

static Particle *particle_alloc(Scene *s)
{
    for (guint i = 0; i < MAX_PARTICLES; i++) {
        if (!s->parts[i].on) {
            memset(&s->parts[i], 0, sizeof(Particle));
            s->parts[i].on = TRUE;
            return &s->parts[i];
        }
    }

    return NULL;
}

static void spawn_confetti(Scene *s, Layout l)
{
    for (int i = 0; i < 70; i++) {
        Particle *p = particle_alloc(s);

        if (!p)
            return;

        const double *c =
            confetti_colors[g_random_int_range(0, 5)];

        p->kind = P_CONFETTI;
        p->x = l.cx + rand_range(-20, 20) * l.u;
        p->y = l.floe_y - 80 * l.u;
        p->vx = rand_range(-190, 190) * l.u;
        p->vy = rand_range(-420, -170) * l.u;
        p->g = 520 * l.u;
        p->life = p->max_life = rand_range(1.6, 2.6);
        p->size = rand_range(4, 8) * l.u;
        p->rot = rand_range(0, 6.28);
        p->vrot = rand_range(-9, 9);
        p->r = c[0];
        p->gr = c[1];
        p->b = c[2];
    }
}

static void spawn_splash(Scene *s, Layout l, double x, double y)
{
    for (int i = 0; i < 26; i++) {
        Particle *p = particle_alloc(s);

        if (!p)
            return;

        p->kind = P_DROP;
        p->x = x + rand_range(-14, 14) * l.u;
        p->y = y;
        p->vx = rand_range(-110, 110) * l.u;
        p->vy = rand_range(-330, -130) * l.u;
        p->g = 780 * l.u;
        p->life = p->max_life = rand_range(0.6, 1.1);
        p->size = rand_range(2.2, 4.2) * l.u;
        p->r = 0.80;
        p->gr = 0.93;
        p->b = 1.0;
    }

    for (int i = 0; i < 3; i++) {
        Particle *p = particle_alloc(s);

        if (!p)
            return;

        p->kind = P_RING;
        p->x = x;
        p->y = y + 4 * l.u;
        p->vy = 0;
        p->life = p->max_life = 1.3 + i * 0.25;
        p->size = (6 + i * 14) * l.u;
        p->vx = (46 + i * 8) * l.u;       /* growth speed */
        p->r = 0.85;
        p->gr = 0.95;
        p->b = 1.0;
    }

    for (int i = 0; i < 8; i++) {
        Particle *p = particle_alloc(s);

        if (!p)
            return;

        p->kind = P_BUBBLE;
        p->x = x + rand_range(-16, 16) * l.u;
        p->y = y + rand_range(0, 14) * l.u;
        p->vx = rand_range(-8, 8) * l.u;
        p->vy = rand_range(-60, -25) * l.u;
        p->g = 0;
        p->life = p->max_life = rand_range(0.8, 1.6);
        p->size = rand_range(2, 5) * l.u;
        p->r = 0.85;
        p->gr = 0.95;
        p->b = 1.0;
    }
}

static void update_particles(Scene *s, double dt)
{
    for (guint i = 0; i < MAX_PARTICLES; i++) {
        Particle *p = &s->parts[i];

        if (!p->on)
            continue;

        p->life -= dt;

        if (p->life <= 0) {
            p->on = FALSE;
            continue;
        }

        if (p->kind == P_RING) {
            p->size += p->vx * dt;
            continue;
        }

        p->vy += p->g * dt;
        p->x += p->vx * dt;
        p->y += p->vy * dt;
        p->rot += p->vrot * dt;
    }
}

static gboolean particles_active(const Scene *s)
{
    for (guint i = 0; i < MAX_PARTICLES; i++) {
        if (s->parts[i].on)
            return TRUE;
    }

    return FALSE;
}

static void draw_particles(cairo_t *cr, const Scene *s, double u)
{
    for (guint i = 0; i < MAX_PARTICLES; i++) {
        const Particle *p = &s->parts[i];

        if (!p->on)
            continue;

        double a = clampd(p->life / (p->max_life * 0.45), 0, 1);

        switch (p->kind) {
        case P_CONFETTI:
            cairo_save(cr);
            cairo_translate(cr, p->x, p->y);
            cairo_rotate(cr, p->rot);
            cairo_scale(cr, 1.0, fabs(cos(p->rot * 1.7)) * 0.8 + 0.2);
            cairo_set_source_rgba(cr, p->r, p->gr, p->b, a);
            cairo_rectangle(cr, -p->size, -p->size * 0.5,
                            p->size * 2, p->size);
            cairo_fill(cr);
            cairo_restore(cr);
            break;

        case P_DROP:
            cairo_set_source_rgba(cr, p->r, p->gr, p->b, a);
            cairo_arc(cr, p->x, p->y, p->size, 0, 2 * G_PI);
            cairo_fill(cr);
            break;

        case P_RING:
            cairo_set_source_rgba(cr, p->r, p->gr, p->b,
                                  a * 0.55);
            cairo_set_line_width(cr, 1.6 * u);
            ellipse(cr, p->x, p->y, p->size, p->size * 0.28);
            cairo_stroke(cr);
            break;

        case P_BUBBLE:
            cairo_set_source_rgba(cr, p->r, p->gr, p->b, a * 0.6);
            cairo_set_line_width(cr, 1.2 * u);
            cairo_arc(cr, p->x, p->y, p->size, 0, 2 * G_PI);
            cairo_stroke(cr);
            break;
        }
    }
}

/* Background ------------------------------------------------------- */

static void draw_sky(cairo_t *cr, const Scene *s, Layout l)
{
    cairo_pattern_t *sky =
        cairo_pattern_create_linear(0, 0, 0, l.hy);

    cairo_pattern_add_color_stop_rgb(sky, 0.00, 0.05, 0.09, 0.24);
    cairo_pattern_add_color_stop_rgb(sky, 0.50, 0.16, 0.27, 0.52);
    cairo_pattern_add_color_stop_rgb(sky, 0.82, 0.80, 0.50, 0.46);
    cairo_pattern_add_color_stop_rgb(sky, 1.00, 0.98, 0.72, 0.38);

    cairo_set_source(cr, sky);
    cairo_rectangle(cr, 0, 0, l.w, l.hy + 2);
    cairo_fill(cr);
    cairo_pattern_destroy(sky);

    /* stars */
    guint32 seed = 7331;

    for (int i = 0; i < 34; i++) {
        seed = seed * 1664525u + 1013904223u;
        double fx = (seed >> 8 & 0xFFFF) / 65535.0;
        seed = seed * 1664525u + 1013904223u;
        double fy = (seed >> 8 & 0xFFFF) / 65535.0;

        double tw = 0.55 + 0.45 * sin(s->t * 1.6 + i * 1.9);
        double r = (0.7 + (i % 3) * 0.45) * l.u;

        cairo_set_source_rgba(cr, 1, 0.97, 0.88,
                              0.75 * tw * (1.0 - fy * 0.9));
        cairo_arc(cr, fx * l.w, 8 * l.u + fy * l.hy * 0.62,
                  r, 0, 2 * G_PI);
        cairo_fill(cr);
    }

    /* sun glow */
    double sx = l.w * 0.75;
    cairo_pattern_t *glow =
        cairo_pattern_create_radial(sx, l.hy, 0, sx, l.hy, 150 * l.u);

    cairo_pattern_add_color_stop_rgba(glow, 0.00, 1.0, 0.90, 0.55, 0.95);
    cairo_pattern_add_color_stop_rgba(glow, 0.20, 1.0, 0.76, 0.40, 0.55);
    cairo_pattern_add_color_stop_rgba(glow, 1.00, 1.0, 0.60, 0.30, 0.0);

    cairo_set_source(cr, glow);
    cairo_rectangle(cr, 0, 0, l.w, l.hy + 2);
    cairo_fill(cr);
    cairo_pattern_destroy(glow);

    cairo_set_source_rgb(cr, 1.0, 0.94, 0.72);
    cairo_arc(cr, sx, l.hy, 30 * l.u, G_PI, 2 * G_PI);
    cairo_fill(cr);
}

static void pyramid(cairo_t *cr, double ax, double base_y,
                    double half, double height)
{
    /* lit face */
    cairo_set_source_rgb(cr, 0.20, 0.22, 0.42);
    cairo_move_to(cr, ax, base_y - height);
    cairo_line_to(cr, ax - half, base_y);
    cairo_line_to(cr, ax, base_y);
    cairo_close_path(cr);
    cairo_fill(cr);

    /* shaded face */
    cairo_set_source_rgb(cr, 0.10, 0.12, 0.28);
    cairo_move_to(cr, ax, base_y - height);
    cairo_line_to(cr, ax, base_y);
    cairo_line_to(cr, ax + half, base_y);
    cairo_close_path(cr);
    cairo_fill(cr);
}

static void draw_skyline(cairo_t *cr, Layout l)
{
    double u = l.u;

    pyramid(cr, l.w * 0.20,       l.hy + 1, 92 * u, 84 * u);
    pyramid(cr, l.w * 0.20 + 118 * u, l.hy + 1, 56 * u, 50 * u);
    pyramid(cr, l.w * 0.20 - 112 * u, l.hy + 1, 40 * u, 36 * u);

    /* river bank */
    cairo_set_source_rgb(cr, 0.07, 0.09, 0.22);
    cairo_rectangle(cr, 0, l.hy - 5 * u, l.w, 7 * u);
    cairo_fill(cr);

    /* palm trees on the right bank */
    for (int i = 0; i < 3; i++) {
        double px = l.w * 0.90 + i * 22 * u - 20 * u;
        double ph = (34 + i * 9) * u;

        cairo_set_source_rgb(cr, 0.07, 0.09, 0.22);
        cairo_set_line_width(cr, 2.2 * u);
        cairo_move_to(cr, px, l.hy - 3 * u);
        cairo_curve_to(cr, px + 3 * u, l.hy - ph * 0.5,
                           px - 2 * u, l.hy - ph * 0.8,
                           px, l.hy - ph);
        cairo_stroke(cr);

        for (int k = -2; k <= 2; k++) {
            cairo_move_to(cr, px, l.hy - ph);
            cairo_curve_to(cr, px + k * 5 * u, l.hy - ph - 9 * u,
                               px + k * 11 * u, l.hy - ph - 5 * u,
                               px + k * 14 * u, l.hy - ph + 6 * u);
            cairo_stroke(cr);
        }
    }
}

static void draw_water(cairo_t *cr, const Scene *s, Layout l)
{
    double u = l.u;

    cairo_pattern_t *water =
        cairo_pattern_create_linear(0, l.hy, 0, l.h);

    cairo_pattern_add_color_stop_rgb(water, 0.0, 0.17, 0.33, 0.50);
    cairo_pattern_add_color_stop_rgb(water, 0.5, 0.08, 0.22, 0.40);
    cairo_pattern_add_color_stop_rgb(water, 1.0, 0.03, 0.10, 0.22);

    cairo_set_source(cr, water);
    cairo_rectangle(cr, 0, l.hy, l.w, l.h - l.hy);
    cairo_fill(cr);
    cairo_pattern_destroy(water);

    /* sun reflection */
    double sx = l.w * 0.75;
    double span = l.h - l.hy;

    for (int k = 0; k < 15; k++) {
        double y = l.hy + 5 * u + k * span / 17.0;
        double wob = 0.55 + 0.45 * sin(s->t * 2.1 + k * 1.3);
        double half = (34 - k * 1.7) * u * wob;

        if (half < 1)
            continue;

        double cx = sx + sin(s->t * 1.2 + k * 1.7) * 7 * u;

        cairo_set_source_rgba(cr, 1.0, 0.82, 0.45,
                              0.55 - k * 0.032);
        cairo_set_line_width(cr, 2.2 * u);
        cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
        cairo_move_to(cr, cx - half, y);
        cairo_line_to(cr, cx + half, y);
        cairo_stroke(cr);
    }

    /* gentle wave lines */
    cairo_set_line_width(cr, 1.2 * u);

    for (int k = 0; k < 6; k++) {
        double y0 = l.hy + (k + 1) * span / 7.5;
        double amp = (1.2 + k * 0.45) * u;

        cairo_set_source_rgba(cr, 0.75, 0.90, 1.0, 0.13);

        for (double x = 0; x <= l.w; x += 8) {
            double y = y0 + sin(x / (46 * u) + s->t * 1.25 + k) * amp;

            if (x == 0)
                cairo_move_to(cr, x, y);
            else
                cairo_line_to(cr, x, y);
        }

        cairo_stroke(cr);
    }
}

/* Ice floe --------------------------------------------------------- */

static void draw_floe(cairo_t *cr, double cx, double cy,
                      double rx, double ry, double thick,
                      int crack_count, double u)
{
    /* the side of the block */
    for (int i = (int)thick; i >= 0; i -= 2) {
        double k = thick > 0 ? i / thick : 0;

        cairo_set_source_rgb(cr,
                             0.62 - 0.40 * k,
                             0.84 - 0.36 * k,
                             0.93 - 0.26 * k);
        ellipse(cr, cx, cy + i, rx, ry);
        cairo_fill(cr);
    }

    /* the top face */
    cairo_pattern_t *top =
        cairo_pattern_create_linear(0, cy - ry, 0, cy + ry);

    cairo_pattern_add_color_stop_rgb(top, 0.0, 0.99, 1.00, 1.00);
    cairo_pattern_add_color_stop_rgb(top, 1.0, 0.80, 0.92, 0.98);

    cairo_set_source(cr, top);
    ellipse(cr, cx, cy, rx, ry);
    cairo_fill(cr);
    cairo_pattern_destroy(top);

    /* sheen */
    cairo_set_source_rgba(cr, 1, 1, 1, 0.65);
    ellipse(cr, cx - rx * 0.30, cy - ry * 0.35, rx * 0.30, ry * 0.18);
    cairo_fill(cr);

    /* cracks */
    if (crack_count > 0) {
        cairo_save(cr);
        ellipse(cr, cx, cy, rx, ry);
        cairo_clip(cr);

        cairo_set_source_rgba(cr, 0.22, 0.45, 0.62, 0.95);
        cairo_set_line_width(cr, 1.7 * u);
        cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
        cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);

        for (int c = 0; c < crack_count && c < 6; c++) {
            const double *p = cracks[c];

            cairo_move_to(cr, cx + p[0] * rx, cy + p[1] * ry);

            for (int k = 1; k < 4; k++)
                cairo_line_to(cr,
                              cx + p[k * 2] * rx,
                              cy + p[k * 2 + 1] * ry);

            cairo_stroke(cr);
        }

        cairo_restore(cr);
    }
}

/* Penguin ---------------------------------------------------------- */

static void draw_penguin(cairo_t *cr, double x, double y, double sc,
                         double tilt, double flap, Mood mood,
                         gboolean blink, double look)
{
    cairo_save(cr);
    cairo_translate(cr, x, y);
    cairo_rotate(cr, tilt);
    cairo_scale(cr, sc, sc);

    /* feet */
    cairo_set_source_rgb(cr, 1.0, 0.62, 0.18);
    ellipse(cr, -13, -1, 12, 5.5);
    cairo_fill(cr);
    ellipse(cr, 13, -1, 12, 5.5);
    cairo_fill(cr);

    /* flippers sit behind the body edge */
    for (int side = -1; side <= 1; side += 2) {
        cairo_save(cr);
        cairo_translate(cr, side * 29, -62);
        cairo_rotate(cr, -side * (0.30 + flap));
        cairo_set_source_rgb(cr, 0.07, 0.10, 0.21);
        ellipse(cr, 0, 21, 7.5, 23);
        cairo_fill(cr);
        cairo_restore(cr);
    }

    /* body */
    cairo_set_source_rgb(cr, 0.09, 0.13, 0.26);
    ellipse(cr, 0, -48, 32, 47);
    cairo_fill(cr);

    /* belly and face patch */
    cairo_set_source_rgb(cr, 0.98, 0.96, 0.90);
    ellipse(cr, 0, -36, 21, 32);
    cairo_fill(cr);
    ellipse(cr, 0, -66, 23, 18);
    cairo_fill(cr);

    /* cheeks */
    double blush = mood == MOOD_HAPPY ? 0.75 : 0.45;
    cairo_set_source_rgba(cr, 1.0, 0.50, 0.50, blush);
    ellipse(cr, -17, -59, 5, 3.2);
    cairo_fill(cr);
    ellipse(cr, 17, -59, 5, 3.2);
    cairo_fill(cr);

    /* eyes */
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_source_rgb(cr, 0.07, 0.09, 0.18);
    cairo_set_line_width(cr, 2.4);

    for (int side = -1; side <= 1; side += 2) {
        double ex = side * 10;
        double ey = -69;

        if (mood == MOOD_DEAD) {
            cairo_move_to(cr, ex - 4, ey - 4);
            cairo_line_to(cr, ex + 4, ey + 4);
            cairo_move_to(cr, ex + 4, ey - 4);
            cairo_line_to(cr, ex - 4, ey + 4);
            cairo_stroke(cr);
        } else if (mood == MOOD_HAPPY) {
            cairo_arc(cr, ex, ey + 2, 4.5, G_PI * 1.1, G_PI * 1.9);
            cairo_stroke(cr);
        } else if (blink) {
            cairo_move_to(cr, ex - 4, ey);
            cairo_line_to(cr, ex + 4, ey);
            cairo_stroke(cr);
        } else {
            cairo_arc(cr, ex + look * 1.6, ey, 4.4, 0, 2 * G_PI);
            cairo_fill(cr);
            cairo_set_source_rgb(cr, 1, 1, 1);
            cairo_arc(cr, ex + look * 1.6 + 1.4, ey - 1.6, 1.5,
                      0, 2 * G_PI);
            cairo_fill(cr);
            cairo_set_source_rgb(cr, 0.07, 0.09, 0.18);
        }

        if (mood == MOOD_WORRIED) {
            cairo_move_to(cr, ex - side * 6, ey - 9.5);
            cairo_line_to(cr, ex + side * 5, ey - 6.5);
            cairo_stroke(cr);
        }
    }

    /* beak */
    cairo_set_source_rgb(cr, 1.0, 0.66, 0.20);

    if (mood == MOOD_HAPPY) {
        cairo_move_to(cr, -7, -61);
        cairo_line_to(cr, 7, -61);
        cairo_line_to(cr, 0, -55);
        cairo_close_path(cr);
        cairo_fill(cr);

        cairo_set_source_rgb(cr, 0.80, 0.30, 0.25);
        cairo_move_to(cr, -5.5, -55.5);
        cairo_line_to(cr, 5.5, -55.5);
        cairo_line_to(cr, 0, -49);
        cairo_close_path(cr);
        cairo_fill(cr);
    } else {
        cairo_move_to(cr, -7, -61);
        cairo_line_to(cr, 7, -61);
        cairo_line_to(cr, 0, -51);
        cairo_close_path(cr);
        cairo_fill(cr);
    }

    /* sweat drop */
    if (mood == MOOD_WORRIED) {
        cairo_set_source_rgba(cr, 0.55, 0.85, 1.0, 0.95);
        cairo_move_to(cr, 30, -86);
        cairo_curve_to(cr, 26, -79, 25, -75, 30, -73);
        cairo_curve_to(cr, 35, -75, 34, -79, 30, -86);
        cairo_fill(cr);
    }

    /* scarf in the gold of the Helwan arch */
    cairo_set_source_rgb(cr, 0.95, 0.72, 0.25);
    cairo_move_to(cr, -27, -53);
    cairo_curve_to(cr, -12, -45, 12, -45, 27, -53);
    cairo_line_to(cr, 28, -46);
    cairo_curve_to(cr, 12, -37, -12, -37, -28, -46);
    cairo_close_path(cr);
    cairo_fill(cr);

    cairo_set_source_rgb(cr, 0.88, 0.52, 0.20);
    cairo_move_to(cr, 14, -43);
    cairo_line_to(cr, 25, -44);
    cairo_line_to(cr, 29, -25);
    cairo_line_to(cr, 19, -24);
    cairo_close_path(cr);
    cairo_fill(cr);

    cairo_restore(cr);
}

/* Hearts showing the attempts that are left ------------------------ */

static void draw_hearts(cairo_t *cr, const Scene *s, Layout l)
{
    guint max = s->max_wrong;

    if (max == 0)
        return;

    guint left = max > s->wrong ? max - s->wrong : 0;

    double size = 7.5 * l.u;
    double step = fmin(24 * l.u, (l.w - 40) / max);

    if (step < size * 2.2)
        size = step / 2.2;

    double x0 = l.cx - step * (max - 1) / 2.0;
    double y = 20 * l.u;

    for (guint i = 0; i < max; i++) {
        double x = x0 + step * i;

        if (i < left) {
            heart_path(cr, x, y, size);
            cairo_set_source_rgb(cr, 1.0, 0.42, 0.48);
            cairo_fill_preserve(cr);
            cairo_set_source_rgba(cr, 1, 1, 1, 0.55);
            cairo_set_line_width(cr, 1.0 * l.u);
            cairo_stroke(cr);
        } else {
            heart_path(cr, x, y, size);
            cairo_set_source_rgba(cr, 1, 1, 1, 0.30);
            cairo_set_line_width(cr, 1.3 * l.u);
            cairo_stroke(cr);
        }
    }
}

/* Whole scene ------------------------------------------------------ */

static gboolean on_draw(GtkWidget *widget, cairo_t *cr, gpointer data)
{
    Scene *s = data;
    Layout l = widget_layout(widget);
    double u = l.u;

    /* rounded frame */
    cairo_save(cr);

    double r = 18;
    cairo_new_sub_path(cr);
    cairo_arc(cr, l.w - r, r, r, -G_PI / 2, 0);
    cairo_arc(cr, l.w - r, l.h - r, r, 0, G_PI / 2);
    cairo_arc(cr, r, l.h - r, r, G_PI / 2, G_PI);
    cairo_arc(cr, r, r, r, G_PI, G_PI * 1.5);
    cairo_close_path(cr);
    cairo_clip(cr);

    draw_sky(cr, s, l);
    draw_skyline(cr, l);
    draw_water(cr, s, l);

    /* floe geometry */
    double bob = s->animations ? sin(s->t * 1.5) * 2.0 * u : 0;
    double rx = 126 * u * s->floe;
    double ry = 24 * u * pow(s->floe, 0.7);
    double thick = 15 * u * pow(s->floe, 0.5);
    double fy = l.floe_y + bob + s->shake * 2.5 * u;

    int crack_count = 0;

    if (s->wrong > 0 && s->max_wrong > 0)
        crack_count = (int)ceil(6.0 * s->wrong / s->max_wrong);

    /* shadow and rings on the water */
    cairo_set_source_rgba(cr, 0.02, 0.06, 0.15, 0.35);
    ellipse(cr, l.cx, fy + thick + 5 * u, rx * 1.06, ry * 1.25);
    cairo_fill(cr);

    cairo_set_line_width(cr, 1.3 * u);
    for (int i = 0; i < 2; i++) {
        double ph = s->animations ? sin(s->t * 1.4 + i * 2.0) : 0;
        cairo_set_source_rgba(cr, 0.85, 0.95, 1.0, 0.22 - i * 0.07);
        ellipse(cr, l.cx, fy + thick + 4 * u,
                rx * (1.18 + i * 0.16) + ph * 3 * u,
                ry * (1.55 + i * 0.4));
        cairo_stroke(cr);
    }

    /* the floe: whole, or two halves drifting apart */
    if (s->mode == MODE_LOSE) {
        double p = clampd((s->mode_t - 0.15) / 1.0, 0, 1);
        double ease = p * p * (3 - 2 * p);

        for (int side = -1; side <= 1; side += 2) {
            cairo_save(cr);
            cairo_translate(cr, l.cx, fy);
            cairo_rotate(cr, side * ease * 0.16);
            cairo_translate(cr, side * ease * 30 * u, ease * 9 * u);
            cairo_translate(cr, -l.cx, -fy);

            if (side < 0)
                cairo_rectangle(cr, 0, 0, l.cx, l.h);
            else
                cairo_rectangle(cr, l.cx, 0, l.w - l.cx, l.h);

            cairo_clip(cr);
            draw_floe(cr, l.cx, fy, rx, ry, thick, 6, u);
            cairo_restore(cr);
        }
    } else {
        draw_floe(cr, l.cx, fy, rx, ry, thick, crack_count, u);
    }

    /* penguin */
    double px = l.cx;
    double py = fy;
    double tilt = s->animations ? sin(s->t * 1.7) * 0.03 : 0;
    double flap = 0.05;
    Mood mood = MOOD_NORMAL;

    if (s->max_wrong > 0 && s->wrong * 2 >= s->max_wrong)
        mood = MOOD_WORRIED;

    if (s->shake > 0) {
        px += sin(s->t * 48) * 5.5 * u * s->shake;
        tilt += sin(s->t * 41) * 0.06 * s->shake;
        flap = 0.45 + sin(s->t * 30) * 0.2 * s->shake;
    }

    if (s->hop < 1)
        py -= sin(G_PI * s->hop) * 15 * u;

    if (s->intro < 1) {
        double e = ease_out_bounce(s->intro);
        py -= (1.0 - e) * 150 * u;
    }

    if (s->mode == MODE_WIN) {
        mood = MOOD_HAPPY;
        py -= fabs(sin(s->mode_t * 7.5)) * 24 * u;
        flap = 1.9 + sin(s->t * 16) * 0.35;
        tilt = sin(s->mode_t * 7.5) * 0.07;
    }

    gboolean show_penguin = TRUE;

    if (s->mode == MODE_LOSE) {
        mood = MOOD_DEAD;
        py += s->fall_y * u;
        flap = 1.2 + sin(s->t * 22) * 0.4;

        if (s->mode_t < 0.5)
            px += sin(s->t * 52) * 4 * u;

        tilt += s->fall_y > 0 ? sin(s->t * 6) * 0.12 : 0;
    }

    if (show_penguin) {
        double breathe = s->animations ? 1.0 + sin(s->t * 2.4) * 0.012 : 1.0;
        gboolean blink = s->animations && fmod(s->t, 3.7) < 0.12;
        double look = s->animations ? sin(s->t * 0.7) : 0;

        /* soft shadow on the ice */
        if (s->mode != MODE_LOSE) {
            cairo_set_source_rgba(cr, 0.15, 0.30, 0.45, 0.22);
            ellipse(cr, l.cx, fy + 1 * u, 34 * u, 6 * u);
            cairo_fill(cr);
        }

        cairo_save(cr);

        if (s->mode == MODE_LOSE) {
            /* hide the part that sank below the surface */
            cairo_rectangle(cr, 0, 0, l.w, fy + 12 * u);
            cairo_clip(cr);
        }

        draw_penguin(cr, px, py, u * 0.98 * breathe,
                     tilt, flap, mood, blink, look);
        cairo_restore(cr);
    }

    draw_particles(cr, s, u);
    draw_hearts(cr, s, l);

    cairo_restore(cr);

    return FALSE;
}

/* Animation clock -------------------------------------------------- */

static gboolean scene_is_busy(const Scene *s)
{
    return particles_active(s) ||
           s->mode != MODE_IDLE ||
           s->shake > 0 ||
           s->hop < 1 ||
           s->intro < 1 ||
           fabs(s->floe - s->floe_target) > 0.002;
}

static gboolean on_tick(GtkWidget *widget,
                        GdkFrameClock *clock,
                        gpointer data)
{
    Scene *s = data;
    gint64 now = gdk_frame_clock_get_frame_time(clock);
    double dt = s->last_us ? (now - s->last_us) / 1e6 : 0.0;

    s->last_us = now;
    dt = clampd(dt, 0, 0.05);

    if (!s->animations && !scene_is_busy(s))
        return G_SOURCE_CONTINUE;

    Layout l = widget_layout(widget);

    s->t += dt;
    s->mode_t += dt;

    s->floe += (s->floe_target - s->floe) * (1.0 - exp(-dt * 5.0));

    if (s->shake > 0)
        s->shake = fmax(0, s->shake - dt * 2.2);

    if (s->hop < 1)
        s->hop = fmin(1, s->hop + dt / 0.35);

    if (s->intro < 1)
        s->intro = fmin(1, s->intro + dt / 0.75);

    if (s->mode == MODE_LOSE && s->mode_t > 0.55) {
        if (!s->splashed) {
            s->fall_v += 1000 * dt;
            s->fall_y += s->fall_v * dt;

            if (s->fall_y > 14) {
                s->splashed = TRUE;
                spawn_splash(s, l, l.cx, l.floe_y + 8 * l.u);
            }
        } else {
            s->fall_v *= (1.0 - fmin(1, 3.0 * dt));
            s->fall_y += s->fall_v * dt + 8 * dt;
        }
    }

    update_particles(s, dt);
    gtk_widget_queue_draw(widget);

    return G_SOURCE_CONTINUE;
}

/* Public API ------------------------------------------------------- */

GtkWidget *scene_new(void)
{
    GtkWidget *area = gtk_drawing_area_new();
    Scene *s = g_new0(Scene, 1);

    s->max_wrong = 6;
    s->floe = 0.4;
    s->floe_target = 1.0;
    s->hop = 1;
    s->intro = 0;
    s->mode = MODE_IDLE;

    GtkSettings *settings = gtk_settings_get_default();
    gboolean anim = TRUE;

    if (settings)
        g_object_get(settings, "gtk-enable-animations", &anim, NULL);

    s->animations = anim;

    gtk_widget_set_size_request(area, 420, 190);
    gtk_widget_set_hexpand(area, TRUE);
    gtk_widget_set_vexpand(area, TRUE);
    gtk_widget_set_name(area, "scene");

    g_object_set_data_full(G_OBJECT(area), "scene", s, g_free);

    g_signal_connect(area, "draw", G_CALLBACK(on_draw), s);
    gtk_widget_add_tick_callback(area, on_tick, s, NULL);

    return area;
}

void scene_set_progress(GtkWidget *scene, guint wrong, guint max_wrong)
{
    Scene *s = g_object_get_data(G_OBJECT(scene), "scene");

    if (!s || max_wrong == 0)
        return;

    s->wrong = wrong;
    s->max_wrong = max_wrong;
    s->floe_target =
        0.40 + 0.60 * (1.0 - (double)MIN(wrong, max_wrong) / max_wrong);

    gtk_widget_queue_draw(scene);
}

void scene_trigger(GtkWidget *scene, SceneEvent event)
{
    Scene *s = g_object_get_data(G_OBJECT(scene), "scene");

    if (!s)
        return;

    Layout l = widget_layout(scene);

    switch (event) {
    case SCENE_EVENT_NEW_ROUND:
        s->mode = MODE_IDLE;
        s->mode_t = 0;
        s->intro = 0;
        s->hop = 1;
        s->shake = 0;
        s->fall_y = 0;
        s->fall_v = 0;
        s->splashed = FALSE;
        break;

    case SCENE_EVENT_HIT:
        s->hop = 0;
        break;

    case SCENE_EVENT_MISS:
        s->shake = 1;
        break;

    case SCENE_EVENT_WIN:
        s->mode = MODE_WIN;
        s->mode_t = 0;
        s->hop = 1;
        spawn_confetti(s, l);
        break;

    case SCENE_EVENT_LOSE:
        s->mode = MODE_LOSE;
        s->mode_t = 0;
        s->shake = 1;
        s->fall_y = 0;
        s->fall_v = 0;
        s->splashed = FALSE;
        break;
    }

    gtk_widget_queue_draw(scene);
}
