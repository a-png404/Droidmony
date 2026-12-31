// GNSS: what HarmonyOS' GNSS vendor adapter (drivers/gps/gnss.cc) and Android (native/screen.cc -> Main.java) exchange over MSHDISP after a D_GPS header.
#pragma once
#include "disp.h"
enum { GPS_START=1, GPS_STOP=2, GPS_RESET=3 };
enum {
  GPS_F_LAT=1<<0, GPS_F_LON=1<<1, GPS_F_ALT=1<<2, GPS_F_SPEED=1<<3, GPS_F_BEARING=1<<4,
  GPS_F_HACC=1<<5, GPS_F_VACC=1<<6, GPS_F_SACC=1<<7, GPS_F_BACC=1<<8, GPS_F_TIME=1<<9, GPS_F_BOOT=1<<10
};
struct GpsCmd { u32 op; u32 interval_ms; };
struct GpsFix {
  u32 flags, sats;
  double lat, lon, alt;
  float speed, bearing, hacc, vacc, sacc, bacc;
  i64_ time_ms;
  u64 boot_ns;
};
