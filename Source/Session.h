#pragma once
#include "Player.h"
#if BA_VOCAL
 #include "Chants.h"
#else
 #include "Drums.h"
#endif
#include <memory>
#include <thread>
#include <chrono>

namespace ba {
constexpr bool gang=BA_VOCAL!=0;
constexpr auto name=gang ? "BA Gang" : "BA Phase";
enum Stage { ready, armed, analysing, matched, missed, reference, incomplete };

// The audio thread owns the raw buffer only in state 2. Its size is fixed
// before arming. The worker must disarm before reading or freeing any samples.
struct Capture {
    std::vector<float> mono;
    std::atomic<int> gate{0}, elapsed{0};
    std::atomic<bool> done{false}, badClock{false};
    double rate=0;
    int stride=1, used=0;
    int64_t first=0, frames=0;
    float sum=0;
    void init() {
        mono.assign(2304000,0.f);
        rate=0; stride=1; used=0; frames=0; sum=0;
        elapsed=0;done=false;badClock=false;
    }
    void write(const float* const* audio,int nc,int n,int64_t pos,double sr,bool clock,bool play) {
        int expect=1;
        if (gate.load()!=1 || done.load() || !gate.compare_exchange_strong(expect,2)) return;
        if (!clock || sr<8000 || sr>192000 || !std::isfinite(sr) || nc<1) {
            badClock=true;done=true;
        } else if (!play) {
            if (frames) done=true;
        } else if(n>0) {
            if(!rate) {
                first=pos;rate=sr;
                stride=gang ? std::max(1,int(std::round(rate/10000))) : 1;
                // Align decimator phase across tracks with different region starts.
                first-=((first%stride)+stride)%stride;
                frames=pos-first;
            }
            auto gap=pos-(first+frames);
            if (rate!=sr) {badClock=true;done=true;}
            else if(gap < -1 || gap > rate*duration(gang)) done=true;
            else {
                if (gap>1) {frames+=gap;sum=0;used=int(frames/stride);}
                int limit=std::min(int(mono.size()),int(rate*duration(gang)/stride));
                for(int i=0;i<n && used<limit;i++) {
                    float x=nc==1 ? audio[0][i] : .5f*(audio[0][i]+audio[1][i]);
                    sum+=std::isfinite(x)?x:0.f;
                    if(++frames%stride==0) {mono[used++]=sum/stride;sum=0;}
                }
                elapsed=int(1000.*std::min(used,limit)*stride/rate);
                if(used>=limit){used=limit;done=true;}
            }
        }
        gate.store(1);
    }
    bool close() {
        int open=1;
        return gate.compare_exchange_strong(open,0) || open==0;
    }
    void clear(){ std::vector<float>().swap(mono); }
};

struct Node {
    std::atomic<int> group{0}, strength{85}, revision{0};
    std::atomic<bool> guide{false}, enabled{true}, active{true};
    std::atomic<Stage> stage{ready};
    Plans plans;
    Capture capture;
    int serial=0;
    std::mutex state;
    juce::String label;
    juce::String title() {
        std::lock_guard<std::mutex> lock(state);
        return label.isEmpty() ? juce::String(gang?"Voice ":"Mic ")+juce::String(serial) : label;
    }
    void clear() {
        std::lock_guard<std::mutex> lock(state);
        plans.publish({});stage=ready;++revision;
    }
};
using Ptr=std::shared_ptr<Node>;
using List=std::vector<Ptr>;

inline Plan compare(const Capture& a,const Capture& b) {
    auto failure=[](PhaseIssue why) { Plan p;p.phase.issue=why;return p; };
    if(!b.used && !b.badClock)return failure(PhaseIssue::track);
    if(a.badClock||b.badClock||a.rate<=0||a.rate!=b.rate||a.stride!=b.stride) return failure(PhaseIssue::clock);
    int64_t start=std::max(a.first,b.first);
    auto left=(start-a.first)/a.stride,right=(start-b.first)/a.stride;
    if(left>=a.used||right>=b.used)return failure(PhaseIssue::clock);
    int len=int(std::min(a.used-left,b.used-right));
    auto rate=a.rate/a.stride;
    auto x=a.mono.data()+left,y=b.mono.data()+right;
   #if BA_VOCAL
    return buildPlan(chants(x,y,len,rate),y,len,rate,start/a.rate);
   #else
    Plan p;p.phase=drums(x,y,len,rate);p.matched=p.phase.layers;return p;
   #endif
}

// Exactly one analysis per plug-in type, in the background. A session
// outlives a closed editor. It never owns the processors or touches the GUI.
struct Job {
    List list;
    std::vector<int> versions;
    std::atomic<bool> finish{false},cancel{false},busy{true};
    void run() {
        using namespace std::chrono;
        auto last=steady_clock::now();
        int prior=0;
        auto& source=list.front()->capture;
        while(!finish && !cancel && !source.done) {
            if(!list.front()->active) {cancel=true;break;}
            auto current=source.elapsed.load();
            if(prior!=current){prior=current;last=steady_clock::now();}
            if(steady_clock::now()-last > (prior ? milliseconds(1500):milliseconds(90000))) break;
            std::this_thread::sleep_for(milliseconds(35));
        }
        // Give parallel host render threads time to finish the last blocks.
        if(!cancel) std::this_thread::sleep_for(milliseconds(60));
        for(auto& n:list) {
            while(!n->capture.close()) std::this_thread::sleep_for(milliseconds(1));
            n->stage=analysing;
        }
        bool usable=!source.badClock && source.elapsed>=150;
        std::vector<Plan> results(list.size());
        if(usable && !cancel) {
            for(size_t i=1;i<list.size() && !cancel;++i)
                results[i]=compare(source,list[i]->capture);
        }
        for(auto& n:list) n->capture.clear();
        for(size_t i=0;i<list.size();++i) {
            auto& n=*list[i];
            std::lock_guard<std::mutex> lock(n.state);
            if(n.revision!=versions[i]) continue;
            if(!usable || cancel) {n.stage=incomplete;continue;}
            n.plans.publish(results[i]);
            n.stage=i==0?reference:(results[i].valid()?matched:missed);
            ++n.revision;
        }
        busy=false;
    }
};

struct Hub {
    std::mutex registry;
    int serial=0;
    std::vector<std::weak_ptr<Node>> all;
    std::shared_ptr<Job> current;
    juce::ThreadPool pool{1};
    ~Hub() {
        if(current) current->cancel=true;
        pool.removeAllJobs(false,-1);
    }
    Ptr attach() {
        auto n=std::make_shared<Node>();
        std::lock_guard<std::mutex> lock(registry);
        n->serial=++serial;
        all.erase(std::remove_if(all.begin(),all.end(),[](auto& w){return w.expired();}),all.end());
        bool first=true;
        for(auto& w:all) if(auto other=w.lock();other&&other->active&&other->group==0) {
            if(other->guide) first=false;
            n->strength=other->strength.load();n->enabled=other->enabled.load();
        }
        n->guide=first;
        all.push_back(n);return n;
    }
    List members(int g) {
        std::lock_guard<std::mutex> lock(registry);
        List found;
        for(auto& w:all) if(auto n=w.lock();n && n->active && n->group==g) found.push_back(n);
        return found;
    }
    // The following operations are UI actions. A change of guide invalidates
    // the old group's offsets, including those on closed plug-in windows.
    bool busy() const{return current && current->busy;}
    bool here(const Node& node) const {
        return busy() && current->list.front()->group==node.group;
    }
    static int guides(const List& list) {
        return int(std::count_if(list.begin(),list.end(),[](auto& x){return x->guide.load();}));
    }
    void promote(const Ptr& node) {
        if(busy())return;
        for(auto& n:members(node->group)){
            n->guide=n==node;n->clear();
        }
    }
    void join(const Ptr& node,int g) {
        if(busy()||node->group==g)return;
        if(node->guide) for(auto& n:members(node->group)) n->clear();
        auto group=members(g);
        node->guide=guides(group)==0;
        node->group=g;
        if(!group.empty()){
            node->enabled=group.front()->enabled.load();node->strength=group.front()->strength.load();
        }
        node->clear();
    }
    void audition(const Ptr& node,bool aligned) {
        if(!busy())for(auto& n:members(node->group)) {n->enabled=aligned;++n->revision;}
    }
    void amount(const Ptr& node,int strength) {
        if(!busy())for(auto& n:members(node->group)) {n->strength=strength;++n->revision;}
    }
    void flip(const Ptr& node) {
        if(gang||busy()||node->guide||!node->enabled)return;
        std::lock_guard<std::mutex> lock(node->state);
        auto p=node->plans.saved();
        p.phase.invert=!p.phase.invert;
        p.phase.after=-p.phase.after;
        for(auto& point:p.phase.plot)point.aligned=-point.aligned;
        node->plans.publish(p);++node->revision;
    }
    void learn(const Ptr& node) {
        if(busy())return;
        auto v=members(node->group);
        if(v.size()<2 || guides(v)!=1)return;
        auto it=std::find_if(v.begin(),v.end(),[](auto& n){return n->guide.load();});
        std::iter_swap(v.begin(),it);
        auto job=std::make_shared<Job>();
        job->list=std::move(v);
        for(auto& n:job->list){
            n->capture.init();job->versions.push_back(n->revision);
        }
        current=job;
        for(auto& n:job->list) {n->stage=armed;n->capture.gate=1;}
        pool.addJob([job]{job->run();});
    }
};
}
