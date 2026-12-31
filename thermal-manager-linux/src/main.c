/*
 * Thermal Manager v0.3.0 — Linux Edition (C + GTK3 + Cairo)
 */

#include <gtk/gtk.h>
#include <cairo.h>
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "campfire.h"
#include "i18n.h"
#ifdef USE_APPINDICATOR
#include <libayatana-appindicator/app-indicator.h>
#endif

#define MAX_SENSORS 16

typedef struct {
    char label[64];
    float temp_c;
} Sensor;

typedef struct {
    int lang_idx;
    int dark_mode;
    int animate;
    int shutdown_enabled;
    int dry_run;
    int use_mock;
    int quitting;
    double warn_c;
    double crit_c;
    double danger_c;
    int danger_ticks;
    int countdown_s;
    double peak_c;
    int sensor_count;
    Sensor sensors[MAX_SENSORS];
    FireSim fire;

    GtkWidget *window;
    GtkWidget *notebook;
    GtkWidget *lbl_tab_mon;
    GtkWidget *lbl_tab_set;
    GtkWidget *canvas;
    GtkWidget *lbl_status;
    GtkWidget *list_box;
    GtkWidget *lbl_no_sensors;
    GtkWidget *sensor_labels[MAX_SENSORS];
    GtkWidget *lbl_countdown;
    GtkWidget *btn_cancel_sd;

    GtkWidget *lbl_lang;
    GtkWidget *combo_lang;
    GtkWidget *chk_dark;
    GtkWidget *chk_anim;
    GtkWidget *lbl_warn;
    GtkWidget *spin_warn;
    GtkWidget *lbl_crit;
    GtkWidget *spin_crit;
    GtkWidget *lbl_danger;
    GtkWidget *spin_danger;
    GtkWidget *chk_shutdown;
    GtkWidget *chk_dryrun;
    GtkWidget *lbl_tray_hint;
    GtkWidget *btn_quit;

#ifdef USE_APPINDICATOR
    AppIndicator *indicator;
    GtkWidget *im_open;
    GtkWidget *im_quit;
    int tray_frame;
#else
    GtkStatusIcon *tray_icon;
#endif
} App;

static App g;

static const LocaleEntry *L(void) {
    if (g.lang_idx < 0 || g.lang_idx >= LOCALE_COUNT) return &LOCALES[0];
    return &LOCALES[g.lang_idx];
}

static int read_int_file(const char *path, long *out) {
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    int ok = (fscanf(f, "%ld", out) == 1);
    fclose(f);
    return ok;
}

static void read_str_file(const char *path, char *buf, size_t len) {
    buf[0] = '\0';
    FILE *f = fopen(path, "r");
    if (!f) return;
    if (fgets(buf, (int)len, f)) buf[strcspn(buf, "\r\n")] = '\0';
    fclose(f);
}

static void read_linux_sensors(void) {
    static float sim_t = 0.0f;
    g.sensor_count = 0;

    if (g.use_mock) {
        sim_t += 0.22f;
        float w = sinf(sim_t);
        snprintf(g.sensors[0].label, 64, "CPU Package"); g.sensors[0].temp_c = 64.0f + w * 26.0f;
        snprintf(g.sensors[1].label, 64, "GPU Core");    g.sensors[1].temp_c = 56.0f + cosf(sim_t) * 18.0f;
        snprintf(g.sensors[2].label, 64, "NVMe SSD");    g.sensors[2].temp_c = 42.0f + w * 6.0f;
        g.sensor_count = 3;
    } else {
        DIR *dir = opendir("/sys/class/thermal");
        if (dir) {
            struct dirent *ent;
            while ((ent = readdir(dir)) != NULL && g.sensor_count < MAX_SENSORS) {
                if (strncmp(ent->d_name, "thermal_zone", 12) == 0) {
                    char tp[512], np[512], name[64];
                    long raw = 0;
                    snprintf(tp, sizeof(tp), "/sys/class/thermal/%s/temp", ent->d_name);
                    snprintf(np, sizeof(np), "/sys/class/thermal/%s/type", ent->d_name);
                    if (read_int_file(tp, &raw) && raw > 0 && raw < 150000) {
                        read_str_file(np, name, sizeof(name));
                        snprintf(g.sensors[g.sensor_count].label, 64, "%.63s",
                                 name[0] ? name : ent->d_name);
                        g.sensors[g.sensor_count].temp_c = (float)raw / 1000.0f;
                        g.sensor_count++;
                    }
                }
            }
            closedir(dir);
        }
    }

    g.peak_c = 0.0;
    for (int i = 0; i < g.sensor_count; ++i) {
        if (g.sensors[i].temp_c > g.peak_c) g.peak_c = g.sensors[i].temp_c;
    }
    if (g.sensor_count == 0) g.peak_c = 35.0;
}

static GtkCssProvider *g_css_provider = NULL;
static void apply_theme(void) {
    GtkSettings *settings = gtk_settings_get_default();
    if (settings) {
        g_object_set(settings, "gtk-application-prefer-dark-theme", g.dark_mode ? TRUE : FALSE, NULL);
    }
    if (!g_css_provider) {
        g_css_provider = gtk_css_provider_new();
        gtk_style_context_add_provider_for_screen(
            gdk_screen_get_default(),
            GTK_STYLE_PROVIDER(g_css_provider),
            GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
        );
    }
    const char *css = g.dark_mode
        ? "window, notebook, notebook stack { background-color: #0F172A; color: #E2E8F0; }"
          "notebook header { background-color: #1E293B; border-color: #334155; }"
          "notebook tab { background-color: #1E293B; color: #94A3B8; padding: 6px 14px; }"
          "notebook tab:checked { background-color: #0F172A; color: #38BDF8; border-bottom: 2px solid #38BDF8; }"
          "button { background-color: #1E293B; color: #E2E8F0; border: 1px solid #334155; }"
          "checkbutton, label { color: #E2E8F0; }"
        : "window, notebook, notebook stack { background-color: #F1F5F9; color: #0F172A; }"
          "notebook tab:checked { color: #0284C7; }";
    gtk_css_provider_load_from_data(g_css_provider, css, -1, NULL);
}

static void update_monitor_status(void) {
    const LocaleEntry *loc = L();
    const char *st = (g.peak_c >= g.danger_c) ? loc->st_danger
                   : (g.peak_c >= g.crit_c)   ? loc->st_critical
                   : (g.peak_c >= g.warn_c)   ? loc->st_warning
                   : loc->st_normal;
    char sbuf[256];
    snprintf(sbuf, sizeof(sbuf), "%s: %s", loc->lbl_status, st);
    gtk_label_set_text(GTK_LABEL(g.lbl_status), sbuf);
}

static void update_sensor_list(void) {
    const LocaleEntry *loc = L();
    if (g.sensor_count == 0) {
        gtk_label_set_text(GTK_LABEL(g.lbl_no_sensors), loc->no_sensors);
        gtk_widget_show(g.lbl_no_sensors);
        for (int i = 0; i < MAX_SENSORS; ++i) {
            gtk_widget_hide(g.sensor_labels[i]);
        }
    } else {
        gtk_widget_hide(g.lbl_no_sensors);
        for (int i = 0; i < MAX_SENSORS; ++i) {
            if (i < g.sensor_count) {
                char row[192];
                snprintf(row, sizeof(row), "%s   \u2014   %.1f\u00B0C",
                         g.sensors[i].label, g.sensors[i].temp_c);
                gtk_label_set_text(GTK_LABEL(g.sensor_labels[i]), row);
                gtk_widget_show(g.sensor_labels[i]);
            } else {
                gtk_widget_hide(g.sensor_labels[i]);
            }
        }
    }
}

static void refresh_texts(void) {
    const LocaleEntry *loc = L();
    gtk_label_set_text(GTK_LABEL(g.lbl_tab_mon), loc->tab_monitor);
    gtk_label_set_text(GTK_LABEL(g.lbl_tab_set), loc->tab_settings);
    gtk_label_set_text(GTK_LABEL(g.lbl_lang), loc->lbl_lang);
    gtk_button_set_label(GTK_BUTTON(g.chk_dark), loc->lbl_dark);
    gtk_button_set_label(GTK_BUTTON(g.chk_anim), loc->lbl_anim);
    gtk_label_set_text(GTK_LABEL(g.lbl_warn), loc->lbl_warn_lim);
    gtk_label_set_text(GTK_LABEL(g.lbl_crit), loc->lbl_crit_lim);
    gtk_label_set_text(GTK_LABEL(g.lbl_danger), loc->lbl_danger_lim);
    gtk_button_set_label(GTK_BUTTON(g.chk_shutdown), loc->lbl_shutdown);
    gtk_button_set_label(GTK_BUTTON(g.chk_dryrun), loc->lbl_dryrun);
    gtk_label_set_text(GTK_LABEL(g.lbl_tray_hint), loc->lbl_tray_hint);
    gtk_button_set_label(GTK_BUTTON(g.btn_cancel_sd), loc->btn_cancel_sd);
    gtk_button_set_label(GTK_BUTTON(g.btn_quit), loc->menu_quit);
#ifdef USE_APPINDICATOR
    if (g.im_open) gtk_menu_item_set_label(GTK_MENU_ITEM(g.im_open), loc->menu_open);
    if (g.im_quit) gtk_menu_item_set_label(GTK_MENU_ITEM(g.im_quit), loc->menu_quit);
#endif
    update_monitor_status();
    update_sensor_list();
}

static gboolean on_draw_canvas(GtkWidget *w, cairo_t *cr, gpointer d) {
    (void)d;
    int width = gtk_widget_get_allocated_width(w);
    int height = gtk_widget_get_allocated_height(w);
    fire_draw_cairo(cr, &g.fire, width, height, g.peak_c,
                    g.warn_c, g.crit_c, g.danger_c, g.dark_mode, 1);
    return FALSE;
}

static void update_tray_icon(void) {
#ifdef USE_APPINDICATOR
    if (!g.indicator) return;
    char tray_dir[128], name[32], path[256], lbl[32];
    const char *rt = g_get_user_runtime_dir();
    if (rt && rt[0] != '\0') {
        snprintf(tray_dir, sizeof(tray_dir), "%s/tm-tray", rt);
    } else {
        snprintf(tray_dir, sizeof(tray_dir), "/tmp/tm-tray-%lu", (unsigned long)getuid());
    }
    g_mkdir_with_parents(tray_dir, 0700);

    g.tray_frame = (g.tray_frame + 1) % 6;
    snprintf(name, sizeof(name), "tm_fire_%d", g.tray_frame);
    snprintf(path, sizeof(path), "%s/%s.png", tray_dir, name);
    GdkPixbuf *pb = fire_render_tray_pixbuf(&g.fire, 32, g.peak_c, g.warn_c, g.crit_c, g.danger_c);
    if (pb) {
        gdk_pixbuf_save(pb, path, "png", NULL, NULL);
        g_object_unref(pb);
        app_indicator_set_icon_theme_path(g.indicator, tray_dir);
        app_indicator_set_icon_full(g.indicator, name, "Thermal Manager");
    }
    snprintf(lbl, sizeof(lbl), " %.0f\u00B0C", g.peak_c);
    app_indicator_set_label(g.indicator, lbl, " 99\u00B0C");
#else
    if (!g.tray_icon) return;
    GdkPixbuf *pb = fire_render_tray_pixbuf(&g.fire, 32, g.peak_c, g.warn_c, g.crit_c, g.danger_c);
    if (pb) {
        gtk_status_icon_set_from_pixbuf(g.tray_icon, pb);
        g_object_unref(pb);
    }
    char tip[96];
    snprintf(tip, sizeof(tip), "Thermal Manager \u2014 %.1f\u00B0C", g.peak_c);
    gtk_status_icon_set_tooltip_text(g.tray_icon, tip);
#endif
}

static gboolean on_tick(gpointer d) {
    (void)d;
    static int tick = 0;
    tick++;

    double heat = (g.peak_c - 28.0) / 68.0;
    if (heat < 0.16) heat = 0.16;
    if (heat > 1.0)  heat = 1.0;

    fire_sim_step(&g.fire, 0.065, heat, g.animate);

    if (tick % 16 == 0) {
        read_linux_sensors();
        if (g.shutdown_enabled && g.peak_c >= g.danger_c) {
            g.danger_ticks++;
            if (g.danger_ticks >= 10 && g.countdown_s < 0) g.countdown_s = 15;
        } else {
            g.danger_ticks = 0;
        }
        if (g.countdown_s > 0) {
            g.countdown_s--;
        } else if (g.countdown_s == 0) {
            g.countdown_s = -1;
            if (!g.dry_run && g.shutdown_enabled) {
                int rc = system("shutdown -h now");
                (void)rc;
            }
        }
        if (g.countdown_s >= 0) {
            char cb[128];
            snprintf(cb, sizeof(cb), "%s: %d s",
                     g.dry_run ? L()->lbl_dry_prefix : L()->lbl_sd_prefix, g.countdown_s);
            gtk_label_set_text(GTK_LABEL(g.lbl_countdown), cb);
            gtk_widget_show(g.btn_cancel_sd);
        } else {
            gtk_label_set_text(GTK_LABEL(g.lbl_countdown), "");
            gtk_widget_hide(g.btn_cancel_sd);
        }
        update_monitor_status();
        update_sensor_list();
    }

    if (tick % 2 == 0) update_tray_icon();
    if (gtk_widget_get_visible(g.window)) gtk_widget_queue_draw(g.canvas);
    return G_SOURCE_CONTINUE;
}

/* Clicking window X minimizes to system tray instead of exiting */
static gboolean on_delete_event(GtkWidget *w, GdkEvent *e, gpointer d) {
    (void)e; (void)d;
    if (!g.quitting) {
        gtk_widget_hide(w);
        return TRUE;
    }
    return FALSE;
}

static void on_menu_open(GtkMenuItem *mi, gpointer d) {
    (void)mi; (void)d;
    gtk_widget_show(g.window);
    if (g.countdown_s < 0) gtk_widget_hide(g.btn_cancel_sd);
    gtk_window_present(GTK_WINDOW(g.window));
}

static void on_menu_quit(GtkWidget *w, gpointer d) {
    (void)w; (void)d;
    g.quitting = 1;
    gtk_main_quit();
}

#ifndef USE_APPINDICATOR
static void on_tray_activate(GtkStatusIcon *ic, gpointer d) {
    (void)ic; (void)d;
    if (gtk_widget_get_visible(g.window)) {
        gtk_widget_hide(g.window);
    } else {
        gtk_widget_show(g.window);
        if (g.countdown_s < 0) gtk_widget_hide(g.btn_cancel_sd);
        gtk_window_present(GTK_WINDOW(g.window));
    }
}

static void on_tray_popup(GtkStatusIcon *ic, guint btn, guint time, gpointer d) {
    (void)ic; (void)d;
    GtkWidget *menu = gtk_menu_new();
    GtkWidget *m_open = gtk_menu_item_new_with_label(L()->menu_open);
    GtkWidget *m_quit = gtk_menu_item_new_with_label(L()->menu_quit);
    g_signal_connect(m_open, "activate", G_CALLBACK(on_menu_open), NULL);
    g_signal_connect(m_quit, "activate", G_CALLBACK(on_menu_quit), NULL);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), m_open);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), m_quit);
    gtk_widget_show_all(menu);
    gtk_menu_popup(GTK_MENU(menu), NULL, NULL, gtk_status_icon_position_menu, ic, btn, time);
}
#endif

static void on_lang_changed(GtkComboBox *cb, gpointer d) {
    (void)d;
    g.lang_idx = gtk_combo_box_get_active(cb);
    refresh_texts();
}

static void on_toggle_dark(GtkToggleButton *b, gpointer d) {
    (void)d;
    g.dark_mode = gtk_toggle_button_get_active(b);
    apply_theme();
    gtk_widget_queue_draw(g.canvas);
}

static void on_toggle_anim(GtkToggleButton *b, gpointer d) {
    (void)d;
    g.animate = gtk_toggle_button_get_active(b);
}

static void on_toggle_sd(GtkToggleButton *b, gpointer d) {
    (void)d;
    g.shutdown_enabled = gtk_toggle_button_get_active(b);
    if (!g.shutdown_enabled) {
        g.countdown_s = -1;
        g.danger_ticks = 0;
        if (g.lbl_countdown) gtk_label_set_text(GTK_LABEL(g.lbl_countdown), "");
        if (g.btn_cancel_sd) gtk_widget_hide(g.btn_cancel_sd);
    }
}

static void on_toggle_dry(GtkToggleButton *b, gpointer d) {
    (void)d;
    g.dry_run = gtk_toggle_button_get_active(b);
}

static void on_warn_changed(GtkSpinButton *s, gpointer d) {
    (void)d;
    g.warn_c = gtk_spin_button_get_value(s);
    update_monitor_status();
}

static void on_crit_changed(GtkSpinButton *s, gpointer d) {
    (void)d;
    g.crit_c = gtk_spin_button_get_value(s);
    update_monitor_status();
}

static void on_danger_changed(GtkSpinButton *s, gpointer d) {
    (void)d;
    g.danger_c = gtk_spin_button_get_value(s);
    update_monitor_status();
}

static void on_cancel_sd(GtkButton *b, gpointer d) {
    (void)b; (void)d;
    g.countdown_s = -1;
    g.danger_ticks = 0;
    gtk_widget_hide(g.btn_cancel_sd);
    gtk_label_set_text(GTK_LABEL(g.lbl_countdown), "");
}

int main(int argc, char **argv) {
    srand((unsigned int)time(NULL));
    memset(&g, 0, sizeof(g));
    g.lang_idx = 0; /* Türkçe */
    g.dark_mode = 1;
    g.animate = 1;
    g.shutdown_enabled = 0;
    g.dry_run = 1;
    g.warn_c = 70.0;
    g.crit_c = 85.0;
    g.danger_c = 95.0;
    g.countdown_s = -1;
    g.peak_c = 36.0;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--mock") == 0) g.use_mock = 1;
    }

    fire_sim_init(&g.fire);
    gtk_init(&argc, &argv);
    apply_theme();

    g.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(g.window), "Thermal Manager v0.3.0");
    gtk_window_set_default_size(GTK_WINDOW(g.window), 390, 490);
    gtk_container_set_border_width(GTK_CONTAINER(g.window), 10);
    g_signal_connect(g.window, "delete-event", G_CALLBACK(on_delete_event), NULL);

    g.notebook = gtk_notebook_new();
    gtk_container_add(GTK_CONTAINER(g.window), g.notebook);

    /* ---- Tab 1: Monitor ---- */
    GtkWidget *mon_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(mon_box), 10);

    g.canvas = gtk_drawing_area_new();
    gtk_widget_set_size_request(g.canvas, -1, 195);
    g_signal_connect(g.canvas, "draw", G_CALLBACK(on_draw_canvas), NULL);
    gtk_box_pack_start(GTK_BOX(mon_box), g.canvas, FALSE, FALSE, 0);

    g.lbl_status = gtk_label_new("");
    gtk_box_pack_start(GTK_BOX(mon_box), g.lbl_status, FALSE, FALSE, 0);

    g.list_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    g.lbl_no_sensors = gtk_label_new("");
    gtk_box_pack_start(GTK_BOX(g.list_box), g.lbl_no_sensors, FALSE, FALSE, 0);
    for (int i = 0; i < MAX_SENSORS; ++i) {
        g.sensor_labels[i] = gtk_label_new("");
        gtk_widget_set_halign(g.sensor_labels[i], GTK_ALIGN_START);
        gtk_box_pack_start(GTK_BOX(g.list_box), g.sensor_labels[i], FALSE, FALSE, 0);
    }
    gtk_box_pack_start(GTK_BOX(mon_box), g.list_box, TRUE, TRUE, 0);

    g.lbl_countdown = gtk_label_new("");
    gtk_box_pack_start(GTK_BOX(mon_box), g.lbl_countdown, FALSE, FALSE, 0);

    g.btn_cancel_sd = gtk_button_new();
    g_signal_connect(g.btn_cancel_sd, "clicked", G_CALLBACK(on_cancel_sd), NULL);
    gtk_box_pack_start(GTK_BOX(mon_box), g.btn_cancel_sd, FALSE, FALSE, 0);

    g.lbl_tab_mon = gtk_label_new("");
    gtk_notebook_append_page(GTK_NOTEBOOK(g.notebook), mon_box, g.lbl_tab_mon);

    /* ---- Tab 2: Settings ---- */
    GtkWidget *set_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(set_box), 12);

    GtkWidget *lang_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    g.lbl_lang = gtk_label_new("");
    g.combo_lang = gtk_combo_box_text_new();
    for (int i = 0; i < LOCALE_COUNT; ++i) {
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(g.combo_lang), LOCALES[i].name);
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(g.combo_lang), g.lang_idx);
    g_signal_connect(g.combo_lang, "changed", G_CALLBACK(on_lang_changed), NULL);
    gtk_box_pack_start(GTK_BOX(lang_row), g.lbl_lang, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(lang_row), g.combo_lang, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(set_box), lang_row, FALSE, FALSE, 0);

    g.chk_dark = gtk_check_button_new();
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(g.chk_dark), TRUE);
    g_signal_connect(g.chk_dark, "toggled", G_CALLBACK(on_toggle_dark), NULL);
    gtk_box_pack_start(GTK_BOX(set_box), g.chk_dark, FALSE, FALSE, 0);

    g.chk_anim = gtk_check_button_new();
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(g.chk_anim), TRUE);
    g_signal_connect(g.chk_anim, "toggled", G_CALLBACK(on_toggle_anim), NULL);
    gtk_box_pack_start(GTK_BOX(set_box), g.chk_anim, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(set_box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 4);

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 10);

    g.lbl_warn = gtk_label_new("");
    gtk_widget_set_halign(g.lbl_warn, GTK_ALIGN_START);
    g.spin_warn = gtk_spin_button_new_with_range(40, 100, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(g.spin_warn), g.warn_c);
    g_signal_connect(g.spin_warn, "value-changed", G_CALLBACK(on_warn_changed), NULL);
    gtk_grid_attach(GTK_GRID(grid), g.lbl_warn, 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), g.spin_warn, 1, 0, 1, 1);

    g.lbl_crit = gtk_label_new("");
    gtk_widget_set_halign(g.lbl_crit, GTK_ALIGN_START);
    g.spin_crit = gtk_spin_button_new_with_range(50, 110, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(g.spin_crit), g.crit_c);
    g_signal_connect(g.spin_crit, "value-changed", G_CALLBACK(on_crit_changed), NULL);
    gtk_grid_attach(GTK_GRID(grid), g.lbl_crit, 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), g.spin_crit, 1, 1, 1, 1);

    g.lbl_danger = gtk_label_new("");
    gtk_widget_set_halign(g.lbl_danger, GTK_ALIGN_START);
    g.spin_danger = gtk_spin_button_new_with_range(60, 120, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(g.spin_danger), g.danger_c);
    g_signal_connect(g.spin_danger, "value-changed", G_CALLBACK(on_danger_changed), NULL);
    gtk_grid_attach(GTK_GRID(grid), g.lbl_danger, 0, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), g.spin_danger, 1, 2, 1, 1);
    gtk_box_pack_start(GTK_BOX(set_box), grid, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(set_box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL), FALSE, FALSE, 4);

    g.chk_shutdown = gtk_check_button_new();
    g_signal_connect(g.chk_shutdown, "toggled", G_CALLBACK(on_toggle_sd), NULL);
    gtk_box_pack_start(GTK_BOX(set_box), g.chk_shutdown, FALSE, FALSE, 0);

    g.chk_dryrun = gtk_check_button_new();
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(g.chk_dryrun), TRUE);
    g_signal_connect(g.chk_dryrun, "toggled", G_CALLBACK(on_toggle_dry), NULL);
    gtk_box_pack_start(GTK_BOX(set_box), g.chk_dryrun, FALSE, FALSE, 0);

    g.lbl_tray_hint = gtk_label_new("");
    gtk_widget_set_halign(g.lbl_tray_hint, GTK_ALIGN_START);
    gtk_box_pack_end(GTK_BOX(set_box), g.lbl_tray_hint, FALSE, FALSE, 0);

    g.btn_quit = gtk_button_new();
    g_signal_connect(g.btn_quit, "clicked", G_CALLBACK(on_menu_quit), NULL);
    gtk_box_pack_end(GTK_BOX(set_box), g.btn_quit, FALSE, FALSE, 4);

    g.lbl_tab_set = gtk_label_new("");
    gtk_notebook_append_page(GTK_NOTEBOOK(g.notebook), set_box, g.lbl_tab_set);

    /* ---- Live Animated System Tray Icon ---- */
#ifdef USE_APPINDICATOR
    g.indicator = app_indicator_new("thermal-manager", "tm_fire_0",
                                    APP_INDICATOR_CATEGORY_HARDWARE);
    app_indicator_set_status(g.indicator, APP_INDICATOR_STATUS_ACTIVE);
    GtkWidget *ind_menu = gtk_menu_new();
    g.im_open = gtk_menu_item_new_with_label(L()->menu_open);
    g.im_quit = gtk_menu_item_new_with_label(L()->menu_quit);
    g_signal_connect(g.im_open, "activate", G_CALLBACK(on_menu_open), NULL);
    g_signal_connect(g.im_quit, "activate", G_CALLBACK(on_menu_quit), NULL);
    gtk_menu_shell_append(GTK_MENU_SHELL(ind_menu), g.im_open);
    gtk_menu_shell_append(GTK_MENU_SHELL(ind_menu), gtk_separator_menu_item_new());
    gtk_menu_shell_append(GTK_MENU_SHELL(ind_menu), g.im_quit);
    gtk_widget_show_all(ind_menu);
    app_indicator_set_menu(g.indicator, GTK_MENU(ind_menu));
#else
    g.tray_icon = gtk_status_icon_new();
    g_signal_connect(g.tray_icon, "activate", G_CALLBACK(on_tray_activate), NULL);
    g_signal_connect(g.tray_icon, "popup-menu", G_CALLBACK(on_tray_popup), NULL);
#endif
    update_tray_icon();

    read_linux_sensors();
    refresh_texts();
    gtk_widget_show_all(g.window);
    gtk_widget_hide(g.btn_cancel_sd);
    update_sensor_list();

    g_timeout_add(65, on_tick, NULL);
    gtk_main();
    return 0;
}
