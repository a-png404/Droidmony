// GNSS: replaces /vendor/lib64/hw/vendorGnssAdapter.so, dlopen'd by libgnss_interface_service_2.0.z.so inside location_host.
// Implements OpenHarmony's C vendor GNSS interface (drivers_peripheral/location/gnss/hdi_service/location_vendor_lib.h, Apache 2.0)
// and bridges Android's LocationManager over MSHDISP (protocol/gps.h).
#include "link.h"
#include "ohos.h"
#include "gps.h"
#define LOG(l,...) HiLogPrint(3,(l)<5?5:(l),0xD002300,"mshgps",__VA_ARGS__)
enum { OK=0, FAIL=-1 };

struct GnssLocation {
  size_t size;
  uint32_t fieldValidity;
  double latitude;
  double longitude;
  double altitude;
  float speed;
  float bearing;
  float horizontalAccuracy;
  float verticalAccuracy;
  float speedAccuracy;
  float bearingAccuracy;
  int64_t timeForFix;
  uint64_t timeSinceBoot;
  uint64_t timeUncertainty;
};
static_assert(sizeof(GnssLocation)==0x58);
static_assert(offsetof(GnssLocation,fieldValidity)==0x08);
static_assert(offsetof(GnssLocation,latitude)==0x10);
static_assert(offsetof(GnssLocation,longitude)==0x18);
static_assert(offsetof(GnssLocation,altitude)==0x20);
static_assert(offsetof(GnssLocation,speed)==0x28);
static_assert(offsetof(GnssLocation,bearing)==0x2c);
static_assert(offsetof(GnssLocation,horizontalAccuracy)==0x30);
static_assert(offsetof(GnssLocation,verticalAccuracy)==0x34);
static_assert(offsetof(GnssLocation,speedAccuracy)==0x38);
static_assert(offsetof(GnssLocation,bearingAccuracy)==0x3c);
static_assert(offsetof(GnssLocation,timeForFix)==0x40);
static_assert(offsetof(GnssLocation,timeSinceBoot)==0x48);
static_assert(offsetof(GnssLocation,timeUncertainty)==0x50);

struct GnssBasicConfigPara { size_t size; uint32_t minInterval; int gnssMode; };
struct GnssCachingConfig { size_t size; uint32_t interval; bool fifoFullNotify; };
struct GnssConfigParameter {
  size_t size;
  uint32_t startCategory;
  union { GnssBasicConfigPara gnssBasicConfig; GnssCachingConfig gnssCacheConfig; } u;
};

struct GnssSatelliteStatus;
struct GnssReferenceInfo;
struct AgnssCallbackIfaces;
struct AgnssReferenceInfo;
struct NetworkState;
struct GeofenceCallbackIfaces;
struct GnssNetInitiatedCallbacks;

struct AgnssModuleInterface {
  size_t size;
  bool (*setAgnssCallback)(AgnssCallbackIfaces*);
  bool (*setAgnssReferenceInfo)(const AgnssReferenceInfo*);
  bool (*setSetid)(uint16_t,const char*,size_t);
  bool (*setAgnssServer)(uint16_t,const char*,size_t,int32_t);
  void (*onNetworkStateChange)(const NetworkState*);
};
static_assert(sizeof(AgnssModuleInterface)==0x30);
static_assert(offsetof(AgnssModuleInterface,setAgnssCallback)==0x08);
static_assert(offsetof(AgnssModuleInterface,setAgnssReferenceInfo)==0x10);
static_assert(offsetof(AgnssModuleInterface,setSetid)==0x18);
static_assert(offsetof(AgnssModuleInterface,setAgnssServer)==0x20);
static_assert(offsetof(AgnssModuleInterface,onNetworkStateChange)==0x28);

struct GeofenceModuleInterface {
  size_t size;
  bool (*setCallback)(GeofenceCallbackIfaces*);
  bool (*addGnssGeofence)(int32_t,double,double,double,int32_t);
  bool (*deleteGnssGeofence)(int32_t);
};
static_assert(sizeof(GeofenceModuleInterface)==0x20);
static_assert(offsetof(GeofenceModuleInterface,setCallback)==0x08);
static_assert(offsetof(GeofenceModuleInterface,addGnssGeofence)==0x10);
static_assert(offsetof(GeofenceModuleInterface,deleteGnssGeofence)==0x18);

struct GnssNetInitiatedInterface {
  size_t size;
  void (*setCallback)(GnssNetInitiatedCallbacks*);
  void (*sendUserResponse)(int32_t,int32_t);
  void (*sendNetworkInitiatedMsg)(uint8_t*,size_t);
};
static_assert(sizeof(GnssNetInitiatedInterface)==0x20);
static_assert(offsetof(GnssNetInitiatedInterface,setCallback)==0x08);
static_assert(offsetof(GnssNetInitiatedInterface,sendUserResponse)==0x10);
static_assert(offsetof(GnssNetInitiatedInterface,sendNetworkInitiatedMsg)==0x18);

typedef void (*OnLocationChange)(GnssLocation*);
typedef void (*OnGnssWorkingStatusChange)(uint16_t*);
typedef void (*OnSatelliteStatusChange)(GnssSatelliteStatus*);
typedef void (*OnGnssNmeaChange)(int64_t,const char*,int);
typedef void (*OnCapabilitiesChange)(uint32_t);
typedef void (*RequestGnssReferenceInfo)(int);
typedef void (*RequestExtendedEphemeris)(void);
typedef void (*OnCachedLocationsChange)(const GnssLocation**,size_t);

struct GnssBasicCallbackIfaces {
  size_t size;
  OnLocationChange locationUpdate;
  OnGnssWorkingStatusChange gnssWorkingStatusUpdate;
  OnSatelliteStatusChange satelliteStatusUpdate;
  OnGnssNmeaChange nmeaUpdate;
  OnCapabilitiesChange capabilitiesUpdate;
  RequestGnssReferenceInfo requestRefInfo;
  RequestExtendedEphemeris requestExtendedEphemeris;
};
static_assert(sizeof(GnssBasicCallbackIfaces)==0x40);

struct GnssCacheCallbackIfaces {
  size_t size;
  OnCachedLocationsChange cachedLocationUpdate;
};
static_assert(sizeof(GnssCacheCallbackIfaces)==0x10);

struct GnssCallbackStruct {
  size_t size;
  GnssBasicCallbackIfaces gnssCallback;
  GnssCacheCallbackIfaces gnssCacheCallback;
};
static_assert(sizeof(GnssCallbackStruct)==0x58);

struct GnssVendorIface {
  size_t size;
  int (*enableGnss)(GnssCallbackStruct*);
  int (*disableGnss)(void);
  int (*startGnss)(uint32_t);
  int (*stopGnss)(uint32_t);
  int (*injectsGnssReferenceInfo)(int,GnssReferenceInfo*);
  int (*setGnssConfigPara)(GnssConfigParameter*);
  void (*removeAuxiliaryData)(uint16_t);
  int (*injectExtendedEphemeris)(char*,int);
  int (*getCachedLocationsSize)(void);
  void (*flushCachedGnssLocations)(void);
  const void* (*getGnssModuleIface)(int);
};
static_assert(sizeof(GnssVendorIface)==0x60);
static_assert(offsetof(GnssVendorIface,enableGnss)==0x08);
static_assert(offsetof(GnssVendorIface,disableGnss)==0x10);
static_assert(offsetof(GnssVendorIface,startGnss)==0x18);
static_assert(offsetof(GnssVendorIface,stopGnss)==0x20);
static_assert(offsetof(GnssVendorIface,setGnssConfigPara)==0x30);
static_assert(offsetof(GnssVendorIface,getGnssModuleIface)==0x58);

struct GnssVendorDevice {
  size_t size;
  const GnssVendorIface* (*getGnssInterface)(void);
};
static_assert(sizeof(GnssVendorDevice)==0x10);

// ---- Android bridge over MSHDISP ----
static pthread_mutex_t io_m=PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t cb_m=PTHREAD_MUTEX_INITIALIZER;
static int gps_fd=-1;
static pthread_t reader_t;
static bool reader_on=false;
static bool enabled=false;
static bool navigating=false;
static u32 fix_count=0;
static uint32_t min_interval_ms=1000;
static GnssCallbackStruct g_cb={};

static int gps_connect(){
  int s=socket(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0);
  if(s<0)return -1;
  sockaddr_un u; memset(&u,0,sizeof u);
  u.sun_family=AF_UNIX; strcpy(u.sun_path,MSHDISP);
  int cr;
  do cr=connect(s,(sockaddr*)&u,offsetof(sockaddr_un,sun_path)+strlen(MSHDISP)+1); while(cr<0&&errno==EINTR);
  if(cr){ close(s); return -1; }
  DMsg m; memset(&m,0,D_HEAD); m.type=D_GPS;
  ssize_t sr;
  do sr=send(s,&m,D_HEAD,MSG_NOSIGNAL); while(sr<0&&errno==EINTR);
  if(sr!=(ssize_t)D_HEAD){ close(s); return -1; }
  return s;
}

static bool send_cmd_locked(u32 op,u32 interval_ms){
  if(gps_fd<0)return false;
  GpsCmd q={op,interval_ms};
  ssize_t r;
  do r=send(gps_fd,&q,sizeof q,MSG_NOSIGNAL); while(r<0&&errno==EINTR);
  if(r==(ssize_t)sizeof q)return true;
  close(gps_fd); gps_fd=-1;
  return false;
}

static void dispatch_fix(const GpsFix&f){
  pthread_mutex_lock(&cb_m);
  bool active=enabled&&navigating;
  OnLocationChange fn=active?g_cb.gnssCallback.locationUpdate:nullptr;
  u32 n=active?++fix_count:0;
  pthread_mutex_unlock(&cb_m);
  if(!fn)return;
  if(n==1)LOG(5,"first fix flags=0x%{public}x hacc=%{public}d",f.flags,(int)f.hacc);
  GnssLocation loc;
  memset(&loc,0,sizeof loc);
  loc.size=sizeof loc;
  loc.fieldValidity=f.flags;
  loc.latitude=f.lat;
  loc.longitude=f.lon;
  loc.altitude=f.alt;
  loc.speed=f.speed;
  loc.bearing=f.bearing;
  loc.horizontalAccuracy=f.hacc;
  loc.verticalAccuracy=f.vacc;
  loc.speedAccuracy=f.sacc;
  loc.bearingAccuracy=f.bacc;
  loc.timeForFix=f.time_ms;
  loc.timeSinceBoot=f.boot_ns;
  loc.timeUncertainty=0;
  fn(&loc);
}

static void*reader(void*){
  for(;;){
    int fd;
    pthread_mutex_lock(&io_m);
    if(gps_fd<0){
      gps_fd=gps_connect();
      if(gps_fd>=0){
        pthread_mutex_lock(&cb_m);
        bool nav=enabled&&navigating;
        u32 iv=min_interval_ms;
        pthread_mutex_unlock(&cb_m);
        if(nav)send_cmd_locked(GPS_START,iv);
      }
    }
    fd=gps_fd;
    pthread_mutex_unlock(&io_m);
    if(fd<0){ usleep(200000); continue; }
    GpsFix fix;
    ssize_t r;
    do r=recv(fd,&fix,sizeof fix,0); while(r<0&&errno==EINTR);
    if(r==(ssize_t)sizeof fix){
      dispatch_fix(fix);
    } else if(r<=0){
      pthread_mutex_lock(&io_m);
      if(gps_fd==fd){ close(gps_fd); gps_fd=-1; }
      pthread_mutex_unlock(&io_m);
      usleep(200000);
    }
  }
  return nullptr;
}

static void ensure_reader_locked(){
  if(gps_fd<0)gps_fd=gps_connect();
  if(!reader_on){
    if(!pthread_create(&reader_t,nullptr,reader,nullptr)){
      pthread_detach(reader_t);
      reader_on=true;
    }
  }
}

// Note: libgnss_interface_service_2.0.z.so holds its own non-recursive callback mutex across
// enableGnss() and disableGnss(), and acquires that same mutex inside GnssWorkingStatusUpdate().
// Never invoke callbacks synchronously from enable/disable/start/stop.
static int gnss_enable(GnssCallbackStruct*callbacks){
  if(!callbacks)return FAIL;
  pthread_mutex_lock(&cb_m);
  g_cb=*callbacks;
  enabled=true;
  pthread_mutex_unlock(&cb_m);
  pthread_mutex_lock(&io_m);
  ensure_reader_locked();
  pthread_mutex_unlock(&io_m);
  LOG(5,"enableGnss");
  return OK;
}

static int gnss_disable(void){
  LOG(5,"disableGnss");
  pthread_mutex_lock(&cb_m);
  bool was_nav=navigating;
  navigating=false;
  enabled=false;
  fix_count=0;
  memset(&g_cb,0,sizeof g_cb);
  pthread_mutex_unlock(&cb_m);
  if(was_nav){
    pthread_mutex_lock(&io_m);
    send_cmd_locked(GPS_STOP,0);
    pthread_mutex_unlock(&io_m);
  }
  return OK;
}

static int gnss_start(uint32_t category){
  pthread_mutex_lock(&cb_m);
  navigating=true;
  fix_count=0;
  u32 iv=min_interval_ms;
  pthread_mutex_unlock(&cb_m);
  LOG(5,"startGnss cat=%{public}u interval=%{public}u",category,iv);
  pthread_mutex_lock(&io_m);
  ensure_reader_locked();
  send_cmd_locked(GPS_START,iv);
  pthread_mutex_unlock(&io_m);
  return OK;
}

static int gnss_stop(uint32_t category){
  LOG(5,"stopGnss cat=%{public}u",category);
  pthread_mutex_lock(&cb_m);
  navigating=false;
  fix_count=0;
  pthread_mutex_unlock(&cb_m);
  pthread_mutex_lock(&io_m);
  send_cmd_locked(GPS_STOP,0);
  pthread_mutex_unlock(&io_m);
  return OK;
}

static int gnss_inject_ref(int,GnssReferenceInfo*){ return OK; }

static int gnss_set_config(GnssConfigParameter*para){
  if(!para)return OK;
  if(para->startCategory==1){
    uint32_t iv=para->u.gnssBasicConfig.minInterval;
    if(iv==0)iv=1000;
    if(iv<500)iv=500;
    if(iv>30000)iv=30000;
    pthread_mutex_lock(&cb_m);
    min_interval_ms=iv;
    bool nav=enabled&&navigating;
    pthread_mutex_unlock(&cb_m);
    if(nav){
      pthread_mutex_lock(&io_m);
      send_cmd_locked(GPS_START,iv);
      pthread_mutex_unlock(&io_m);
    }
  }
  return OK;
}

static void gnss_remove_aux(uint16_t){}
static int gnss_inject_eph(char*,int){ return OK; }
static int gnss_cached_size(void){ return 0; }
static void gnss_flush_cached(void){}

// Minimal AGNSS (1), Geofence (2), and NI (3) module interfaces so GnssAbility::ConnectHdi()
// succeeds without blocking on missing optional vendor submodules.
static bool agnss_set_cb(AgnssCallbackIfaces*){ return true; }
static bool agnss_set_ref(const AgnssReferenceInfo*){ return true; }
static bool agnss_set_id(uint16_t,const char*,size_t){ return true; }
static bool agnss_set_srv(uint16_t,const char*,size_t,int32_t){ return true; }
static void agnss_net_state(const NetworkState*){}
static const AgnssModuleInterface g_agnss={
  sizeof(AgnssModuleInterface),
  agnss_set_cb,
  agnss_set_ref,
  agnss_set_id,
  agnss_set_srv,
  agnss_net_state,
};

static bool geo_set_cb(GeofenceCallbackIfaces*){ return true; }
static bool geo_add(int32_t,double,double,double,int32_t){ return false; }
static bool geo_del(int32_t){ return true; }
static const GeofenceModuleInterface g_geofence={
  sizeof(GeofenceModuleInterface),
  geo_set_cb,
  geo_add,
  geo_del,
};

static void ni_set_cb(GnssNetInitiatedCallbacks*){}
static void ni_user_resp(int32_t,int32_t){}
static void ni_send_msg(uint8_t*,size_t){}
static const GnssNetInitiatedInterface g_ni={
  sizeof(GnssNetInitiatedInterface),
  ni_set_cb,
  ni_user_resp,
  ni_send_msg,
};

static const void* gnss_module_iface(int iface){
  if(iface==1)return &g_agnss;
  if(iface==2)return &g_geofence;
  if(iface==3)return &g_ni;
  return nullptr;
}

static const GnssVendorIface g_iface={
  sizeof(GnssVendorIface),
  gnss_enable,
  gnss_disable,
  gnss_start,
  gnss_stop,
  gnss_inject_ref,
  gnss_set_config,
  gnss_remove_aux,
  gnss_inject_eph,
  gnss_cached_size,
  gnss_flush_cached,
  gnss_module_iface,
};

static const GnssVendorIface* get_gnss_iface(void){ return &g_iface; }

EXPORT GnssVendorDevice GnssVendorInterface={
  sizeof(GnssVendorDevice),
  get_gnss_iface,
};
