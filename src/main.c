#include <gtk/gtk.h>
#include "bluetooth.h"

BluetoothDevice devices[128];
bool scanning = false;
static GtkWidget *device_box;


static void AddDevice(BluetoothDevice *device) {
  // TODO //

  const char *name = device->name[0] ? device->name : "Unknown";
  GtkWidget *button = gtk_button_new_with_label(name);
  
  button = gtk_button_new_with_label(name);  
  gtk_box_append(GTK_BOX(device_box), button);
}

static void on_scan_toggled(GtkToggleButton *button, gpointer user_data) {
  gboolean scanning = gtk_toggle_button_get_active(button);
  gtk_button_set_label(GTK_BUTTON(button), scanning ? "Stop scanning" : "Scan");
  if (scanning) {
    bt_start_scan();
  } else {
    bt_stop_scan();
  }
}

static gboolean print_devices(gpointer user_data)
{
    (void)user_data;
    size_t device_count = bt_get_devices(devices, 128);

    GtkWidget *child;
    while ((child = gtk_widget_get_first_child(device_box)) != NULL) {
      gtk_box_remove(GTK_BOX(device_box), child);
    }
    
    for (size_t i = 0; i < device_count; i++) {
    }
    return G_SOURCE_CONTINUE;
}

int start_scanning(GtkWidget *widget, gpointer data) {
  if (bt_start_scan()) {
    g_print("Started scanning!");
  } else {
      g_print("Scanning failed");
    }
}

static void on_activate(GtkApplication *app, gpointer user_data)
{
  GtkWidget *window, *box, *scan_button;
  
  window = gtk_application_window_new(app);
  gtk_window_set_title(GTK_WINDOW(window), "Pairo");
  gtk_window_set_default_size(GTK_WINDOW(window), 800, 600);
  
  box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
  gtk_window_set_child(GTK_WINDOW(window), box);
  
  scan_button = gtk_toggle_button_new_with_label("Scan");
  g_signal_connect(scan_button, "toggled", G_CALLBACK(on_scan_toggled), NULL);
  gtk_box_append(GTK_BOX(box), scan_button);

  device_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
  gtk_box_append(GTK_BOX(box), device_box);

  g_timeout_add_seconds(1, print_devices, NULL);
  
  gtk_window_present(GTK_WINDOW(window));
}


int main(int argc, char **argv)
{
    GtkApplication *app;

    app = gtk_application_new(
        "net.socatlolmeow.pairo",
        G_APPLICATION_DEFAULT_FLAGS
    );

    g_signal_connect(
        app,
        "activate",
        G_CALLBACK(on_activate),
        NULL
    );


    int status = g_application_run(
        G_APPLICATION(app),
        argc,
        argv
    );


    g_object_unref(app);

    return status;
}
