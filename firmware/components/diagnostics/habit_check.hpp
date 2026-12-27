#pragma once
#include "stroke_check.hpp"
#include "inference_engine/portable_habits.hpp"

namespace bridge::check::habit {
struct Sample { unsigned id,ms; Features x; };
#include "habit_samples.hpp"
#ifdef GLASS5IDE_PERSONAL_CHECK
#include "local_habit.hpp"
#else
#include "habit_demo.hpp"
#endif
static_assert(sizeof(packed)==PortableHabits::size);
struct Scores { unsigned total=0,base=0,personal=0,fixed=0,harmed=0,rejected=0; };
// Only labelled synthetic vectors. No ticket, draft or HID controller.
inline Scores compare(const Habits& profile) {
    Classifier model(trained);
    Scores scores;
    for(const auto& sample:samples) {
        auto p=model.predict(sample.x);
        int id=profile.choose(p,sample.x,sample.ms);
        if(id!=p.id && !model.permitsRunner(id,sample.x)) id=p.id;
        bool before=p.id==int(sample.id),after=id==int(sample.id);
        ++scores.total;
        scores.base+=before;
        scores.personal+=after;
        scores.fixed+=!before && after;
        scores.harmed+=before && !after;
        scores.rejected+=p.id<0;
    }
    return scores;
}
}
