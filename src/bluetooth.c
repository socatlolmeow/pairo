#include "bluetooth.h"

#include <gio/gio.h>
#include <stdio.h>
#include <string.h>


#define MAX_DEVICES 128


static BluetoothDevice devices[MAX_DEVICES];
static size_t device_count = 0;

static GDBusConnection *connection = NULL;
static guint signal_id = 0;
static guint changed_signal_id = 0;



/* Returns true if the device is new, or if its name has only just arrived. */
static bool add_device(BluetoothDevice device)
{
  for (size_t i = 0; i < device_count; i++) {
    if (strcmp(devices[i].address, device.address) == 0) {
      bool got_name = !devices[i].name[0] && device.name[0];

      devices[i] = device;
      return got_name;
    }
  }


  if (device_count < MAX_DEVICES) {
    devices[device_count++] = device;
    return true;
  }


  return false;
}



static void report_device(GVariant *properties)
{
  BluetoothDevice device = {0};


  GVariant *value;


  value = g_variant_lookup_value(
                                 properties,
                                 "Name",
                                 NULL
                                );

  if (value) {
    strncpy(
            device.name,
            g_variant_get_string(value, NULL),
            sizeof(device.name) - 1
           );
    
    g_variant_unref(value);
  }
  
  
  
  value = g_variant_lookup_value(
                                 properties,
                                 "Address",
                                 NULL
                                );

  if (value) {
    strncpy(
            device.address,
            g_variant_get_string(value, NULL),
            sizeof(device.address) - 1
           );

    g_variant_unref(value);
  }

  value = g_variant_lookup_value(properties, "RSSI", NULL);
    
  if (value) {
    device.rssi =
      (int8_t)g_variant_get_int16(value);

    g_variant_unref(value);
  }



  value = g_variant_lookup_value(
                                 properties,
                                 "Paired",
                                 NULL
                                );

  if (value) {
    device.paired =
      g_variant_get_boolean(value);

    g_variant_unref(value);
  }



  value = g_variant_lookup_value(
                                 properties,
                                 "Trusted",
                                 NULL
                                );

  if (value) {
    device.trusted =
      g_variant_get_boolean(value);

    g_variant_unref(value);
  }



  value = g_variant_lookup_value(
                                 properties,
                                 "Connected",
                                 NULL
                                );

  if (value) {
    device.connected =
      g_variant_get_boolean(value);

    g_variant_unref(value);
  }



  if (device.address[0] != '\0' && add_device(device)) {

    printf("[New device]: name=%s, address=%s, rssi=%d, connected=%s, "
           "paired=%s\n",
           device.name[0] ? device.name : "Unknown", device.address, device.rssi,
           device.connected ? "Yes" : "No", device.paired ? "Yes" : "No");
    /* stdout is buffered when piped or run from an IDE */
    fflush(stdout);
  }
}



/* A device BlueZ had not seen before. */
static void device_found(
                         GDBusConnection *connection,
                         const gchar *sender,
                         const gchar *object_path,
                         const gchar *interface_name,
                         const gchar *signal_name,
                         GVariant *parameters,
                         gpointer data)
{
  GVariant *interfaces;

  g_variant_get(
                parameters,
                "(&o@a{sa{sv}})", /* @ yields the directory */
                NULL,
                &interfaces
               );


  GVariant *properties =
    g_variant_lookup_value(
                           interfaces,
                           "org.bluez.Device1",
                           G_VARIANT_TYPE("a{sv}")
                          );


  if (properties) {
    report_device(properties);
    g_variant_unref(properties);
  }


  g_variant_unref(interfaces);
}



/*
 * Devices BlueZ already has cached do not raise InterfacesAdded again.
 * Seeing them in a scan only changes their properties, such as RSSI.
 */
static void device_changed(
                           GDBusConnection *connection,
                           const gchar *sender,
                           const gchar *object_path,
                           const gchar *interface_name,
                           const gchar *signal_name,
                           GVariant *parameters,
                           gpointer data)
{
  GVariant *changed;


  g_variant_get(
                parameters,
                "(&s@a{sv}^a&s)",
                NULL,
                &changed,
                NULL
               );


  gint16 rssi;
  const gchar *name;

  bool seen =
    g_variant_lookup(changed, "RSSI", "n", &rssi) ||
    g_variant_lookup(changed, "Name", "&s", &name);

  g_variant_unref(changed);


  if (!seen)
    return;


  /* The signal only carries what changed, so fetch the rest */
  GError *error = NULL;

  GVariant *result =
    g_dbus_connection_call_sync(
                                connection,
                                "org.bluez",
                                object_path,
                                "org.freedesktop.DBus.Properties",
                                "GetAll",
                                g_variant_new("(s)", "org.bluez.Device1"),
                                G_VARIANT_TYPE("(a{sv})"),
                                G_DBUS_CALL_FLAGS_NONE,
                                -1,
                                NULL,
                                &error
                               );


  if (!result) {
    fprintf(stderr, "Device read error: %s\n", error->message);
    g_error_free(error);
    return;
  }


  GVariant *properties = g_variant_get_child_value(result, 0);

  report_device(properties);

  g_variant_unref(properties);
  g_variant_unref(result);
}





bool bt_start_scan(void)
{
  GError *error = NULL;


  connection =
    g_bus_get_sync(
                   G_BUS_TYPE_SYSTEM,
                   NULL,
                   &error
                  );


  if (!connection) {

    fprintf(
            stderr,
            "D-Bus error: %s\n",
            error->message
           );

    g_error_free(error);

    return false;
  }



  /*
   * Listen for new BlueZ devices
   */
  signal_id =
    g_dbus_connection_signal_subscribe(
                                       connection,
                                       "org.bluez",
                                       "org.freedesktop.DBus.ObjectManager",
                                       "InterfacesAdded",
                                       NULL,
                                       NULL,
                                       G_DBUS_SIGNAL_FLAGS_NONE,
                                       device_found,
                                       NULL,
                                       NULL
                                      );



  changed_signal_id =
    g_dbus_connection_signal_subscribe(
                                       connection,
                                       "org.bluez",
                                       "org.freedesktop.DBus.Properties",
                                       "PropertiesChanged",
                                       NULL,
                                       "org.bluez.Device1",
                                       G_DBUS_SIGNAL_FLAGS_NONE,
                                       device_changed,
                                       NULL,
                                       NULL
                                      );



  /*
   * Start scanning
   */
  GVariant *result =
    g_dbus_connection_call_sync(
                                connection,
                                "org.bluez",
                                "/org/bluez/hci0",
                                "org.bluez.Adapter1",
                                "StartDiscovery",
                                NULL,
                                NULL,
                                G_DBUS_CALL_FLAGS_NONE,
                                -1,
                                NULL,
                                &error
                               );


  if (!result) {

    fprintf(
            stderr,
            "Scan error: %s\n",
            error->message
           );

    g_error_free(error);

    return false;
  }


  g_variant_unref(result);


  printf("Bluetooth scanning started...\n");

  return true;
}





void bt_stop_scan(void)
{
  if (!connection)
    return;


  g_dbus_connection_call_sync(
                              connection,
                              "org.bluez",
                              "/org/bluez/hci0",
                              "org.bluez.Adapter1",
                              "StopDiscovery",
                              NULL,
                              NULL,
                              G_DBUS_CALL_FLAGS_NONE,
                              -1,
                              NULL,
                              NULL
                             );



  if (signal_id) {

    g_dbus_connection_signal_unsubscribe(
                                         connection,
                                         signal_id
                                        );
  }


  if (changed_signal_id) {

    g_dbus_connection_signal_unsubscribe(
                                         connection,
                                         changed_signal_id
                                        );
  }



  g_object_unref(connection);

  connection = NULL;
  signal_id = 0;
  changed_signal_id = 0;

  /* The next scan starts with an empty list */
  device_count = 0;


  printf("Bluetooth scanning stopped\n");
}





size_t bt_get_devices(
                      BluetoothDevice *out,
                      size_t max_devices)
{
  size_t count = device_count;
  
  if (count > max_devices)
    count = max_devices;
  memcpy(
         out,
         devices,
         count * sizeof(BluetoothDevice)
        );
  return count;
}




/* TODO: add connect & disconnect functionality  */
ConnectStatus bt_connect(const BluetoothDevice *device) {
  (void)device;
  
  return BT_STATUS_CONNECTED;
}

ConnectStatus bt_disconnect(const BluetoothDevice *device) {
  (void)device;
  return BT_STATUS_CONNECTED;
}
