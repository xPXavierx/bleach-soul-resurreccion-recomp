#ifndef BLEACH_NATIVE_ENGINE_SCHEDULE_H
#define BLEACH_NATIVE_ENGINE_SCHEDULE_H
#include "native_frame_clock.h"
#include <cstdlib>

/* Simulation (game update) rate. The title ships at 30 Hz; BLEACH_SIMULATION_HZ
 * (30..240, a divisor-friendly integer) is an experiment to learn whether the
 * engine scales its updates by elapsed time or advances a fixed step per tick. */
static inline unsigned bleach_simulation_hz() {
    static const unsigned hz=[] {
        const char* e=getenv("BLEACH_SIMULATION_HZ");
        const unsigned v=e?(unsigned)atoi(e):30u;
        return v>=30&&v<=240?v:30u;
    }();
    return hz;
}

/* A fixed gameplay step is not a debt to replay at CPU speed after a stall.
 * Keep sub-step wake jitter on the rational timeline, so normal scheduling
 * noise does not slow the game. Once a whole additional step is overdue,
 * reanchor at the current time and deliver ONE ordinary step. Time the game
 * could not simulate stays paused; movement, animation and timer increments
 * are never multiplied and no stale scenes are generated to repay that time.
 * This bounds recovery in both scheduling modes, independently of Present. */
struct BleachSimulationDeadline : BleachClockDeadline {
    uint64_t rebases=0, discarded_lag=0;
    BleachSimulationDeadline(uint64_t now,uint64_t frequency,uint32_t hz)
        :BleachClockDeadline(now,frequency,hz){}
    bool consume(uint64_t now) {
        if(now<deadline)return false;
        const uint64_t late=now-deadline;
        const uint64_t period=quotient+(remainder!=0);
        if(late>=period) {
            deadline=now;
            discarded_lag+=late;
            ++rebases;
        }
        // Preserve the fractional carry, including across a rebase.
        advance();return true;
    }
};

/* Independent render and fixed-step simulation timelines. Missed render
 * slots are discarded; simulation uses bounded recovery rather than bursts. */
struct BleachEngineSchedule {
    BleachClockDeadline render;
    BleachSimulationDeadline simulation;
    uint64_t frames=0, ticks=0, skipped_render_slots=0;
    BleachEngineSchedule(uint64_t now,uint64_t frequency,uint32_t rate)
        :render(now,frequency,rate),simulation(now,frequency,bleach_simulation_hz()){}
    bool begin(uint64_t now) {
        ++frames;
        bool update=simulation.consume(now);
        if(update)++ticks;
        render.advance();
        while(render.deadline<=now){render.advance();++skipped_render_slots;}
        return update;
    }
};

/* Buffer-driven dispatch keeps the simulation clock independent of presentation.
 * A busy renderer never advances the render deadline. Simulation can still
 * execute, using the game's existing rejected-submission cleanup path. */
struct BleachEngineDispatchSchedule {
    BleachClockDeadline render;
    BleachSimulationDeadline simulation;
    bool unlimited;
    uint64_t frames=0, ticks=0, skipped_render_slots=0;
    BleachEngineDispatchSchedule(uint64_t now,uint64_t frequency,uint32_t rate)
        :render(now,frequency,rate?rate:1),simulation(now,frequency,bleach_simulation_hz()),unlimited(!rate){}
    bool render_due(uint64_t now) const {return unlimited||now>=render.deadline;}
    bool runnable(uint64_t now,bool ready) const {
        return now>=simulation.deadline||(ready&&render_due(now));
    }
    uint64_t wake_deadline(bool ready) const {
        if(!ready)return simulation.deadline;
        if(unlimited)return 0;
        return render.deadline<simulation.deadline?render.deadline:simulation.deadline;
    }
    bool begin(uint64_t now) {
        ++frames;
        if(!simulation.consume(now))return false;
        ++ticks;return true;
    }
    void submitted(uint64_t now) {
        if(unlimited)return;
        render.advance();
        while(render.deadline<=now){render.advance();++skipped_render_slots;}
    }
};
#endif
