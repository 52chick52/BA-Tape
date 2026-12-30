#pragma once
namespace ba {
namespace ui {
constexpr int width=788,height=452;
const Colour ink(0xff10141b),dark(0xff0b0e14),surface(0xff1b212b),edge(0xff303946),
    light(0xfff4f7fb),sub(0xffa4b1c2),alert(0xffffb779),
    accent(gang?0xffc1a4ff:0xff68ebcc);
using Box=Rectangle<float>;
constexpr int left=Justification::centredLeft,middle=Justification::centred,right=Justification::centredRight;
inline void label(Graphics& g,String str,Box b,float size,Colour colour,int side=left,bool bold=true,float space=0) {
    g.setColour(colour);
    g.setFont(FontOptions(size,bold?Font::bold:Font::plain).withKerningFactor(space));
    g.drawText(str,b,side,true);
}
inline void box(Graphics& g,Box b,Colour c,float r=7) {g.setColour(c);g.fillRoundedRectangle(b,r);}
struct Key final:Button {
    String str;
    int style=0;
    Key():Button(""){}
    void draw(String s,int v=0) {
        if(s==str && v==style)return;
        str=s;style=v;setName(str);repaint();
    }
    void paintButton(Graphics& g,bool over,bool down) override {
        auto r=getLocalBounds().toFloat().reduced(.6f);
        auto c=style==2?accent:style==1?accent.withAlpha(.14f):surface;
        if(!isEnabled())g.setOpacity(.45f);
        box(g,r,c.brighter(down?.12f:over?.055f:0.f));
        if(style!=2){
            g.setColour(style==1?accent.withAlpha(.53f):edge);
            g.drawRoundedRectangle(r,7,1.1f);
        }
        label(g,str,r,getHeight()>=42?18.f:15.f,style==2?dark:style==1?accent:light,middle);
    }
};
struct Row {
    String title,result,note;
    bool self=false,guide=false,hit=false,issue=false;
    float ms=0;
    std::vector<float> distribution;
};
struct ListView final:Component {
    std::vector<Row> rows;
    int offset=0;
    void update(List group,const Ptr& node) {
        rows.clear();
        std::stable_sort(group.begin(),group.end(),[](auto& a,auto& b){return a->guide && !b->guide;});
        int idx=0;
        for(auto& n:group) {
            Row r;r.self=n==node;r.guide=n->guide;
            if(r.self)idx=int(rows.size());
            r.title=n->title();
            auto stage=n->stage.load();
            if(stage==armed){r.result=n->capture.elapsed>0?"Listening":"Waiting";r.note=r.guide?"Guide":"Input";}
            else if(stage==analysing){r.result="Checking";r.note="One moment";}
            else if(r.guide){r.result="Guide";r.note="Fixed";}
            else {
                auto p=n->plans.saved();
                if(p.valid()) {
                    r.hit=true;
                    float a=gang?.01f*n->strength.load():1;
                    if(gang) {
                        r.ms=p.average*1000*a;
                        r.result=String(r.ms,1)+" ms avg";
                        r.note=String(p.matched)+(p.matched==1?" entry":" entries");
                        for(int j=0;j<p.count;j++) if(p.moves[j].advance!=0)
                            r.distribution.push_back(p.moves[j].advance*1000*a);
                    } else {
                        r.ms=p.phase.advance*1000;
                        r.result=std::abs(r.ms)<.005f?"On time":String(std::abs(r.ms),2)+(r.ms>0?" ms earlier":" ms later");
                        r.note=p.phase.invert?"Flipped":"Normal";
                    }
                } else if(!gang && (stage==missed || p.phase.invert)) {
                    r.issue=true;
                    switch(p.phase.issue) {
                        case PhaseIssue::track:   r.result="Check input";break;
                        case PhaseIssue::guide:   r.result="Check guide";break;
                        case PhaseIssue::attacks: r.result="Hits differ";break;
                        case PhaseIssue::variable:r.result="Phase varies";break;
                        case PhaseIssue::clock:   r.result="No overlap";break;
                        default:                  r.result="Manual";break;
                    }
                    r.note=p.phase.invert?"Flipped":"Unchanged";
                } else if(stage==missed) {r.result="No match";r.note="Unchanged";}
                else {r.result="Ready";r.note="Unchanged";}
            }
            rows.push_back(std::move(r));
        }
        offset=std::clamp(idx-2,0,std::max(0,int(rows.size())-4));repaint();
    }
    void mouseWheelMove(const MouseEvent&,const MouseWheelDetails& d) override {
        offset=std::clamp(offset+(d.deltaY<0?1:-1),0,std::max(0,int(rows.size())-4));repaint();
    }
    void paint(Graphics& g) override {
        auto header=[&](String s,float x,float w,int side=left){label(g,s,{x,0,w,24},12,sub,side,true,.07f);};
        header("CHANNEL",16,132);
        header("EARLIER",182,82);
        header("LATER",348,78,right);
        header(gang?"AVG MOVE":"TIME SHIFT",458,142);
        header(gang?"MATCHED":"POLARITY",605,110);
        for(int i=0;i<4 && i+offset<int(rows.size());++i) {
            auto& r=rows[size_t(offset+i)];
            float y=29.f+i*37;
            box(g,{3,y,724,34},r.self?accent.withAlpha(.085f):surface.withAlpha(.61f),5);
            if(r.self) box(g,{3,y+6,3,22},accent,1);
            label(g,r.title,{16,y,152,34},16,r.self?accent:light);
            g.setColour(edge);g.drawHorizontalLine(int(y+17),182,426);
            for(int j=-2;j<=2;j++) {
                g.setColour(j==0?sub:edge);
                g.drawVerticalLine(304+j*61,y+10,y+24);
            }
            auto point=[](float ms) {return 304-122*std::clamp(ms/(gang?140:20),-1.f,1.f);};
            if(r.guide || r.hit){
                if(gang && !r.distribution.empty()) {
                    for(auto v:r.distribution) box(g,{point(v)-1.5f,y+10,3,14},accent.withAlpha(.62f),1.f);
                } else {
                    float x=point(r.ms);
                    box(g,{std::min(x,304.f),y+15,std::abs(304.f-x),4},accent.withAlpha(.54f),1.f);
                    g.setColour(r.guide?sub:accent);g.fillEllipse(x-4,y+13,8,8);
                }
            }
            label(g,r.result,{458,y,144,34},15.8f,r.hit?accent:(r.issue||r.result=="No match")?alert:light);
            label(g,r.note,{605,y,115,34},15.4f,r.note=="Flipped"?alert:sub);
        }
        if(rows.size()>4){
            float unit=146.f/float(rows.size());
            box(g,{732,29,3,146},edge,1);
            box(g,{732,29+offset*unit,3,4*unit},accent,1);
        }
    }
};
struct Face final:Component, private Timer {
    Processor& processor;
    Ptr n;
    Key groups[4],make,learn,original,aligned,flip;
    Slider strength;
    ListView view;
    String title,description,foot,count,method;
    float progress=-1;
    int lastSig=-1;
    bool setup=false;
    explicit Face(Processor& p):processor(p),n(p.node){
        setSize(width,height);setOpaque(true);
        auto key=[&](Key& k,Rectangle<int> bounds,String tip,auto action) {
            addAndMakeVisible(k);k.setBounds(bounds);k.onClick=action;k.setTooltip(tip);
        };
        for(int i=0;i<4;++i) key(groups[i],{598+42*i,20,39,34},"Only tracks in the same group learn together. Changing groups clears this track's correction.",[this,i]{processor.hub->join(n,i);refresh();});
        key(make,{609,83,151,36},"Use this track as the timing reference. Clears the old alignment for this group.",[this]{processor.hub->promote(n);refresh();});
        key(learn,{26,356,204,46},gang?"Learn one continuous section. Start before the first word. Stop playback when the section ends.":"Play up to 12 seconds with several shared drum hits. Compare the result in mono.",[this]{
            auto& h=*processor.hub;
            if(h.here(*n))h.current->finish=true;
            else {h.audition(n,true);h.learn(n);}
            refresh();
        });
        key(original,{548,358,103,42},"Hear the original group at the same latency.",[this]{processor.hub->audition(n,false);refresh();});
        key(aligned,{655,358,107,42},"Hear the learned corrections for the group.",[this]{processor.hub->audition(n,true);refresh();});
        if(!gang) {
            key(flip,{303,376,176,31},"Reverse this track while keeping its timing. Listen to both tracks in mono. Learn group replaces this choice.",[this]{processor.hub->flip(n);refresh();});
        }
        if(gang) {
            addAndMakeVisible(strength);strength.setBounds(267,377,236,24);
            strength.setSliderStyle(Slider::LinearHorizontal);strength.setTextBoxStyle(Slider::NoTextBox,false,0,0);
            strength.setRange(0,100,1);strength.setDoubleClickReturnValue(true,85);
            strength.setColour(Slider::trackColourId,accent);strength.setColour(Slider::thumbColourId,light);
            strength.setColour(Slider::backgroundColourId,edge);
            strength.setTooltip("100% applies the full timing move. Try 65 to 85% for a looser gang. Double-click for 85%.");
            strength.onValueChange=[this]{processor.hub->amount(n,int(strength.getValue()));refresh();};
        }
        addAndMakeVisible(view);view.setBounds(26,151,738,178);
        refresh();startTimerHz(8);
    }
    void refresh(){lastSig=-1;timerCallback();}
    void timerCallback() override {
        auto& h=*processor.hub;
        int group=n->group;
        auto v=h.members(group);
        int size=int(v.size()),guides=Hub::guides(v);
        bool busy=h.busy(),local=h.here(*n);
        unsigned hash=unsigned(group+1);
        auto add=[&](unsigned i){hash=hash*16777619u ^ i;};
        add(busy);add(local);
        int hits=0,failed=0;
        for(auto& a:v) {
            add(a->serial);add(a->revision);add(a->stage);add(a->title().hashCode());
            hits+=a->stage==matched;failed+=a->stage==missed;
        }
        if(!busy && int(hash)==lastSig)return;
        lastSig=int(hash);
        for(int i=0;i<4;i++){
            groups[i].draw(String::charToString(juce_wchar('A'+i)),group==i?1:0);
            groups[i].setEnabled(!busy);
        }
        bool needsGuide=guides!=1;
        if(!gang) {
            auto p=n->plans.saved();
            flip.setVisible(!n->guide);
            flip.setEnabled(!busy && n->enabled);
            flip.draw(p.phase.invert?"Undo flip":"Flip polarity",p.phase.invert?1:0);
            method=p.matched>0?"BODY  /  "+String(p.matched)+(p.matched==1?" HIT":" HITS"):
                   p.valid()?String("WAVEFORM"):String("THIS TRACK");
            if(local)method="LEARNING";
        }
        make.draw(n->guide&&!needsGuide?"This is the guide":"Make guide",n->guide&&!needsGuide?1:0);
        make.setEnabled(!busy && (!n->guide||needsGuide));
        count=String(size)+(size==1?" linked track":" linked tracks");
        original.draw("Original",!n->enabled?1:0);aligned.draw("Aligned",n->enabled?1:0);
        original.setEnabled(!busy);aligned.setEnabled(!busy);
        if(gang){strength.setEnabled(!busy);strength.setValue(n->strength,dontSendNotification);}
        auto limit=duration(gang);
        int elapsed=local?h.current->list.front()->capture.elapsed.load():0;
        bool waiting=local && h.current->list.front()->stage==analysing;
        learn.draw(local?(waiting?"Aligning...":elapsed>0?"Finish & align":"Cancel"):(hits+failed?"Learn again":"Learn group"),2);
        learn.setEnabled(local?!waiting:(!busy && size>1 && !needsGuide));
        progress=local?std::min(1.f,elapsed/(1000.f*limit)):-1.f;
        setup=size<2&&!local;
        title=gang?"Tighten the group":"Align the kit";
        description=gang?"Use your strongest take as the guide.":"Use the overheads as your guide, or choose the clearest mic.";
        foot=gang?"Timing only. Learn again if you move or edit a region.":"One timing and polarity setting per track. Check the result in mono.";
        if(local){
            title=waiting?"Finding matches":elapsed?("Listening    "+String(elapsed*.001,1)+" s"):"Press Play in Logic";
            description=gang?"Play the whole chant once, up to 3 minutes. Stop to align.":"Play several shared hits. Stops automatically after 12 seconds.";
            foot="Learning from the original tracks. Replay this passage to hear the result.";
        } else if(busy)title="Another group is learning";
        else if(setup){title="Link another track";description=String("Insert ")+ba::name+" on each individual track in the same group.";}
        else if(needsGuide){title="Choose a guide";description="Click Make guide on the track you want the others to follow.";}
        else if(n->stage==incomplete) {title="No usable playback";description="Check the guide, then press Learn and play the section again.";}
        else if(hits+failed) {
            title=String(hits)+" of "+String(size-1)+(gang?" voices matched":" mics matched");
            description=!n->enabled?"Hearing originals. Choose Aligned to apply the moves below.":failed?
               (gang?"Unmatched voices stay dry. Try a clearer chant.":"Unmatched mics stay dry. Try several hits shared with the guide."):
               (gang?"Replay the chant and adjust Tightness to taste.":"Replay the section. Compare Original and Aligned in mono.");
            if(size>5)foot="Scroll the track list to see more.   /   "+foot;
        } else description=gang?"Press Learn group, then play the chant. Stop to finish.":"Press Learn group, then play 12 seconds of the kit.";
        if(!gang && !setup && !busy && !needsGuide && n->stage!=incomplete) {
            if(!hits && !failed)description="For snare layers, make the top mic the guide. Learn several hits.";
            else if(n->enabled) {
                auto other=n->guide && v.size()==2 ? (v.front()==n?v.back():v.front()) : n;
                auto p=other->plans.saved();
                if(v.size()==2 && hits)title=p.matched>0?"Drum body matched":"Waveform matched";
                if(p.matched>0)description="Matched the start and body of the hit. Compare the pair in mono.";
                else if(other->stage==missed) {
                    switch(p.phase.issue) {
                        case PhaseIssue::track:description="Check that the sample plays into this plug-in while learning.";break;
                        case PhaseIssue::guide:description="Check that the guide has audible drum hits.";break;
                        case PhaseIssue::attacks:description="Play shared hits. Move the sample within 20 ms of the top mic.";break;
                        case PhaseIssue::variable:description="No stable polarity across hits. Try Flip polarity on the sample.";break;
                        default:description="Play both tracks at the same time and learn again.";break;
                    }
                }
            }
            if(!n->guide)foot="Flip polarity affects this track only. Learn again replaces the setting.";
        }
        view.setVisible(!setup);if(!setup)view.update(v,n);repaint();
    }
    void paint(Graphics& g) override {
        g.fillAll(ink);
        for(int i=0;i<5;++i){
            int h= i==2?32:i==1||i==3?21:10;
            box(g,{27.f+7*i,37.f-h*.5f,4.3f,float(h)},i==2?light:accent,2.f);
        }
        label(g,String(ba::name).toUpperCase(),{74,14,210,44},29,light,left,true,.04f);
        if(!gang)label(g,"0.1.1",{260,22,55,32},13,sub,middle);
        label(g,count,{285,20,204,34},16,sub,right);
        g.setColour(edge);g.drawVerticalLine(508,25,50);
        label(g,"GROUP",{524,20,66,34},13,sub,middle,true,.08f);
        g.drawHorizontalLine(70,26,762);
        label(g,title,{27,79,562,31},24,light);
        label(g,description,{27,110,565,25},16,sub,left,false);
        box(g,{22,144,744,193},dark,10);
        if(setup) {
            for(int i=0;i<3;++i) {
                float y=157.f+55*i;
                box(g,{44,y+7,34,34},accent.withAlpha(.13f),17);
                label(g,String(i+1),{44,y+7,34,34},18,accent,middle);
                String step=i==0?(gang?"Choose your strongest vocal as the guide.":"Start with overheads for a kit or snare top for a sample."):
                    i==1?(gang?"Add BA Gang to the other voices singing the same words.":"Add BA Phase to each close mic or to your sample track."):
                    (gang?"Press Learn group, play the chant, then stop and replay.":"Press Learn group and play 12 seconds, then replay the kit.");
                label(g,step,{96,y,615,47},18,light);
            }
        }
        if(progress>=0)box(g,{28,334,732*progress,3},accent,1);
        if(gang) {
            label(g,"TIGHTNESS",{274,354,148,23},13,sub,left,true,.09f);
            label(g,String(n->strength.load())+"%",{415,354,83,23},17,accent,right);
        } else if(!n->guide) {
            label(g,method,{242,351,296,23},13,sub,middle,true,.08f);
        } else {
            label(g,"TIMING  +  POLARITY",{242,352,296,28},13,sub,middle,true,.08f);
            label(g,"Automatic",{242,377,296,22},16,light,middle);
        }
        label(g,foot,{26,410,738,28},15,sub,left,false);
    }
};
struct Panel final:AudioProcessorEditor {
    Face face;
    TooltipWindow tips{this,550};
    explicit Panel(Processor& p):AudioProcessorEditor(p),face(p){
        setOpaque(true);addAndMakeVisible(face);
        setResizable(true,true);setResizeLimits(591,339,1576,904);
        if(auto* c=getConstrainer()) c->setFixedAspectRatio(double(width)/height);
        setSize(width,height);
    }
    void paint(Graphics& g) override {g.fillAll(ink);}
    void resized() override {face.setTransform(AffineTransform::scale(getWidth()/float(width),getHeight()/float(height)));}
};
}
AudioProcessorEditor* Processor::createEditor(){return new ui::Panel(*this);}
}
