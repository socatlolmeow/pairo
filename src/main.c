#include <gtk/gtk.h>
#include "bluetooth.h"

BluetoothDevice devices[128];

static void AddDevice(GtkWidget *widget, gpointer user_data) {
  
}

static gboolean print_devices(gpointer user_data)
{
    (void)user_data;
    size_t device_count = bt_get_devices(devices, 128);

    printf("[ LOOP ]\n");
    printf("----------------\n");
    for (size_t i = 0; i < device_count; i++) {
      printf("Name: %s - Address: %s - RSSI: %d\n",
             devices[i].name[0] ? devices[i].name : "Unknown",
             devices[i].address, devices[i].rssi);
      
    }
    printf("----------------\n");
    return G_SOURCE_CONTINUE;
}

static void on_activate(GtkApplication *app, gpointer user_data)
{
    GtkWidget *window;
    GtkWidget *box;

    window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(window), "Pairo");
    gtk_window_set_default_size(GTK_WINDOW(window), 800, 600);

    box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_window_set_child(GTK_WINDOW(window), box);

    if (bt_start_scan()) {
      g_print("Scanning started\n");
      g_timeout_add_seconds(5, print_devices, NULL);
    } else {
        g_print("Failed to start scan\n");
    }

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
