#include "radar_core.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
namespace radar {
void Model::setCenter(Geo c) {
    if (!validGeo(c)) return;
    if (hasCenter && center.lat == c.lat && center.lon == c.lon) return;
    center = c;
    hasCenter = true;
    for (auto& a : aircraft) a = Aircraft{};
}
void Model::update(const Observation* observations,size_t count,double epoch,uint32_t ms) {
    if(!std::isfinite(epoch) || epoch<0 || (haveSnapshot_ && epoch<=snapshotEpoch_)) return;
    haveSnapshot_=true; snapshotEpoch_=epoch; receivedMs_=ms;
    expire(ms);
    if(!observations) return;
    for(size_t i=0;i<count;++i) {
        const Observation& o=observations[i];
        if(!validGeo(o.pos) || !std::isfinite(o.positionEpoch) || o.positionEpoch<0 ||
            o.positionEpoch>epoch || epoch-o.positionEpoch>30 || !o.hex[0]) continue;
        Aircraft* slot=nullptr;
        for(auto& a:aircraft) if(a.active && std::strncmp(a.current.hex,o.hex,8)==0) { slot=&a; break; }
        if(!slot) for(auto& a:aircraft) if(!a.active) { slot=&a; break; }
        if(!slot || (slot->active && o.positionEpoch<slot->current.positionEpoch)) continue;
        if(slot->active && o.positionEpoch-slot->current.positionEpoch>15) slot->trailCount=0;
        if(slot->trailCount==0 ||
            (o.positionEpoch-slot->trail[slot->trailCount-1].epoch>=TRAIL_SAMPLE_SECONDS &&
             (o.pos.lat!=slot->trail[slot->trailCount-1].pos.lat ||
              o.pos.lon!=slot->trail[slot->trailCount-1].pos.lon))) {
            if(slot->trailCount==MAX_TRAIL) {
                for(size_t j=1;j<MAX_TRAIL;++j) slot->trail[j-1]=slot->trail[j];
                --slot->trailCount;
            }
            Fix& fix=slot->trail[slot->trailCount++]; fix.pos=o.pos; fix.epoch=o.positionEpoch;
        }
        slot->active=true; slot->current=o;
        slot->current.hex[8]=slot->current.callsign[8]='\0';
    }
}
void Model::expire(uint32_t ms) {
    const double now=nowEpoch(ms);
    for(auto& a:aircraft) if(a.active) {
        if(now-a.current.positionEpoch>30) { a=Aircraft(); continue; }
        size_t kept=0;
        for(size_t i=0;i<a.trailCount;++i) if(now-a.trail[i].epoch<=TRAIL_SECONDS) a.trail[kept++]=a.trail[i];
        a.trailCount=kept;
    }
}
bool Model::feedFresh(uint32_t ms) const { return haveSnapshot_ && uint32_t(ms-receivedMs_)<=10000; }
double Model::nowEpoch(uint32_t ms) const { return haveSnapshot_ ? snapshotEpoch_+uint32_t(ms-receivedMs_)/1000.0 : 0; }
size_t Model::activeCount() const {
    size_t count=0; for(const auto& a:aircraft) if(a.active) ++count; return count;
}
void keepNearest(Observation* set,float* distances,size_t& count,const Observation& o,float distance) {
    size_t slot=count;
    if(count<MAX_AIRCRAFT) ++count;
    else {
        slot=static_cast<size_t>(std::max_element(distances,distances+count)-distances);
        if(!(distance<distances[slot])) return;
    }
    set[slot]=o; distances[slot]=distance;
}
bool validGeo(Geo g) {
    return std::isfinite(g.lat) && std::isfinite(g.lon) &&
        std::fabs(g.lat)<=90 && std::fabs(g.lon)<=180;
}
Point project(Geo center,Geo target) {
    Point p;
    if (!validGeo(center) || !validGeo(target)) { p.east=p.north=NAN; return p; }
    const double rad=3.14159265358979323846/180;
    const double a=center.lat*rad, b=target.lat*rad;
    const double dl=std::remainder(target.lon-center.lon,360.0)*rad;
    const double s=std::sin((b-a)/2), t=std::sin(dl/2);
    const double h=std::max(0.0,std::min(1.0,s*s+std::cos(a)*std::cos(b)*t*t));
    const double distance=3440.065*2*std::atan2(std::sqrt(h),std::sqrt(1-h));
    const double bearing=std::atan2(std::sin(dl)*std::cos(b),
        std::cos(a)*std::sin(b)-std::sin(a)*std::cos(b)*std::cos(dl));
    p.east=static_cast<float>(distance*std::sin(bearing));
    p.north=static_cast<float>(distance*std::cos(bearing));
    return p;
}
bool inRange(Point p,float range) {
    return std::isfinite(range) && range>=0 && std::isfinite(p.east) &&
        std::isfinite(p.north) && std::hypot(p.east,p.north)<=range;
}
unsigned nextRange(unsigned current) {
    for(size_t i=0;i+1<RANGE_COUNT;++i) if(current==RANGES[i]) return RANGES[i+1];
    return RANGES[0];
}
bool validRange(unsigned range) {
    for(unsigned r:RANGES) if(r==range) return true;
    return false;
}
int nearestWithin(const Model& m,float nm,float* distanceNm) {
    int best=-1; float bestD=nm;
    if(!m.hasCenter || !(nm>0)) return -1;
    for(size_t i=0;i<MAX_AIRCRAFT;++i) {
        if(!m.aircraft[i].active) continue;
        const Point p=project(m.center,m.aircraft[i].current.pos);
        const float d=std::hypot(p.east,p.north);
        if(std::isfinite(d) && d<=bestD) { bestD=d; best=static_cast<int>(i); }
    }
    if(best>=0 && distanceNm) *distanceNm=bestD;
    return best;
}
Shape shapeFor(const char* c) {
    if(!c || c[0]!='A' || !c[1] || c[2]) return SHAPE_UNKNOWN;
    switch(c[1]) {
        case '1': return SHAPE_LIGHT;
        case '2': case '3': case '6': return SHAPE_AIRLINER;
        case '4': case '5': return SHAPE_HEAVY;
        case '7': return SHAPE_ROTOR;
        default: return SHAPE_UNKNOWN;
    }
}
bool validLookupUrl(const std::string& url) {
    return url.empty() || validFeedUrl(url+"/aircraft.json");
}
bool validFeedUrl(const std::string& url) {
    const std::string suffix="/aircraft.json";
    if (url.compare(0,7,"http://")!=0 || url.size()<7+suffix.size() ||
        url.compare(url.size()-suffix.size(),suffix.size(),suffix)!=0) return false;
    for (unsigned char c:url) if (c<=32 || c>=127 || c=='@' || c=='?' || c=='#' || c=='\\') return false;
    const size_t slash=url.find('/',7);
    std::string host=url.substr(7,slash-7);
    const size_t colon=host.find(':');
    if (colon!=std::string::npos) {
        const std::string port=host.substr(colon+1);
        if (port.empty() || port.size()>5) return false;
        unsigned n=0;
        for (char c:port) { if(c<'0'||c>'9') return false; n=n*10+unsigned(c-'0'); }
        if(n==0 || n>65535) return false;
        host.resize(colon);
    }
    if(host.empty() || host.size()>253) return false;
    bool numeric=true;
    size_t start=0, labels=0;
    while(start<host.size()) {
        size_t end=host.find('.',start);
        if(end==std::string::npos) end=host.size();
        if(end==start || end-start>63 || host[start]=='-' || host[end-1]=='-') return false;
        for(size_t i=start;i<end;++i) {
            char c=host[i];
            if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-')) return false;
            if(c<'0'||c>'9') numeric=false;
        }
        ++labels; start=end+1;
    }
    if(host.back()=='.') return false;
    if(numeric) {
        if(labels!=4) return false;
        unsigned value=0;
        for(char c:host) { if(c=='.') value=0; else { value=value*10+unsigned(c-'0'); if(value>255) return false; } }
    }
    return true;
}
std::string receiverUrl(const std::string& url) {
    return validFeedUrl(url) ? url.substr(0,url.rfind('/'))+"/receiver.json" : "";
}
int localOffsetMinutes(double epochUtc) {
    if (!std::isfinite(epochUtc) || epochUtc <= 0) return 0;
    const std::time_t t = static_cast<std::time_t>(epochUtc);
    std::tm local{}, utc{};
    if (!localtime_r(&t, &local) || !gmtime_r(&t, &utc)) return 0;
    int days = local.tm_yday - utc.tm_yday;  // -1, 0 or 1, except across New Year
    if (days > 1) days = -1; else if (days < -1) days = 1;
    return days * 1440 + (local.tm_hour - utc.tm_hour) * 60 + local.tm_min - utc.tm_min;
}
void formatLocalTime(double epochUtc, int offsetMinutes,
                     char* timeOut, size_t timeCap,
                     char* dateOut, size_t dateCap) {
    static const char* MONTHS[12] = {"Jan","Feb","Mar","Apr","May","Jun",
                                     "Jul","Aug","Sep","Oct","Nov","Dec"};
    if (timeOut && timeCap) timeOut[0] = '\0';
    if (dateOut && dateCap) dateOut[0] = '\0';
    if (!std::isfinite(epochUtc) || epochUtc <= 0) return;
    const std::time_t t = static_cast<std::time_t>(epochUtc) + offsetMinutes * 60;
    const std::tm* tm = std::gmtime(&t);
    if (!tm) return;
    const int hh = tm->tm_hour, mm = tm->tm_min;
    const int mon = tm->tm_mon, mday = tm->tm_mday;
    if (timeOut && timeCap)
        std::snprintf(timeOut, timeCap, "%d:%02d %s", hh % 12 ? hh % 12 : 12, mm,
                      hh < 12 ? "AM" : "PM");
    if (dateOut && dateCap) std::snprintf(dateOut, dateCap, "%s %d", MONTHS[mon], mday);
}
}
