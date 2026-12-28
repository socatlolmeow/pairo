#ifndef BLUETOOTH_H
#define BLUETOOTH_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
  char address[18];     /* mac address */
  char name[32];          /* device name */
  int8_t rssi;            /* signal strength (dBm) */
  bool connected;         /* connection status */
  bool trusted;           /* trust status */
  bool paired;            /* pairing status */
  uint8_t deviceClass[3]; /* bluetooth device class */
} BluetoothDevice;

typedef struct {
  char name[32];
  char address[16];
  bool powered;
  bool discoverable;
  bool pairable;
} BluetoothController;

typedef enum {
  BT_STATUS_CONNECTED,
  BT_STATUS_CONNECTING,
  BT_STATUS_FAILED,
} ConnectStatus;

ConnectStatus bt_connect(const BluetoothDevice *device);

#endif
