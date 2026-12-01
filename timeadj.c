/*
 * System clock adjustment GUI tool (non-blocking async helper execution).
 */

#define _GNU_SOURCE
#include <glib-unix.h>
#include <gtk/gtk.h>
#include <stdio.h>
#include <stdlib.h>

#ifndef ADJTIMEX
#define ADJTIMEX "/usr/local/bin/timeadjx"
#endif

static int offset_tenths = 0; /* Integer tenths of a second to avoid float drift */
static gboolean ntp_enabled = TRUE;
static gboolean resetting = FALSE;
static gboolean running = TRUE;
static int active_children = 0;

static GtkWidget *adj_value_label = NULL;
static GtkWidget *button_auto = NULL;
static GtkWidget *button_down = NULL;
static GtkWidget *button_up = NULL;

typedef void (*ChildDoneCallback)(void);

static void update_ui(void) {
  char buf[32];
  snprintf(buf, sizeof(buf), "%.1f s", offset_tenths / 10.0);
  gtk_label_set_text(GTK_LABEL(adj_value_label), buf);

  gtk_widget_set_sensitive(button_down, !ntp_enabled && !resetting);
  gtk_widget_set_sensitive(button_up, !ntp_enabled && !resetting);
  gtk_widget_set_sensitive(button_auto, !resetting);

  if (resetting) {
    gtk_button_set_label(GTK_BUTTON(button_auto), "Resetting...");
  } else {
    gtk_button_set_label(GTK_BUTTON(button_auto), ntp_enabled ? "Auto OFF" : "Auto ON");
  }
}

static void on_child_exit(GPid pid, gint wait_status, gpointer user_data) {
  ChildDoneCallback next_step = (ChildDoneCallback)user_data;

  if (!g_spawn_check_wait_status(wait_status, NULL)) {
    g_warning("Helper %s exited with non-zero status (%d)", ADJTIMEX, wait_status);
  }

  g_spawn_close_pid(pid);
  if (active_children > 0) {
    active_children--;
  }

  if (next_step != NULL) {
    next_step();
  }
}

static void run_helper_async(const char *arg, ChildDoneCallback on_done) {
  char *argv[] = { ADJTIMEX, (char *)arg, NULL };
  GError *error = NULL;
  GPid child_pid;

  if (!g_spawn_async(NULL, argv, NULL, G_SPAWN_DO_NOT_REAP_CHILD,
                     NULL, NULL, &child_pid, &error)) {
    g_warning("Failed to spawn %s: %s", ADJTIMEX, error->message);
    g_error_free(error);
    if (on_done != NULL) {
      on_done();
    }
    return;
  }

  active_children++;
  g_child_watch_add(child_pid, on_child_exit, (gpointer)on_done);
}

static void on_ntp_reenabled(void) {
  resetting = FALSE;
  ntp_enabled = TRUE;
  update_ui();
}

static void enable_ntp_step(void) {
  run_helper_async("o", on_ntp_reenabled);
}

static void time_down(GtkWidget *widget, gpointer data) {
  (void)widget;
  (void)data;

  if (ntp_enabled || resetting) return;
  offset_tenths -= 1;
  run_helper_async("-0.1", NULL);
  update_ui();
}

static void time_up(GtkWidget *widget, gpointer data) {
  (void)widget;
  (void)data;

  if (ntp_enabled || resetting) return;
  offset_tenths += 1;
  run_helper_async("0.1", NULL);
  update_ui();
}

static void reset_and_enable_ntp(void) {
  char buf[32];

  if (!ntp_enabled && !resetting) {
    resetting = TRUE;
    if (offset_tenths != 0) {
      snprintf(buf, sizeof(buf), "%.1f", -offset_tenths / 10.0);
      offset_tenths = 0;
      /* Slew back to 0 first, then re-enable NTP once the child finishes */
      run_helper_async(buf, enable_ntp_step);
    } else {
      enable_ntp_step();
    }
    update_ui();
  }
}

static void time_auto(GtkWidget *widget, gpointer data) {
  (void)widget;
  (void)data;

  if (resetting) return;

  if (ntp_enabled) {
    ntp_enabled = FALSE;
    run_helper_async("f", NULL);
    update_ui();
  } else {
    reset_and_enable_ntp();
  }
}

static gboolean on_sigint(gpointer user_data) {
  (void)user_data;
  running = FALSE;
  return G_SOURCE_REMOVE;
}

int main(int argc, char *argv[]) {
  (void)argc;
  (void)argv;

  GtkWidget *window, *hbox1, *hbox2, *vbox, *adj_label;

  gtk_init();
  g_unix_signal_add(SIGINT, on_sigint, NULL);
  g_unix_signal_add(SIGTERM, on_sigint, NULL);

  window = gtk_window_new();
  gtk_window_set_title(GTK_WINDOW(window), "Time adjustment");
  gtk_window_set_default_size(GTK_WINDOW(window), 240, 90);

  adj_label = gtk_label_new("Current time offset: ");
  gtk_label_set_xalign(GTK_LABEL(adj_label), 0.0f);

  adj_value_label = gtk_label_new("0.0 s");
  gtk_label_set_xalign(GTK_LABEL(adj_value_label), 0.0f);

  hbox1 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
  hbox2 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
  vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);

  gtk_widget_set_margin_top(vbox, 10);
  gtk_widget_set_margin_bottom(vbox, 10);
  gtk_widget_set_margin_start(vbox, 10);
  gtk_widget_set_margin_end(vbox, 10);

  button_down = gtk_button_new_with_label("Down 0.1 s");
  button_up = gtk_button_new_with_label("Up 0.1 s");
  button_auto = gtk_button_new_with_label("Auto OFF");

  gtk_box_append(GTK_BOX(hbox1), adj_label);
  gtk_box_append(GTK_BOX(hbox1), adj_value_label);

  gtk_box_append(GTK_BOX(hbox2), button_down);
  gtk_box_append(GTK_BOX(hbox2), button_up);
  gtk_box_append(GTK_BOX(hbox2), button_auto);

  gtk_box_append(GTK_BOX(vbox), hbox1);
  gtk_box_append(GTK_BOX(vbox), hbox2);

  gtk_window_set_child(GTK_WINDOW(window), vbox);

  g_signal_connect(button_down, "clicked", G_CALLBACK(time_down), NULL);
  g_signal_connect(button_up, "clicked", G_CALLBACK(time_up), NULL);
  g_signal_connect(button_auto, "clicked", G_CALLBACK(time_auto), NULL);

  update_ui();
  gtk_widget_set_visible(window, TRUE);

  while (running && g_list_model_get_n_items(gtk_window_get_toplevels()) > 0) {
    g_main_context_iteration(NULL, TRUE);
  }

  reset_and_enable_ntp();

  /* Drain any remaining background helper processes before exiting */
  while (active_children > 0) {
    g_main_context_iteration(NULL, TRUE);
  }

  return EXIT_SUCCESS;
}
