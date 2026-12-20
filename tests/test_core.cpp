#include "radar_core.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <cstring>
#include <limits>
using namespace radar;
static Geo geo(double lat,double lon) { Geo g; g.lat=lat; g.lon=lon; return g; }
static void geography() {
    assert(validGeo(geo(0,0)));
    assert(!validGeo(geo(91,0)));
    assert(!validGeo(geo(0,181)));
    assert(!validGeo(geo(NAN,0)));
    Point p=project(geo(0,179.5),geo(0,-179.5));
    assert(std::fabs(p.east-60.04)<0.1 && std::fabs(p.north)<0.01);
    p=project(geo(0,0),geo(1,0));
    assert(std::fabs(p.north-60.04)<0.1 && std::fabs(p.east)<0.01);
    assert(inRange(p,75) && !inRange(p,30));
    assert(!inRange(p,-1));
    assert(nextRange(5)==10 && nextRange(10)==20 && nextRange(20)==30 && nextRange(30)==50 && nextRange(100)==150 && nextRange(150)==5 && nextRange(0)==5);
    assert(validRange(10) && validRange(150) && !validRange(0) && !validRange(15));
    assert(shapeFor("A1")==SHAPE_LIGHT && shapeFor("A3")==SHAPE_AIRLINER && shapeFor("A5")==SHAPE_HEAVY);
    assert(shapeFor("A7")==SHAPE_ROTOR && shapeFor("B2")==SHAPE_UNKNOWN && shapeFor("")==SHAPE_UNKNOWN && shapeFor("A10")==SHAPE_UNKNOWN);
    std::puts("PASS geography");
}
static void urls() {
    assert(validFeedUrl("http://receiver.local:8080/data/aircraft.json"));
    assert(validFeedUrl("http://192.168.1.2/aircraft.json"));
    assert(validFeedUrl("http://adsb/aircraft.json"));
    const char* bad[]={"https://adsb/aircraft.json","http:///aircraft.json",
        "http://u@adsb/aircraft.json","http://adsb/aircraft.json?x",
        "http://adsb/aircraft.json#x","http://adsb:0/aircraft.json",
        "http://adsb:65536/aircraft.json","http://adsb:x/aircraft.json",
        "http://adsb:/aircraft.json","http://ad sb/aircraft.json",
        "http://adsb/aircraft.json\n","http://-adsb/aircraft.json",
        "http://a..b/aircraft.json","http://999.2.3.4/aircraft.json",
        "http://adsb/other.json","http://[::1]/aircraft.json"};
    for (const char* s:bad) { assert(!validFeedUrl(s)); assert(receiverUrl(s).empty()); }
    assert(receiverUrl("http://adsb:65535/data/aircraft.json")=="http://adsb:65535/data/receiver.json");
    assert(validLookupUrl("") && validLookupUrl("http://192.168.50.92:8091") && validLookupUrl("http://pi.local"));
    assert(!validLookupUrl("https://pi:8091") && !validLookupUrl("pi:8091") && !validLookupUrl("http://pi:8091?x"));
    std::puts("PASS urls");
}
static Observation obs(const char* id,double t,double lon=0) {
    Observation o; std::strncpy(o.hex,id,8); o.pos=geo(0,lon); o.positionEpoch=t; return o;
}
static void freshness() {
    Model m;
    assert(!m.feedFresh(0) && m.activeCount()==0 && m.nowEpoch(0)==0);
    Observation o=obs("abc123",100);
    m.update(&o,1,100,1000);
    assert(m.feedFresh(1000) && m.activeCount()==1 && m.nowEpoch(2000)==101);
    m.update(&o,1,100,9000);
    assert(!m.feedFresh(11001) && m.nowEpoch(11000)==110);
    m.update(&o,1,99,11000);
    m.update(&o,1,NAN,11000);
    assert(m.nowEpoch(12000)==111);
    m.expire(31000); assert(m.activeCount()==1);
    m.expire(31001); assert(m.activeCount()==0);
    Observation bad[]={obs("old",69),obs("nan",NAN),obs("future",101),obs("pos",100)};
    bad[3].pos.lat=INFINITY;
    Model n; n.update(bad,4,100,0); assert(n.activeCount()==0);
    Model w; const uint32_t start=UINT32_MAX-500;
    w.update(&o,1,100,start);
    assert(w.nowEpoch(499)==101 && w.feedFresh(499));
    assert(!w.feedFresh(10000));
    std::puts("PASS freshness, rejection, expiry, millis wrap");
}
static void trails() {
    Model m;
    Observation o=obs("abc123",100);
    m.update(&o,1,100,0);
    assert(m.aircraft[0].trailCount==1);
    o.positionEpoch=102; o.pos.lon=0.1; m.update(&o,1,102,2000);
    assert(m.aircraft[0].trailCount==1);       // closer than TRAIL_SAMPLE_SECONDS
    o.positionEpoch=104; o.pos.lon=0.2; m.update(&o,1,104,4000);
    assert(m.aircraft[0].trailCount==2);
    o.positionEpoch=108; m.update(&o,1,108,8000);
    assert(m.aircraft[0].trailCount==2);       // position unchanged
    o.positionEpoch=105; o.pos.lon=0.3; m.update(&o,1,109,9000);
    assert(m.aircraft[0].current.positionEpoch==108 && m.aircraft[0].trailCount==2);
    o.positionEpoch=124; o.pos.lon=0.4; m.update(&o,1,124,24000);
    assert(m.aircraft[0].trailCount==1 && m.aircraft[0].trail[0].epoch==124);
    for(int t=128;t<=280;t+=4) {
        o.positionEpoch=t; o.pos.lon+=0.01; m.update(&o,1,t,uint32_t(t-100)*1000);
    }
    const Aircraft& a=m.aircraft[0];
    // A two-minute trail: storage holds it, and nothing older survives.
    assert(a.trailCount<=MAX_TRAIL && a.trailCount>24);
    for(size_t i=0;i<a.trailCount;++i) assert(a.trail[i].epoch>=160);
    m.expire(190000);
    for(size_t i=0;i<a.trailCount;++i) assert(a.trail[i].epoch>=170);
    m.expire(215000); assert(m.activeCount()==0 && a.trailCount==0);
    std::puts("PASS sampled trails, gaps, pruning");
}
static void center() {
    Model m;
    assert(!m.hasCenter);
    m.setCenter(geo(51,0));
    assert(m.hasCenter && m.center.lat==51 && m.center.lon==0);
    Observation o=obs("abc123",100);
    m.update(&o,1,100,0);
    assert(m.activeCount()==1);
    m.setCenter(geo(51,0));            // identical -> keep aircraft/trails
    assert(m.activeCount()==1);
    m.setCenter(geo(52,0));            // changed -> clear
    assert(m.hasCenter && m.activeCount()==0);
    m.setCenter(geo(NAN,0));           // invalid -> rejected, center unchanged
    assert(m.center.lat==52 && m.hasCenter);
    std::puts("PASS center");
}
static void timefmt() {
    char t[9], d[12];
    formatLocalTime(86400, 0, t, sizeof(t), d, sizeof(d));   // 1970-01-02 00:00 UTC
    assert(std::strcmp(t,"12:00 AM")==0 && std::strcmp(d,"Jan 2")==0);
    formatLocalTime(86400, -300, t, sizeof(t), d, sizeof(d)); // UTC-5 -> 01-01 19:00
    assert(std::strcmp(t,"7:00 PM")==0 && std::strcmp(d,"Jan 1")==0);
    formatLocalTime(86400, 330, t, sizeof(t), d, sizeof(d));  // UTC+5:30 -> 01-02 05:30
    assert(std::strcmp(t,"5:30 AM")==0 && std::strcmp(d,"Jan 2")==0);
    formatLocalTime(86400, 12*60, t, sizeof(t), d, sizeof(d)); // noon
    assert(std::strcmp(t,"12:00 PM")==0);
    formatLocalTime(86400, 12*60-1, t, sizeof(t), d, sizeof(d));
    assert(std::strcmp(t,"11:59 AM")==0);
    formatLocalTime(0, 0, t, sizeof(t), d, sizeof(d));        // 0 = no time yet
    assert(t[0]==0 && d[0]==0);
    formatLocalTime(NAN, 0, t, sizeof(t), d, sizeof(d));
    assert(t[0]==0 && d[0]==0);
    formatLocalTime(-1, 0, t, sizeof(t), d, sizeof(d));
    assert(t[0]==0 && d[0]==0);
    std::puts("PASS time format");
}
static void nearest() {
    static Observation kept[MAX_AIRCRAFT]; float dist[MAX_AIRCRAFT]; size_t n=0;
    for(size_t i=0;i<MAX_AIRCRAFT;++i) keepNearest(kept,dist,n,obs("far",100),100.0f+i);
    assert(n==MAX_AIRCRAFT);
    keepNearest(kept,dist,n,obs("toofar",100),500);   // farther than all: dropped
    for(size_t i=0;i<n;++i) assert(std::strcmp(kept[i].hex,"far")==0);
    keepNearest(kept,dist,n,obs("near",100),5);       // replaces the farthest
    size_t found=0;
    for(size_t i=0;i<n;++i) {
        assert(dist[i]<100.0f+MAX_AIRCRAFT-1);
        if(std::strcmp(kept[i].hex,"near")==0) ++found;
    }
    assert(n==MAX_AIRCRAFT && found==1);
    std::puts("PASS nearest aircraft kept");
}
static void nearestDetail() {
    Model m; m.setCenter(geo(0,0));
    assert(nearestWithin(m,5)==-1);
    // 0.05 deg of longitude at the equator is 3 nm; 0.02 deg is 1.2 nm.
    Observation o[2]={obs("aaaaaa",100,0.05),obs("bbbbbb",100,0.02)};
    m.update(o,2,100,0);
    float d=0;
    const int i=nearestWithin(m,5,&d);
    assert(i>=0 && std::strcmp(m.aircraft[i].current.hex,"bbbbbb")==0 && std::fabs(d-1.2f)<0.05f);
    assert(nearestWithin(m,1)==-1 && nearestWithin(m,0)==-1);
    std::puts("PASS nearest within detail distance");
}
static void zones() {
    setenv("TZ","MST7MDT,M3.2.0,M11.1.0",1); tzset();
    assert(localOffsetMinutes(1797800000)==-420);  // 20 Dec 2026: standard time
    assert(localOffsetMinutes(1782900000)==-360);  // 1 Jul 2026: daylight time
    assert(localOffsetMinutes(1798761600+3600)==-420);  // 1 Jan 2027 01:00 UTC: still 31 Dec locally
    assert(localOffsetMinutes(0)==0);
    setenv("TZ","CET-1CEST,M3.5.0,M10.5.0/3",1); tzset();
    assert(localOffsetMinutes(1798761600-1800)==60);  // 31 Dec 23:30 UTC: already 1 Jan locally
    std::puts("PASS time zones");
}
int main() {
    zones();
    nearest(); nearestDetail(); geography(); urls(); freshness(); trails(); center(); timefmt(); }
