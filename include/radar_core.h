#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace radar {
constexpr size_t MAX_AIRCRAFT=48;
// Trails reach TRAIL_SECONDS back, sampled no closer than TRAIL_SAMPLE_SECONDS
// apart. MAX_TRAIL is the storage that combination needs (32 x 4 s = 128 s),
// kept bounded: 32 fixes x 48 aircraft is ~37 KB of the no-PSRAM ESP32's RAM.
constexpr size_t MAX_TRAIL=32;
constexpr double TRAIL_SECONDS=120;
constexpr double TRAIL_SAMPLE_SECONDS=4;
struct Geo { double lat=0, lon=0; };
struct Point { float east=0,north=0; };
struct Fix { Geo pos; double epoch=0; };
struct Observation {
    char hex[9]={}; char callsign[9]={}; Geo pos;
    float track=0; bool hasTrack=false; double positionEpoch=0;
    int32_t altFt=0; bool hasAlt=false; float gs=0; bool hasGs=false;
    uint8_t shape=0;  // a Shape, from the ADS-B emitter category
};
enum Shape : uint8_t { SHAPE_UNKNOWN, SHAPE_LIGHT, SHAPE_AIRLINER, SHAPE_HEAVY, SHAPE_ROTOR };
// ADS-B emitter category ("A1".."A7", "B1"...) to a Shape.
Shape shapeFor(const char* category);
// What the lookup proxy knows about one aircraft. Empty strings mean unknown.
struct Detail {
    char hex[9]={}; char callsign[9]={};  // the key the lookup was made with
    char airline[24]={}; char origin[5]={}; char dest[5]={};
    char type[5]={}; char reg[9]={}; char owner[24]={};
};
struct Aircraft { bool active=false; Observation current; Fix trail[MAX_TRAIL]; size_t trailCount=0; };
class Model {
public:
    Geo center;
    bool hasCenter=false;
    Aircraft aircraft[MAX_AIRCRAFT];
    void setCenter(Geo);
    void update(const Observation*,size_t,double snapshotEpoch,uint32_t receivedMs);
    void expire(uint32_t nowMs);
    bool feedFresh(uint32_t nowMs) const;
    double nowEpoch(uint32_t nowMs) const;
    size_t activeCount() const;
private:
    bool haveSnapshot_=false;
    double snapshotEpoch_=0;
    uint32_t receivedMs_=0;
};
// Adds o to a bounded set of MAX_AIRCRAFT; once full, it replaces the farthest
// entry if o is closer, so busy skies keep the traffic nearest the receiver.
void keepNearest(Observation* set,float* distances,size_t& count,const Observation& o,float distance);
// Index of the active aircraft nearest the center and within nm, or -1.
// distanceNm (optional) receives its distance.
int nearestWithin(const Model&,float nm,float* distanceNm=nullptr);
// Lookup proxy base URL: empty (lookups off) or http://host[:port].
bool validLookupUrl(const std::string&);
bool validGeo(Geo);
Point project(Geo center,Geo target);
bool inRange(Point,float range);
constexpr unsigned RANGES[] = {5, 10, 20, 30, 50, 100, 150};  // nm
constexpr size_t RANGE_COUNT = sizeof(RANGES) / sizeof(RANGES[0]);
unsigned nextRange(unsigned current);
bool validRange(unsigned range);
std::string receiverUrl(const std::string& aircraftUrl);
bool validFeedUrl(const std::string&);
// Offset of local time from UTC, in minutes, at epochUtc, under the process
// time zone (set with setenv("TZ", ...) and tzset()). Follows daylight saving.
int localOffsetMinutes(double epochUtc);
// Format local 12-hour time ("h:MM AM", up to 8 chars) and date ("Mon D") from a UTC epoch
// (seconds since 1970) and a UTC offset in minutes. Outputs empty when the
// epoch is not yet valid (0, negative, or nonfinite).
void formatLocalTime(double epochUtc, int offsetMinutes,
                     char* timeOut, size_t timeCap,
                     char* dateOut, size_t dateCap);
}
