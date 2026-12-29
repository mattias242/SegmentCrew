#include "../../src/UsbWifi.hpp"
#include <unity.h>
#include "ClockFace.hpp"
#include "Demo.hpp"
#include "Crew.hpp"
#include "Readout.hpp"
#include "Zones.hpp"
#include <stdlib.h>
#include <initializer_list>
using namespace scene;

void setUp() {}
void tearDown() {}

void digits() {
    const Mask expected[] = {63,6,91,79,102,109,125,7,127,111};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected,masks,10);
    const Mask zero[] = {63,63,63,63}, early[] = {63,6,63,109}, late[] = {91,79,109,111};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(zero,format(0,0).digits,4);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(early,format(1,5).digits,4);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(late,format(23,59).digits,4);
}

void transitions() {
    for (Mask a : masks) for (Mask b : masks) {
        auto change = diff(a,b);
        TEST_ASSERT_EQUAL(b,(a & ~change.removed) | change.added);
        TEST_ASSERT_EQUAL(a & b,change.unchanged);
        TEST_ASSERT_EQUAL(a ^ b,change.removed | change.added);
        TEST_ASSERT_EQUAL(0,(change.removed & b) | (change.added & a));
    }
    TEST_ASSERT_EQUAL(1<<E,diff(masks[8],masks[9]).removed);
    TEST_ASSERT_EQUAL(4,diff(masks[1],masks[2]).removed);
    TEST_ASSERT_EQUAL(89,diff(masks[1],masks[2]).added);
}

void rollover(Face oldFace, Face next, Face removed, Face added) {
    for (int i=0;i<4;++i) {
        auto change = diff(oldFace.digits[i],next.digits[i]);
        TEST_ASSERT_EQUAL(removed.digits[i],change.removed);
        TEST_ASSERT_EQUAL(added.digits[i],change.added);
    }
}

void rollovers() {
    rollover(format(9,59),format(10,0),{{57,64,64,64}},{{0,16,18,16}});
    rollover(format(23,59),format(0,0),{{64,64,64,64}},{{36,48,18,16}});
}

void geometry() {
    Scene face(format(0,0));
    for (unsigned d=0;d<4;++d) for (unsigned i=0;i<7;++i) {
        auto &piece = face.pieces[d][i];
        TEST_ASSERT_EQUAL(d,piece.digit);
        TEST_ASSERT_EQUAL(i,piece.id);
        TEST_ASSERT_EQUAL(i!=G,piece.visible);
        for (unsigned j=0;j<6;++j) {
            auto p = piece.vertex(j);
            TEST_ASSERT_TRUE(p.x>=22 && p.x<=298 && p.y>=65 && p.y<=165);
        }
    }
    face.pieces[0][A].offset = {3,-2};
    TEST_ASSERT_EQUAL(34,face.pieces[0][A].vertex(0).x);
    TEST_ASSERT_EQUAL(63,face.pieces[0][A].vertex(0).y);
    TEST_ASSERT_EQUAL(91,face.pieces[1][A].vertex(0).x);
}

void liveReading() {
    tm fake{};
    for (int second=0; second<86400; ++second) {
        fake.tm_hour = second / 3600;
        fake.tm_min = second / 60 % 60;
        fake.tm_sec = second % 60;
        auto result = reading(fake);
        auto expected = format(fake.tm_hour,fake.tm_min);
        TEST_ASSERT_EQUAL_UINT8_ARRAY(expected.digits,result.face.digits,4);
        TEST_ASSERT_EQUAL(second%2==0,result.dots);
    }
}

void slimmerBars() {
    Scene face(format(8,8));
    for (auto &digit : face.pieces) for (auto &piece : digit) {
        const bool horizontal = piece.id==A || piece.id==D || piece.id==G;
        int low=320, high=0;
        for (unsigned i=0;i<6;++i) {
            auto p = piece.vertex(i,true);
            int v = horizontal ? p.y : p.x;
            if (v<low) low=v;
            if (v>high) high=v;
        }
        TEST_ASSERT_EQUAL(11,high-low);
    }
}

#ifndef _WIN32
void sydneyChange(time_t epoch, int before, int after) {
    tm local{};
    time_t prior=epoch-1;
    localtime_r(&prior,&local);
    TEST_ASSERT_EQUAL(before,local.tm_hour);
    TEST_ASSERT_EQUAL(59,local.tm_min);
    TEST_ASSERT_FALSE(reading(local).dots);
    localtime_r(&epoch,&local);
    TEST_ASSERT_EQUAL(after,local.tm_hour);
    TEST_ASSERT_EQUAL(0,local.tm_min);
    TEST_ASSERT_TRUE(reading(local).dots);
}

void daylightSaving() {
    setenv("TZ",sydney,1);
    tzset();
    sydneyChange(1775318400,2,2); // April 2026, 02:59:59 AEDT to 02:00 AEST.
    sydneyChange(1791043200,1,3); // October 2026, 01:59:59 AEST to 03:00 AEDT.
}
#endif

void ladderDemo() {
    auto pickup = demo::pose(7000);
    TEST_ASSERT_TRUE(pickup.carrying);
    TEST_ASSERT_EQUAL(0,pickup.offset.x);
    TEST_ASSERT_EQUAL(0,pickup.offset.y);
    TEST_ASSERT_EQUAL(156,pickup.feet);
    TEST_ASSERT_EQUAL_FLOAT(1,pickup.lift);
    for (unsigned t=0;t<demo::period;t+=50) {
        auto p = demo::pose(t);
        TEST_ASSERT_EQUAL(t>=7000,p.carrying);
        if (p.feet<215) TEST_ASSERT_EQUAL_FLOAT(1,p.lift);
        if (t>=12600) TEST_ASSERT_TRUE(246+p.offset.x>=320);
    }
    TEST_ASSERT_EQUAL(masks[9],demo::start.digits[3] & ~demo::change.removed);
    TEST_ASSERT_FALSE(demo::pose(demo::period).carrying);
}

void checkShift(Face oldTime,Face nextTime,unsigned seed) {
    crew::Plan plan;
    plan.make(oldTime,nextTime,seed);
    auto initial=plan.stationary(0);
    auto target=plan.stationary(crew::boundary);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(oldTime.digits,initial.digits,4);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(nextTime.digits,target.digits,4);
    int removed=0,added=0;
    Mask assigned[4]={};
    for(int i=0;i<plan.count;++i) {
        const auto &j=plan.jobs[i];
        int bit=1<<j.id();
        TEST_ASSERT_FALSE(assigned[j.digit()]&bit);
        assigned[j.digit()]|=bit;
        TEST_ASSERT_EQUAL(j.install,bool(nextTime.digits[j.digit()]&bit));
        if(j.install) ++added; else ++removed;
        if(j.mate>=0) {
            const auto &mate=plan.jobs[j.mate];
            TEST_ASSERT_EQUAL(i,mate.mate);
            TEST_ASSERT_TRUE(j.install!=mate.install);
            auto a=crew::pose(plan,i,7000), b=crew::pose(plan,j.mate,7000);
            TEST_ASSERT_EQUAL(a.load.x,b.load.x);
            TEST_ASSERT_EQUAL(a.load.y,b.load.y);
            TEST_ASSERT_EQUAL(j.install,a.carrying);
        }
        TEST_ASSERT_TRUE(j.delay>=plan.first && j.delay<j.arrival);
        TEST_ASSERT_TRUE(j.arrival<=j.latestArrival());
        if(j.passY) {
            auto a=crew::pose(plan,i,crew::exchange);
            auto b=crew::pose(plan,j.mate,crew::exchange);
            TEST_ASSERT_TRUE(a.feet<a.ground && a.ladder<a.feet);
            TEST_ASSERT_EQUAL(a.feet,b.feet);
            TEST_ASSERT_EQUAL(24,abs(a.x-b.x));
            TEST_ASSERT_EQUAL(a.load.x,a.x+7*a.direction+a.reach);
            TEST_ASSERT_EQUAL(j.passY,a.load.y);
            TEST_ASSERT_EQUAL_FLOAT(0,a.angle);
            TEST_ASSERT_EQUAL(a.carrying,crew::pose(plan,j.mate,crew::exchange-1).carrying);
        }
        auto entering=crew::pose(plan,i,plan.first);
        TEST_ASSERT_EQUAL(j.install && j.mate<0,entering.carrying);
        TEST_ASSERT_TRUE(entering.x<0 || entering.x>=320);
        auto leaving=crew::pose(plan,i,plan.finish);
        TEST_ASSERT_EQUAL(!j.install && j.mate<0,leaving.carrying);
        TEST_ASSERT_TRUE(leaving.x<0 || leaving.x>=320);
    }
    for(int d=0;d<4;++d)
        TEST_ASSERT_EQUAL(oldTime.digits[d]^nextTime.digits[d],assigned[d]);
    TEST_ASSERT_EQUAL(added<removed?added:removed,plan.pairs);
    TEST_ASSERT_EQUAL(added,plan.additions);
    // Stock on the clock and in hands is conserved, even at handoff.
    int stock=added-plan.pairs;
    for(auto m:oldTime.digits) stock+=__builtin_popcount(m);
    for(int t : {0,3999,4000,5399,5400,6999,7000,9999,10000,12000,plan.finish-1}) {
        int bars=0;
        auto fixed=plan.stationary(t);
        for(auto m:fixed.digits) bars+=__builtin_popcount(m);
        for(int i=0;i<plan.count;++i) bars+=crew::pose(plan,i,t).carrying;
        TEST_ASSERT_EQUAL(stock,bars);
    }
}

void everyMinute() {
    for(int m=0;m<1440;++m) {
        int n=(m+1)%1440;
        checkShift(format(m/60,m%60),format(n/60,n%60),m);
    }
}

void staggeredExits() {
    for(int m=0;m<1440;++m) {
        int n=(m+1)%1440;
        crew::Plan p;
        p.make(format(m/60,m%60),format(n/60,n%60),m*9943u);
        for(int i=0;i<p.count;++i) {
            const auto &a=p.jobs[i];
            TEST_ASSERT_TRUE(a.leave>=crew::firstExit && a.clearAt()<=p.finish);
            TEST_ASSERT_EQUAL(a.base,crew::pose(p,i,a.leave).x);
            TEST_ASSERT_EQUAL(a.exitX,crew::pose(p,i,a.clearAt()).x);
            for(int k=0;k<i;++k) {
                const auto &b=p.jobs[k];
                TEST_ASSERT_TRUE(abs(a.leave-b.leave)>=(a.exitX==b.exitX?600:300));
                int start=a.leave>b.leave?a.leave:b.leave;
                for(int t=start;t<a.clearAt() && t<b.clearAt();t+=50) {
                    int x=crew::pose(p,i,t).x, y=crew::pose(p,k,t).x;
                    TEST_ASSERT_TRUE(abs(x-y)>=16);
                }
            }
        }
    }
}

void crowdedEntrances() {
    int busy=0, close=0;
    for(int m=0;m<1440;++m) {
        int n=(m+1)%1440;
        crew::Plan plan;
        plan.make(format(m/60,m%60),format(n/60,n%60),m*9943u);
        if(plan.count<=5) continue;
        ++busy;
        TEST_ASSERT_EQUAL(-crew::lead,plan.first);
        for(int i=0;i<plan.count;++i) for(int k=0;k<i;++k) {
            auto &a=plan.jobs[i], &b=plan.jobs[k];
            if(a.edge==b.edge) TEST_ASSERT_TRUE(abs(a.delay-b.delay)>=500);
            for(int t=plan.first;t<a.arrival && t<b.arrival;t+=50) {
                int x=a.walkX(t),y=b.walkX(t);
                if(x>=0 && x<320 && y>=0 && y<320 && abs(x-y)<16) ++close;
            }
        }
    }
    TEST_ASSERT_EQUAL(72,busy);
    TEST_ASSERT_TRUE(close<busy);
}

void ladderTransfers() {
    crew::Plan p;
    p.make(format(14,22),format(14,23),7);
    TEST_ASSERT_EQUAL(1,p.passes);
    TEST_ASSERT_EQUAL(2,p.count);
    p.make(format(9,59),format(10,0),73);
    TEST_ASSERT_TRUE(p.passes>0 && p.pairs>p.passes);
}

void clockCorrections() {
    checkShift(format(1,59),format(3,0),42);
    checkShift(format(2,59),format(2,0),43);
    checkShift(format(9,59),format(10,0),44);
    checkShift(format(23,59),format(0,0),45);
    checkShift(format(12,30),format(12,30),46);
}

void outlinedClock() {
    for(int h=0;h<24;++h) for(int m=0;m<10;++m) {
        Face f=format(h,m);
        TEST_ASSERT_EQUAL(0x3f,f.digits[2]);
        TEST_ASSERT_EQUAL(masks[m],f.digits[3]);
    }
    for(int id=0;id<7;++id) {
        int low=320,high=0;
        for(auto v:crewBars[id]) {
            int n=(id==A || id==D || id==G)?v.y:v.x;
            if(n<low) low=n;
            if(n>high) high=n;
        }
        TEST_ASSERT_EQUAL(9,high-low);
    }
}

void headerFormat() {
    readout::Line line;
    TEST_ASSERT_EQUAL_STRING("--:--:--",line.clock);
    TEST_ASSERT_EQUAL_STRING("--/--/----",line.date);
    tm t{};
    t.tm_year=124;
    t.tm_mon=1;
    t.tm_mday=29;
    t.tm_hour=3;
    t.tm_min=5;
    t.tm_sec=7;
    line.set(t);
    TEST_ASSERT_EQUAL_STRING("03:05:07",line.clock);
    TEST_ASSERT_EQUAL_STRING("29/02/2024",line.date);
    t.tm_mon=11;
    t.tm_mday=31;
    t.tm_hour=23;
    t.tm_min=59;
    t.tm_sec=59;
    line.set(t);
    TEST_ASSERT_EQUAL_STRING("23:59:59",line.clock);
    TEST_ASSERT_EQUAL_STRING("31/12/2024",line.date);
    ++t.tm_sec;
    t.tm_isdst=-1;
    mktime(&t);
    line.set(t);
    TEST_ASSERT_EQUAL_STRING("00:00:00",line.clock);
    TEST_ASSERT_EQUAL_STRING("01/01/2025",line.date);
}

void sharedSurplusCart() {
    // 08 -> 09 removes segment E with no additions: one pure surplus worker.
    crew::Plan p;
    p.make(format(8,8),format(8,9),3);
    TEST_ASSERT_EQUAL(1,p.cartStops);
    int w=p.route[0];
    TEST_ASSERT_EQUAL(0,p.jobs[w].cartStop);
    TEST_ASSERT_FALSE(crew::pose(p,w,p.stow[0]).onCart);
    auto stowed=crew::pose(p,w,p.stow[0]+400);
    TEST_ASSERT_TRUE(stowed.onCart);
    // The bar stays accounted for, but now rides on the driver's cart.
    TEST_ASSERT_TRUE(stowed.carrying);
    auto dp=crew::driverPose(p,p.stow[0]+400);
    TEST_ASSERT_EQUAL(dp.cartX,stowed.load.x);
    TEST_ASSERT_EQUAL(dp.ground-12,stowed.load.y);
    TEST_ASSERT_EQUAL_FLOAT(0,stowed.angle);
    auto done=crew::pose(p,w,p.finish);
    TEST_ASSERT_TRUE(done.load.x<0 || done.load.x>=320);
    TEST_ASSERT_TRUE(crew::driverPose(p,p.finish).cartX<0 ||
                     crew::driverPose(p,p.finish).cartX>=320);
    // No surplus, no cart.
    crew::Plan q;
    q.make(format(14,22),format(14,23),7);
    TEST_ASSERT_EQUAL(0,q.cartStops);
    // Multi-stop routes are monotone and every surplus worker is collected.
    int multi=0;
    for(int m=0;m<1440 && !multi;++m) {
        int n=(m+1)%1440;
        crew::Plan r;
        r.make(format(m/60,m%60),format(n/60,n%60),m*9943u);
        if(r.cartStops<2) continue;
        multi=1;
        int collected=0;
        for(int i=0;i<r.count;++i) {
            const auto &j=r.jobs[i];
            bool surplus=!j.install && j.mate<0;
            TEST_ASSERT_EQUAL(surplus,j.cartStop>=0);
            if(surplus) ++collected;
        }
        TEST_ASSERT_EQUAL(r.cartStops,collected);
        for(int s=1;s<r.cartStops;++s) {
            TEST_ASSERT_TRUE((r.stopX[s]-r.stopX[s-1])*r.routeDir>=0);
            int travel=crew::distance(r.stopX[s]-r.stopX[s-1])*crew::msPerPixel;
            TEST_ASSERT_TRUE(r.stow[s]>=r.stow[s-1]+400+travel-1);
        }
    }
    TEST_ASSERT_TRUE(multi);
}

void automaticOffsets() {
    TEST_ASSERT_NULL(zones::find("Australia/Unknown"));
    TEST_ASSERT_NULL(zones::find(nullptr));
    const auto syd=zones::find("Australia/Sydney");
    TEST_ASSERT_NOT_NULL(syd);
    TEST_ASSERT_EQUAL(39600,zones::offset(*syd,1775318399));
    TEST_ASSERT_EQUAL(36000,zones::offset(*syd,1775318400));
    TEST_ASSERT_EQUAL(36000,zones::offset(*syd,1791043199));
    TEST_ASSERT_EQUAL(39600,zones::offset(*syd,1791043200));
    TEST_ASSERT_EQUAL(36000,zones::offset(*zones::find("Australia/Brisbane"),1791043200));
    TEST_ASSERT_EQUAL(20700,zones::offset(*zones::find("Asia/Kathmandu"),1791043200));
    TEST_ASSERT_EQUAL(-18000,zones::offset(*zones::find("America/New_York"),1772953199));
    TEST_ASSERT_EQUAL(-14400,zones::offset(*zones::find("America/New_York"),1772953200));
}

void lookupRetries() {
    zones::Lookup job;
    TEST_ASSERT_FALSE(job.start(0));
    job.connect();
    TEST_ASSERT_TRUE(job.start(10));
    TEST_ASSERT_FALSE(job.start(20));
    job.connect();
    TEST_ASSERT_FALSE(job.finish(true)); // Reply belongs to previous connection
    TEST_ASSERT_TRUE(job.start(50));
    TEST_ASSERT_FALSE(job.finish(false));
    TEST_ASSERT_FALSE(job.start(600049));
    TEST_ASSERT_TRUE(job.start(600050));
    TEST_ASSERT_TRUE(job.finish(true));
    TEST_ASSERT_FALSE(job.start(1200050));
    job.connect();
    TEST_ASSERT_TRUE(job.start(1200051));
}

void usbSetup() {
    usbwifi::Session session;
    phone::Profiles saved{}, written{};
    saved.remember({"Old","test-password"});
    unsigned writes=0;
    auto send=[&](const char *line) {
        return session.command(line,saved,[&](const phone::Profiles &list){
            written=list;
            ++writes;
            return true;
        });
    };
    TEST_ASSERT_NULL(send("SCW1 SAVE"));
    TEST_ASSERT_EQUAL_STRING("SCW1 READY",send("SCW1 HELLO"));
    TEST_ASSERT_EQUAL_STRING("SCW1 OK",send("SCW1 BEGIN M2"));
    TEST_ASSERT_EQUAL_STRING("SCW1 OK",send("SCW1 ADD 436166c3a9:3132333435363738"));
    TEST_ASSERT_EQUAL_STRING("SCW1 OK",send("SCW1 ADD 46726565:"));
    TEST_ASSERT_EQUAL_STRING("SCW1 SAVED",send("SCW1 SAVE"));
    TEST_ASSERT_EQUAL(3,written.count);
    TEST_ASSERT_EQUAL_STRING("Café",written.entries[0].ssid);
    TEST_ASSERT_EQUAL_STRING("12345678",written.entries[0].password);
    TEST_ASSERT_EQUAL_STRING("Free",written.entries[1].ssid);
    TEST_ASSERT_EQUAL_STRING("Old",written.entries[2].ssid);
    send("SCW1 HELLO"); send("SCW1 BEGIN R1"); send("SCW1 ADD 41:");
    TEST_ASSERT_EQUAL_STRING("SCW1 SAVED",send("SCW1 SAVE"));
    TEST_ASSERT_EQUAL(1,written.count);
    send("SCW1 HELLO"); send("SCW1 BEGIN M2"); send("SCW1 ADD 41:");
    TEST_ASSERT_EQUAL_STRING("SCW1 INVALID",send("SCW1 ADD 41:"));
    TEST_ASSERT_NULL(send("SCW1 SAVE"));
    for(auto bad:{"SCW1 ADD 00:","SCW1 ADD 41:31","SCW1 ADD :","SCW1 ADD 0:","SCW1 ADD xx:"}) {
        send("SCW1 HELLO"); send("SCW1 BEGIN M1");
        TEST_ASSERT_EQUAL_STRING("SCW1 INVALID",send(bad));
    }
    send("SCW1 HELLO"); send("SCW1 BEGIN R2"); send("SCW1 ADD 41:");
    TEST_ASSERT_EQUAL_STRING("SCW1 INVALID",send("SCW1 SAVE"));
    for(char c='1';c<='7';++c) {
        phone::Entry e={"test0","sample-key"};
        e.ssid[4]=c;
        saved.remember(e);
    }
    send("SCW1 HELLO"); send("SCW1 BEGIN M1"); send("SCW1 ADD 41:");
    TEST_ASSERT_EQUAL_STRING("SCW1 FULL",send("SCW1 SAVE"));
    TEST_ASSERT_EQUAL(2,writes);
    send("SCW1 HELLO"); send("SCW1 BEGIN M1"); send("SCW1 ADD 4f6c64:");
    TEST_ASSERT_EQUAL_STRING("SCW1 SAVED",send("SCW1 SAVE"));
    TEST_ASSERT_EQUAL(8,written.count);
    TEST_ASSERT_EQUAL_STRING("",written.entries[0].password);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(sharedSurplusCart);
    RUN_TEST(usbSetup);
    RUN_TEST(automaticOffsets);
    RUN_TEST(lookupRetries);
    RUN_TEST(outlinedClock);
    RUN_TEST(headerFormat);
    RUN_TEST(staggeredExits);
    RUN_TEST(crowdedEntrances);
    RUN_TEST(ladderTransfers);
    RUN_TEST(everyMinute);
    RUN_TEST(clockCorrections);
    RUN_TEST(ladderDemo);
    RUN_TEST(digits);
    RUN_TEST(transitions);
    RUN_TEST(rollovers);
    RUN_TEST(geometry);
    RUN_TEST(liveReading);
    RUN_TEST(slimmerBars);
#ifndef _WIN32
    RUN_TEST(daylightSaving);
#endif
    return UNITY_END();
}
