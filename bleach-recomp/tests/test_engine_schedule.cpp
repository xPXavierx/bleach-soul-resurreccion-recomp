// Behavioral regression for #17: overload must not be repaid with accelerated
// gameplay. No graphics device or real sleeping is needed for these deadlines.
#include "../native_engine_schedule.h"
#include <cstdio>
#include <vector>
#include <cassert>
#include <cstdlib>

static void require(bool ok,const char* message) {
    if(!ok){std::fprintf(stderr,"FAIL: %s\n",message);std::exit(1);}
}

static unsigned recovery_updates(unsigned hz,bool overload) {
    constexpr uint64_t frequency=1000000;
    BleachEngineDispatchSchedule s(0,frequency,hz);
    std::vector<uint64_t> ticks;
    uint64_t now=0,recovery=0;
    bool loaded=false;
    while(now<4000000) {
        if(!s.runnable(now,true)){now=s.wake_deadline(true);continue;}
        if(s.begin(now))ticks.push_back(now);
        s.submitted(now);
        uint64_t work=frequency/(hz*2);
        if(overload && now>=1000000 && now<2000000){work=frequency*168/(hz*100);loaded=true;}
        else if(loaded && !recovery)recovery=now;
        now+=work;
    }
    if(!overload)recovery=2000000;
    unsigned count=0;
    for(auto t:ticks)if(t>=recovery && t<recovery+250000)++count;
    std::printf("hz=%u overload=%u updates_in_recovery_250ms=%u\n",hz,(unsigned)overload,count);
    // One boundary tick is allowed in a finite observation window; a catch-up
    // burst such as the previous 63 updates at 120 Hz is not.
    require(count<=((hz+3)/4)+1,"accelerated recovery after sustained overload");
    require(count+1>=hz/4,"recovery must return to normal cadence");
    if(!overload)require(s.ticks==4*hz,"normal game-time rate changed");
    return count;
}

static void normal_and_busy(unsigned hz,uint64_t frequency,unsigned render_hz,bool ready) {
    BleachEngineDispatchSchedule s(0,frequency,render_hz);
    uint64_t now=0,end=frequency*3;
    while(now<end) {
        if(!s.runnable(now,ready)){now=s.wake_deadline(ready);continue;}
        s.begin(now);
        if(ready && s.render_due(now))s.submitted(now);
        now+=frequency/(hz*8);
    }
    require(s.ticks==3*hz,"stable rate or renderer-independent simulation changed");
    if(!ready)require(s.render.deadline==0,"busy renderer advanced the render clock");
}

int main(int argc,char** argv) {
    unsigned hz=argc>1?(unsigned)std::atoi(argv[1]):120;
    char value[16];std::snprintf(value,sizeof(value),"%u",hz);
#ifdef _WIN32
    _putenv_s("BLEACH_SIMULATION_HZ",value);
#else
    setenv("BLEACH_SIMULATION_HZ",value,1);
#endif
    require(bleach_simulation_hz()==hz,"test configuration");
    recovery_updates(hz,false);recovery_updates(hz,true);
    for(uint64_t frequency:{1000000ull,1000003ull,10000000ull}) {
        normal_and_busy(hz,frequency,hz,true);
        normal_and_busy(hz,frequency,0,true);
        normal_and_busy(hz,frequency,hz,false);
        // Small wake jitter must retain the original rational phase, without
        // gradually slowing the game by reanchoring on every late wake-up.
        BleachEngineDispatchSchedule s(0,frequency,hz);
        BleachClockDeadline ideal(0,frequency,hz);
        for(unsigned i=0;i<hz*10;i++) {
            uint64_t now=ideal.deadline+(i%5)*(frequency/hz)/20;
            require(s.begin(now),"missed normal update under small jitter");
            ideal.advance();
            require(s.simulation.deadline==ideal.deadline,"small jitter changed clock phase");
            require(!s.begin(now),"duplicate simulation update at the same timestamp");
        }
        // A pause must not produce minutes of stale gameplay or alter step size.
        uint64_t resume=s.simulation.deadline+frequency*7200;
        require(s.begin(resume),"resume did not deliver one normal step");
        require(!s.begin(resume),"pause caused an immediate catch-up burst");
        require(s.simulation.deadline>resume && s.simulation.deadline-resume<=frequency/hz+1,
                "resume did not schedule the next normal step");
        // Legacy capped scheduler uses the same simulation recovery policy.
        BleachEngineSchedule capped(0,frequency,hz);
        require(capped.begin(frequency/4),"capped scheduler did not resume");
        require(capped.simulation.deadline>frequency/4,"legacy scheduler retained stale debt");
    }
    std::printf("PASS schedule at %u Hz: stable, jitter, overload, pause, busy renderer and uncapped render\n",hz);
}
