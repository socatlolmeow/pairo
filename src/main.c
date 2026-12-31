#include <gtk/gtk.h>
#include <stdio.h>
#include <string.h>
#include "bluetooth.h"
#include "glib.h"

#define MAX_DEVICES 128

typedef struct {
  GtkWidget *row;
  GtkWidget *type_icon;
  GtkWidget *name;
  GtkWidget *address;
  GtkWidget *status;
  GtkWidget *signal_icon;
  gboolean connected;
  gboolean paired;
} DeviceRow;

static GtkWidget *root;
static GtkWidget *list;
static GtkWidget *menu;
static GtkWidget *spinner;
static GtkWidget *status_label;
static GtkWidget *placeholder;
static GActionMap *window_actions;
static GHashTable *rows;          /* address -> DeviceRow */
static DeviceRow *menu_target;    /* row that was right-clicked */
static guint refresh_id = 0;

/* Greys only, taken from the theme's text colour to suit light and dark */
static const char *style =
  ".devices row { padding: 6px 10px; }"
  ".devices row:hover { background: alpha(currentColor, 0.05); }"
  ".devices row:selected { background: alpha(currentColor, 0.12);"
  "                        color: inherit; }"
  ".name { font-weight: 700; }"
  ".address { font-size: 12px; font-feature-settings: 'tnum'; }"
  ".toolbar { padding: 4px 6px; }"
  ".statusbar { padding: 4px 10px; font-size: 12px; }";

static GtkWidget *make_label(const char *text, const char *css_class)
{
  GtkWidget *label = gtk_label_new(text);
  gtk_label_set_xalign(GTK_LABEL(label), 0.0);
  gtk_widget_add_css_class(label, css_class);
  return label;
}

/* Best guess at the device type, going only by its name */
static const char *icon_for_name(const char *name)
{
  static const struct { const char *word, *icon; } kinds[] = {
    /* "headphone" must come before "phone" */
    { "headphone",  "audio-headphones-symbolic" },
    { "headset",    "audio-headset-symbolic" },
    { "buds",       "audio-headphones-symbolic" },
    { "airpods",    "audio-headphones-symbolic" },
    { "speaker",    "audio-speakers-symbolic" },
    { "keyboard",   "input-keyboard-symbolic" },
    { "mouse",      "input-mouse-symbolic" },
    { "controller", "input-gaming-symbolic" },
    { "phone",      "phone-symbolic" },
    { "pixel",      "phone-symbolic" },
    { "galaxy",     "phone-symbolic" },
    { "laptop",     "computer-symbolic" },
    { "macbook",    "computer-symbolic" },
    { "tv",         "video-display-symbolic" },
    { "wh-",        "audio-headphones-symbolic" },
    { "wf-",        "audio-headphones-symbolic" },
    { "bose",       "audio-headphones-symbolic" },
    { "jbl",        "audio-speakers-symbolic" },
    { "soundcore",  "audio-headphones-symbolic" },
    { "mx keys",    "input-keyboard-symbolic" },
    { "mx master",  "input-mouse-symbolic" },
    { "dualsense",  "input-gaming-symbolic" },
    { "xbox",       "input-gaming-symbolic" },
    { "iphone",     "phone-symbolic" },
    { "bravia",     "video-display-symbolic" },
  };

  char *lower = g_utf8_strdown(name, -1);
  const char *icon = "bluetooth-active-symbolic";

  for (size_t i = 0; i < G_N_ELEMENTS(kinds); i++) {
    if (strstr(lower, kinds[i].word)) {
      icon = kinds[i].icon;
      break;
    }
  }

  g_free(lower);
  return icon;
}

static void set_scan_button(GtkWidget *button, gboolean scanning)
{
  GtkWidget *content = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_box_append(GTK_BOX(content), gtk_image_new_from_icon_name(
    scanning ? "process-stop-symbolic" : "system-search-symbolic"));
  gtk_box_append(GTK_BOX(content),
                 gtk_label_new(scanning ? "Stop" : "Search"));
  gtk_button_set_child(GTK_BUTTON(button), content);

  gtk_spinner_set_spinning(GTK_SPINNER(spinner), scanning);
}

static void on_menu_action(GSimpleAction *action, GVariant *param, gpointer user_data)
{
  (void)param;
  (void)user_data;

  if (!menu_target)
    return;

  /* UI only for now */
  printf("action: %s (%s)\n", g_action_get_name(G_ACTION(action)),
         gtk_label_get_text(GTK_LABEL(menu_target->address)));
}

static void set_action_enabled(const char *name, gboolean enabled)
{
  GAction *action = g_action_map_lookup_action(window_actions, name);
  g_simple_action_set_enabled(G_SIMPLE_ACTION(action), enabled);
}

static void on_right_click(GtkGestureClick *gesture, int n_press,
                           double x, double y, gpointer user_data)
{
  (void)n_press;
  (void)user_data;

  GtkListBoxRow *row = gtk_list_box_get_row_at_y(GTK_LIST_BOX(list), (int)y);
  if (!row)
    return;

  gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);
  gtk_list_box_select_row(GTK_LIST_BOX(list), row);
  menu_target = g_object_get_data(G_OBJECT(row), "device");

  set_action_enabled("connect", !menu_target->connected);
  set_action_enabled("disconnect", menu_target->connected);
  set_action_enabled("forget", menu_target->paired);

  /* The click is relative to the list, the menu to the window content */
  graphene_point_t in = GRAPHENE_POINT_INIT((float)x, (float)y);
  graphene_point_t out;
  if (!gtk_widget_compute_point(list, root, &in, &out))
    return;

  GdkRectangle at = { (int)out.x, (int)out.y, 1, 1 };
  gtk_popover_set_pointing_to(GTK_POPOVER(menu), &at);
  gtk_popover_popup(GTK_POPOVER(menu));
}

static DeviceRow *make_row(void)
{
  DeviceRow *r = g_new0(DeviceRow, 1);
  GtkWidget *line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);

  r->type_icon = gtk_image_new();
  gtk_image_set_pixel_size(GTK_IMAGE(r->type_icon), 40);
  gtk_widget_set_valign(r->type_icon, GTK_ALIGN_CENTER);
  gtk_box_append(GTK_BOX(line), r->type_icon);

  /* Name over address, taking whatever space is left */
  GtkWidget *text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
  gtk_widget_set_hexpand(text, TRUE);
  gtk_widget_set_valign(text, GTK_ALIGN_CENTER);
  r->name = make_label("", "name");
  gtk_label_set_ellipsize(GTK_LABEL(r->name), PANGO_ELLIPSIZE_END);
  r->address = make_label("", "address");
  gtk_widget_add_css_class(r->address, "dim-label");
  gtk_box_append(GTK_BOX(text), r->name);
  gtk_box_append(GTK_BOX(text), r->address);
  gtk_box_append(GTK_BOX(line), text);

  r->status = make_label("", "dim-label");
  gtk_widget_set_valign(r->status, GTK_ALIGN_CENTER);
  gtk_box_append(GTK_BOX(line), r->status);

  r->signal_icon = gtk_image_new();
  gtk_box_append(GTK_BOX(line), r->signal_icon);

  r->row = gtk_list_box_row_new();
  gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(r->row), line);
  g_object_set_data(G_OBJECT(r->row), "device", r);
  gtk_list_box_append(GTK_LIST_BOX(list), r->row);

  return r;
}

static void update_row(DeviceRow *r, const BluetoothDevice *device)
{
  r->connected = device->connected;
  r->paired = device->paired;

  gtk_label_set_text(GTK_LABEL(r->name),
                     device->name[0] ? device->name : "Unknown device");
  gtk_label_set_text(GTK_LABEL(r->address), device->address);
  gtk_image_set_from_icon_name(GTK_IMAGE(r->type_icon),
                               icon_for_name(device->name));

  const char *bars = device->rssi == 0   ? "none"
                   : device->rssi >= -55 ? "excellent"
                   : device->rssi >= -67 ? "good"
                   : device->rssi >= -80 ? "ok"
                                         : "weak";
  char *bars_icon = g_strdup_printf("network-cellular-signal-%s-symbolic", bars);
  gtk_image_set_from_icon_name(GTK_IMAGE(r->signal_icon), bars_icon);
  g_free(bars_icon);

  /* The exact strength is only a hover away */
  char *signal = device->rssi == 0
               ? g_strdup("Signal unknown")
               : g_strdup_printf("%d dBm", (int)device->rssi);
  gtk_widget_set_tooltip_text(r->signal_icon, signal);
  g_free(signal);

  gtk_label_set_text(GTK_LABEL(r->status),
                     device->connected ? "Connected" : "Paired");
  gtk_widget_set_visible(r->status, device->connected || device->paired);
}

static gboolean refresh_devices(gpointer user_data)
{
  (void)user_data;

  static BluetoothDevice devices[MAX_DEVICES];
  size_t count = bt_get_devices(devices, MAX_DEVICES);

  for (size_t i = 0; i < count; i++) {
    DeviceRow *r = g_hash_table_lookup(rows, devices[i].address);

    if (!r) {
      r = make_row();
      g_hash_table_insert(rows, g_strdup(devices[i].address), r);
    }

    update_row(r, &devices[i]);
  }

  if (count > 0) {
    char *status = g_strdup_printf(count == 1 ? "%zu device" : "%zu devices",
                                   count);
    gtk_label_set_text(GTK_LABEL(status_label), status);
    g_free(status);
    gtk_widget_set_visible(list, TRUE);
  }

  return G_SOURCE_CONTINUE;
}

static void clear_rows(void)
{
  gtk_popover_popdown(GTK_POPOVER(menu));
  menu_target = NULL;
  gtk_list_box_remove_all(GTK_LIST_BOX(list));
  g_hash_table_remove_all(rows);
}

static void on_scan_toggled(GtkToggleButton *button, gpointer user_data)
{
  (void)user_data;

  if (gtk_toggle_button_get_active(button)) {
    clear_rows();
    gtk_label_set_text(GTK_LABEL(status_label), "Searching…");

    if (!bt_start_scan()) {
      bt_stop_scan();
      gtk_toggle_button_set_active(button, FALSE);
      gtk_label_set_text(GTK_LABEL(status_label), "Not searching");
      gtk_label_set_text(GTK_LABEL(placeholder),
                         "Couldn’t start searching. Is Bluetooth on?");
      return;
    }

    set_scan_button(GTK_WIDGET(button), TRUE);
    gtk_label_set_text(GTK_LABEL(placeholder), "Searching for devices…");
    refresh_id = g_timeout_add(250, refresh_devices, NULL);
  } else {
    /* Not running if the scan failed to start */
    if (!refresh_id)
      return;

    g_source_remove(refresh_id);
    refresh_id = 0;
    bt_stop_scan();

    /* Results stay on screen until the next scan */
    set_scan_button(GTK_WIDGET(button), FALSE);
    gtk_label_set_text(GTK_LABEL(status_label), "Search stopped");
    gtk_label_set_text(GTK_LABEL(placeholder), "No devices found");
  }
}

static void on_activate(GtkApplication *app, gpointer user_data)
{
  (void)user_data;

  GtkCssProvider *css = gtk_css_provider_new();
  gtk_css_provider_load_from_string(css, style);
  gtk_style_context_add_provider_for_display(
    gdk_display_get_default(), GTK_STYLE_PROVIDER(css),
    GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  g_object_unref(css);

  GtkWidget *window = gtk_application_window_new(app);
  gtk_window_set_title(GTK_WINDOW(window), "Pairo");
  gtk_window_set_default_size(GTK_WINDOW(window), 480, 560);

  root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_window_set_child(GTK_WINDOW(window), root);

  GtkWidget *toolbar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_widget_add_css_class(toolbar, "toolbar");
  spinner = gtk_spinner_new();
  GtkWidget *scan_button = gtk_toggle_button_new();
  gtk_button_set_has_frame(GTK_BUTTON(scan_button), FALSE);
  set_scan_button(scan_button, FALSE);
  g_signal_connect(scan_button, "toggled", G_CALLBACK(on_scan_toggled), NULL);
  gtk_box_append(GTK_BOX(toolbar), scan_button);
  gtk_box_append(GTK_BOX(toolbar), spinner);
  gtk_box_append(GTK_BOX(root), toolbar);
  gtk_box_append(GTK_BOX(root),
                 gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));

  /* Device list */
  list = gtk_list_box_new();
  gtk_widget_add_css_class(list, "devices");
  gtk_list_box_set_show_separators(GTK_LIST_BOX(list), TRUE);
  gtk_widget_set_valign(list, GTK_ALIGN_START);

  GtkWidget *empty = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
  gtk_widget_set_valign(empty, GTK_ALIGN_CENTER);
  gtk_widget_set_vexpand(empty, TRUE);
  GtkWidget *empty_icon =
    gtk_image_new_from_icon_name("bluetooth-symbolic");
  gtk_image_set_pixel_size(GTK_IMAGE(empty_icon), 56);
  gtk_widget_add_css_class(empty_icon, "dim-label");
  gtk_box_append(GTK_BOX(empty), empty_icon);
  placeholder = gtk_label_new("Press Search to find devices");
  gtk_label_set_wrap(GTK_LABEL(placeholder), TRUE);
  gtk_widget_add_css_class(placeholder, "empty-title");
  gtk_box_append(GTK_BOX(empty), placeholder);

  /* A list box placeholder would sit inside the card, so swap them instead */
  g_object_bind_property(list, "visible", empty, "visible",
                         G_BINDING_SYNC_CREATE | G_BINDING_INVERT_BOOLEAN);
  gtk_widget_set_visible(list, FALSE);

  GtkGesture *click = gtk_gesture_click_new();
  gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), GDK_BUTTON_SECONDARY);
  g_signal_connect(click, "pressed", G_CALLBACK(on_right_click), NULL);
  gtk_widget_add_controller(list, GTK_EVENT_CONTROLLER(click));

  GtkWidget *content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_box_append(GTK_BOX(content), empty);
  gtk_box_append(GTK_BOX(content), list);

  GtkWidget *scroll = gtk_scrolled_window_new();
  gtk_widget_set_vexpand(scroll, TRUE);
  gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), content);
  gtk_box_append(GTK_BOX(root), scroll);

  /* Status bar */
  gtk_box_append(GTK_BOX(root),
                 gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
  status_label = make_label("Not searching", "statusbar");
  gtk_box_append(GTK_BOX(root), status_label);

  /* One context menu, moved to wherever the right click happens */
  static const GActionEntry actions[] = {
    { .name = "connect",    .activate = on_menu_action },
    { .name = "disconnect", .activate = on_menu_action },
    { .name = "forget",     .activate = on_menu_action },
  };
  window_actions = G_ACTION_MAP(window);
  g_action_map_add_action_entries(window_actions, actions,
                                  G_N_ELEMENTS(actions), NULL);

  GMenu *model = g_menu_new();
  GMenu *main_items = g_menu_new();
  GMenu *danger_items = g_menu_new();
  g_menu_append(main_items, "Connect", "win.connect");
  g_menu_append(main_items, "Disconnect", "win.disconnect");
  g_menu_append(danger_items, "Forget", "win.forget");
  g_menu_append_section(model, NULL, G_MENU_MODEL(main_items));
  g_menu_append_section(model, NULL, G_MENU_MODEL(danger_items));

  menu = gtk_popover_menu_new_from_model(G_MENU_MODEL(model));
  gtk_widget_set_parent(menu, root);
  gtk_popover_set_has_arrow(GTK_POPOVER(menu), FALSE);
  gtk_widget_set_halign(menu, GTK_ALIGN_START);

  g_object_unref(main_items);
  g_object_unref(danger_items);
  g_object_unref(model);

  gtk_window_present(GTK_WINDOW(window));
}

int main(int argc, char **argv)
{
  /* A small list doesn't need the GPU, and loading its drivers costs a lot of
   * memory. FALSE leaves a value set by the user alone. */
  g_setenv("GSK_RENDERER", "cairo", FALSE);

  GtkApplication *app = gtk_application_new("net.socatlolmeow.pairo",
                                            G_APPLICATION_DEFAULT_FLAGS);

  rows = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);

  g_signal_connect(app, "activate", G_CALLBACK(on_activate), NULL);

  int status = g_application_run(G_APPLICATION(app), argc, argv);

  g_hash_table_destroy(rows);
  g_object_unref(app);

  return status;
}
