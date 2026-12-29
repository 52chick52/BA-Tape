#include "../Source/Plugin.cpp"
#include <cstdio>
#include <cstdlib>
#include <random>
#include <chrono>
static void expect(bool ok,const char* test) {
    if (!ok) { std::fprintf(stderr,"Failed %s\n",test); std::exit(1); }
}
int main() {
    ScopedJuceInitialiser_GUI init;
    History ring;
    ring.reset(44100);
    for (int j=0;j<44100;j++) ring.push({.1f,.2f});
    expect(ring.end.load()==200 && ring.get(199).input==.1f,"history cadence");
    Processor p;
    p.prepareToPlay(48000,128);
    expect(p.getLatencySamples()==ba::latency && p.t->load()==0 && p.s->load()==0 && p.g->load()==0,"defaults");
    auto set=[&](const char* id,float v){
        auto* q=p.state.getParameter(id);
        q->setValueNotifyingHost(q->convertTo0to1(v));
    };
    set("threshold",-6.f);
    AudioBuffer<float> b(2,128);
    MidiBuffer midi;
    std::mt19937 rng(3);
    std::uniform_real_distribution<float> noise(-1,1);
    double sr=48000;
    int i=0;
    // Decaying, irregular probe transients exercise real peak history.
    for (int j=0;j<1875;j++) {
        for(int k=0;k<128;k++,i++) {
            double seconds = i/sr;
            double t=std::fmod(seconds,.31),u=std::fmod(seconds+.08,.139);
            double z=std::sin(seconds*21.15);
            double hit=(.65+.29*z)*std::exp(-23*t)*std::sin(540*t+2*std::sin(94*t));
            float v=float(hit+noise(rng)*(.19+.12*z)*std::exp(-10*u)+noise(rng)*.032);
            b.setSample(0,k,v);b.setSample(1,k,v*.7f);
        }
        p.processBlock(b,midi);
    }
    auto ui=std::unique_ptr<Panel>(static_cast<Panel*>(p.createEditor()));
    auto& f=ui->face;
    auto& plot=f.plot;
    f.timerCallback();
    expect(plot.maximum>.77f && plot.removed()>3,"level history");
    auto picture=ui->createComponentSnapshot(ui->getLocalBounds());
    {
        FileOutputStream stream(File::getCurrentWorkingDirectory().getChildFile("Clip.png"));
        stream.setPosition(0);stream.truncate();
        expect(PNGImageFormat().writeImageToStream(picture,stream),"editor image");
    }
    f.freeze.setToggleState(true,dontSendNotification);f.freeze.onClick();
    float held=plot.maximum;
    for (int j=0;j<2020;j++) { b.clear();p.processBlock(b,midi); }
    f.timerCallback();
    expect(plot.maximum==held && plot.liveOut==0,"freeze and live out");
    auto drag=[&](float y,int clicks,bool moved,bool shift=false) {
        auto mods=ModifierKeys::leftButtonModifier | (shift ? ModifierKeys::shiftModifier : 0);
        return MouseEvent(Desktop::getInstance().getMainMouseSource(),{250.f,y},ModifierKeys(mods),
                          0,0,0,0,0,&plot,&plot,Time(),{250.f,100.f},Time(),clicks,moved);
    };
    plot.mouseDown(drag(100,1,false));
    plot.mouseDrag(drag(125.6f,1,true));
    plot.mouseUp(drag(125.6f,1,true));
    expect(!plot.gesture && std::abs(p.t->load()+10.f)<.015f,"drag line");
    plot.mouseDown(drag(125.6f,2,false));
    expect(!plot.gesture && p.t->load()==0,"double click reset");
    plot.mouseDown(drag(100,1,false,true));
    plot.mouseDrag(drag(164,1,true,true));
    plot.mouseUp(drag(164,1,true,true));
    expect(std::abs(p.t->load()+1.5f)<.015f,"fine drag");
    f.threshold.value.setText("-10",sendNotificationSync);
    expect(std::abs(p.t->load()+10.f)<.015f,"edit numeric");
    f.timerCallback();
    expect(std::abs(plot.removed()-(clipui::level(held)+10.f))<.02f,"recompute");
    f.freeze.setToggleState(false,dontSendNotification); f.freeze.onClick();
    expect(plot.maximum==0,"unfreeze");
    for(float v=-48;v<0;v+=.05f)
        expect(std::abs(plot.valueAt(plot.yFor(v))-v)<.001f,"scale");
    f.soft.onClick();
    expect(p.s->load()==1,"soft");
    set("output",-1.3f);
    MemoryBlock state;p.getStateInformation(state);
    Processor restored;restored.setStateInformation(state.getData(),int(state.getSize()));
    restored.prepareToPlay(48000,128);
    expect(restored.t->load()==p.t->load() && restored.g->load()==p.g->load() && restored.s->load()==1,"recall");
    p.reset();restored.setNonRealtime(true);
    for(int k=0;k<40;k++) {
        for (int n=0;n<128;n++) b.setSample(0,n,noise(rng));
        AudioBuffer<float> bounced(b);
        p.processBlock(b,midi);restored.processBlock(bounced,midi);
        for (int n=0;n<128;n++) expect(b.getSample(0,n)==bounced.getSample(0,n),"bounce");
    }
    p.reset(); b.clear();b.setSample(0,0,3);p.processBlockBypassed(b,midi);
    expect(b.getSample(0,ba::latency)==3,"bypass");
    ui->setSize(1380,753);
    expect(ui->createComponentSnapshot(ui->getLocalBounds()).getWidth()==1380,"resize");
    std::puts("Passed editor, live metering, freeze, curve, scaling, state, offline render and bypass");
    ui->setSize(920,502);
    Image screen(Image::RGB,920,502,true);
    Graphics graphics(screen);
    for (int open : {0,1}) {
        if (!open) ui.reset();
        else ui.reset(static_cast<Panel*>(p.createEditor()));
        p.reset();
        set("threshold",-6.f);set("output",0);set("soft",0);
        AudioBuffer<float> src(2,128);
        for (int n=0;n<128;n++) for (int ch=0;ch<2;ch++)
            src.setSample(ch,n,.71f*std::sin(n*.24543693f));
        auto start=std::chrono::steady_clock::now();
        for(int j=0;j<375;j++) {
            b.makeCopyOf(src,true);
            p.processBlock(b,midi);
            if (open && (j+1)%15==0) {
                ui->face.timerCallback();
                ui->paintEntireComponent(graphics,false);
            }
        }
        double seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
        std::printf("One stereo, 48 kHz, 128 frames, Hard, %s, elapsed = %.3f%% of one core\n",
                    open?"25 offscreen paints":"editor closed",seconds*100.);
    }
}
