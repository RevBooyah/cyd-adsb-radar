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
bool validGeo(Geo);
Point project(Geo center,Geo target);
bool inRange(Point,float range);
unsigned nextRange(unsigned current);
std::string receiverUrl(const std::string& aircraftUrl);
bool validFeedUrl(const std::string&);
// Format local 12-hour time ("h:MM AM", up to 8 chars) and date ("Mon D") from a UTC epoch
// (seconds since 1970) and a UTC offset in minutes. Outputs empty when the
// epoch is not yet valid (0, negative, or nonfinite).
void formatLocalTime(double epochUtc, int offsetMinutes,
                     char* timeOut, size_t timeCap,
                     char* dateOut, size_t dateCap);
}
