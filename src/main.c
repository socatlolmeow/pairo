#include <gtk/gtk.h>
#include <stdint.h>
#include <stdbool.h>
#include "bluetooth.c"

typedef struct {
  char address[18];     /* mac address */
  char name[32];          /* device name */
  int8_t rssi;            /* signal strength (dBm) */
  bool connected;         /* connection status */
  bool trusted;           /* trust status */
  bool paired;            /* pairing status */
  uint8_t deviceClass[3]; /* bluetooth device class */
} BluetoothDevice;

static void print_hello(GtkWidget *widget, gpointer data) {
  g_print("Hello, world\n");
}

GtkWidget *show_device_entry(BluetoothDevice device_data) {
  GtkWidget *box;
  GtkWidget *name_label;
  GtkWidget *address_label;
  GtkWidget *connect_button;
  
  box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);

  name_label = gtk_label_new(device_data.name);
  address_label = gtk_label_new(device_data.address);
  connect_button = gtk_button_new_with_label("Connect");

  gtk_box_append(GTK_BOX(box), name_label);
  gtk_box_append(GTK_BOX(box), address_label);
  gtk_box_append(GTK_BOX(box), connect_button);

  return box;
}

static void on_activate(GtkApplication *app, gpointer user_data) {
  GtkWidget *window;
  GtkWidget *button = NULL;
  GtkWidget *box;
  
  window = gtk_application_window_new(app);
  gtk_window_set_title(GTK_WINDOW(window), "Pairo");
  gtk_window_set_default_size(GTK_WINDOW(window), 800, 600);


  box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_widget_set_valign(box, GTK_ALIGN_CENTER);
  gtk_widget_set_halign(box, GTK_ALIGN_CENTER);

  gtk_window_set_child(GTK_WINDOW(window), box);

  BluetoothDevice test_device = {
      .name = "G06-BT",
      .address = "00:1A:7D:DA:71:13",
      .rssi = -42,
      .connected = false,
      .paired = true,
      .trusted = true,
  };

  BluetoothDevice test_device_2 = {
    .name = "JBL Headphones",
    .address = "01:45:B3:DA:A6:6C",
    .rssi = -42,
    .connected = false,
    .paired = true,
    .trusted = true,
  };
  
  BluetoothDevice device_list[] = {
    test_device,
    test_device_2,
  };

  size_t device_count = sizeof(device_list) / sizeof(device_list[0]);

  for (size_t i = 0; i < device_count; i++) {
    GtkWidget *entry = show_device_entry(device_list[i]);
    gtk_box_append(GTK_BOX(box), entry);
  }
  
  gtk_window_present(GTK_WINDOW(window));
}

int main(int argc, char **argv) {
  GtkApplication *app = gtk_application_new("net.socatlolmeow.pairo",
                                            G_APPLICATION_DEFAULT_FLAGS);
  g_signal_connect(app, "activate", G_CALLBACK(on_activate), NULL);

  int status = g_application_run(G_APPLICATION(app), argc, argv);
  g_object_unref(app);
  return status;
}
