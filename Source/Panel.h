#pragma once
namespace clipui {
constexpr int width = 920, height = 502;
const Colour white(0xfff4f7fa), muted(0xff99a6b3), dim(0xff738190),
    mint(0xff73f4d1), coral(0xffff7862), ink(0xff0d1116), line(0xff313842);
using Box = Rectangle<float>;
inline void text(Graphics& g,const String& word,Box box,float size,Colour colour,
                 int align=Justification::centred,float tracking=0.f,bool bold=true) {
    g.setColour(colour);
    g.setFont(FontOptions(size,bold?Font::bold:Font::plain).withKerningFactor(tracking));
    g.drawText(word,box,align,false);
}
inline String db(float value,int places=1) {
    return (value>0?String("+"):String())+String(value,places);
}
inline float level(float magnitude) { return Decibels::gainToDecibels(magnitude,-120.f); }
inline String peak(float magnitude) {return magnitude<.00001f?String("--"):db(level(magnitude));}

struct Rail : LookAndFeel_V4 {
    void drawLinearSlider(Graphics& g,int x,int y,int w,int h,float pos,float,float,
                          Slider::SliderStyle,Slider& s) override {
        const auto colour = s.findColour(Slider::trackColourId);
        float centre = y+h*.5f, origin = s.getMinimum()==-18. ? x+w*.5f : float(x);
        g.setColour(Colour(0xff3a424c));
        g.fillRoundedRectangle(float(x),centre-2,float(w),4.f,2.f);
        g.setColour(colour);
        g.fillRoundedRectangle(std::min(origin,pos),centre-2,std::max(1.f,std::abs(pos-origin)),4.f,2.f);
        g.setColour(ink); g.fillEllipse(pos-10,centre-9,20,20);
        g.setColour(colour); g.fillEllipse(pos-8,centre-8,16,16);
        g.setColour(ink); g.fillEllipse(pos-3,centre-3,6,6);
        if (s.isMouseOverOrDragging()) {
            g.setColour(colour.withAlpha(.18f)); g.fillEllipse(pos-12,centre-12,24,24);
        }
    }
};

struct Control : Component {
    Rail look;
    Slider rail;
    Label value;
    String title;
    std::unique_ptr<State::SliderAttachment> link;
    Control(Processor& p,bool output) : title(output?"OUTPUT":"THRESHOLD") {
        rail.setSliderStyle(Slider::LinearHorizontal);
        rail.setTextBoxStyle(Slider::NoTextBox,false,0,0);
        rail.setLookAndFeel(&look);
        rail.setColour(Slider::trackColourId,output ? white : mint);
        rail.setName(title);
        rail.setTooltip(output ? "Gain after clipping. Positive trim can push samples over 0 dBFS."
                               : "Lower the line to shave peaks. Double-click to reset.");
        addAndMakeVisible(rail);
        value.setEditable(false,true,false);
        value.setJustificationType(Justification::centredRight);
        value.setFont(FontOptions(21.f,Font::bold));
        value.setColour(Label::textColourId,white);
        value.setColour(Label::textWhenEditingColourId,white);
        value.setColour(Label::backgroundWhenEditingColourId,ink);
        value.setTooltip("Double-click to type a dB value.");
        addAndMakeVisible(value);
        link=std::make_unique<State::SliderAttachment>(p.state,output?"output":"threshold",rail);
        rail.setDoubleClickReturnValue(true,0.);
        auto update=[this] {
            value.setText(db(float(rail.getValue()),2)+" dB",dontSendNotification);
        };
        rail.onValueChange=update;
        value.onTextChange=[this,update] {
            auto t=value.getText().trim().upToFirstOccurrenceOf("dB",false,true).trim();
            if (t.containsAnyOf("0123456789") && t.containsOnly("0123456789+-."))
                rail.setValue(t.getDoubleValue(),sendNotificationSync);
            update();
        };
        update();
    }
    ~Control() override {rail.setLookAndFeel(nullptr);}
    void resized() override {
        rail.setBounds(0,34,getWidth(),32);
        value.setBounds(getWidth()-131,0,126,32);
    }
    void paint(Graphics& g) override {
        clipui::text(g,title,{10,0,124,32},14,muted,Justification::centredLeft,.08f);
    }
};

struct Key : Button {
    int type;
    Key(int kind,String caption) : Button(caption),type(kind) {setButtonText(caption);}
    void paintButton(Graphics& g,bool over,bool down) override {
        auto r = getLocalBounds().toFloat().reduced(1);
        bool on = getToggleState();
        auto fg = on ? ink : (over?white:muted);
        g.setColour(on ? mint : over||down?line:Colour(0xff191f26));
        g.fillRoundedRectangle(r,6);
        g.setColour(on ? mint : line); g.drawRoundedRectangle(r,6,1);
        auto y = r.getCentreY();
        if (type == 2) {
            g.setColour(fg);
            if (on) {
                Path triangle;
                triangle.addTriangle(15,y-6,15,y+6,25,y);
                g.fillPath(triangle);
            } else {
                for(int x : {15,21}) g.fillRoundedRectangle(float(x),y-6,3,12,1);
            }
            clipui::text(g,on?"Resume":"Freeze",r.withTrimmedLeft(23),15,fg);
        } else {
            Path k;
            k.startNewSubPath(14,y+7);
            if (type==0) k.lineTo(25,y-6);
            else k.cubicTo(20,y-1,22,y-6,29,y-6);
            k.lineTo(34,y-6);
            g.setColour(fg);
            g.strokePath(k,PathStrokeType(1.9f,PathStrokeType::curved,PathStrokeType::rounded));
            clipui::text(g,getButtonText(),r.withTrimmedLeft(27),16,fg);
        }
    }
};

struct Plot : Component, SettableTooltipClient {
    Processor& processor;
    RangedAudioParameter& param;
    std::array<float, History::size> input{};
    float maximum = 0, liveOut=0;
    Image waveform{Image::ARGB,810,253,true,SoftwareImageType()};
    bool dirty=true;
    float drawnAt=1, drawnSoft=-1;
    void bake(float t, float soft) {
        // Cache the peak image at native or Retina resolution. The audio thread never
        // draws, and partial UI repaints do not need to rebuild paths.
        dirty=false; drawnAt=t; drawnSoft=soft;
        constexpr int bins=810;
        const int rows=waveform.getHeight(), scale=rows/253;
        std::array<int,bins> high,low;
        auto idx=[=](float v) {
            return jlimit(0,rows,roundToInt((yFor(level(v))-top)*scale));
        };
        float limit=ba::gain(t);
        for (int i=0;i<bins;i++) {
            float a=0;
            for(unsigned k=i*History::size/bins;k<(i+1)*History::size/bins;k++) a=std::max(a,input[k]);
            high[i]=idx(a);
            low[i]=idx(ba::transfer(a,limit,soft));
        }
        Image::BitmapData pixels(waveform,Image::BitmapData::writeOnly);
        for (int j=0;j<rows;j++) {
            float f=j/float(rows);
            auto ocean=(f<.52f ? Colour(0xff64efd1).interpolatedWith(Colour(0xff2faa99),f/.52f)
                               : Colour(0xff2faa99).interpolatedWith(Colour(0xff173735),(f-.52f)/.48f)).getARGB();
            auto tip=Colour(0xffffae78).interpolatedWith(Colour(0xfffb5b60),std::min(1.f,j/(scale*(yFor(t)+8-top)))).getARGB();
            auto* dst=reinterpret_cast<uint32*>(pixels.getLinePointer(j));
            for (int i=0;i<bins;i++) {
                uint32 v = j<high[i]?0 : j<low[i]?tip : j<low[i]+scale+1?mint.getARGB():ocean;
                *dst++=v; if (scale==2) *dst++=v;
            }
        }
    }
    unsigned seen=0, generation=0;
    bool frozen=false, gesture=false, fine=false;
    float anchor=0, start=0;
    static constexpr float left=48, right=858, top=17, bottom=270;
    // More space in the region used for peaks. Dragging uses the exact inverse.
    static float yFor(float db) {
        return top + (db>=-24 ? (6.f-db)*6.4f : 192.f+(-24-db)*(61.f/24.f));
    }
    static float valueAt(float y) {
        auto t = y-top;
        return jlimit(-48.f,0.f,t<192 ? 6.f-t/6.4f : -24.f-(t-192)*24.f/61.f);
    }
    explicit Plot(Processor& p) : processor(p),param(*p.state.getParameter("threshold")) {
        setMouseCursor(MouseCursor::UpDownResizeCursor);
        setTooltip("Drag the line vertically. Shift for fine control. Double-click to reset. Coral shows what the current curve trims from the input peaks.");
    }
    ~Plot() override { finish(); }
    void finish() {if (gesture) {param.endChangeGesture(); gesture=false;}}
    void change(float t) {param.setValueNotifyingHost(param.convertTo0to1(t)); repaint();}
    void mouseDown(const MouseEvent& e) override {
        if (!e.mods.isLeftButtonDown()) return;
        finish();
        gesture=true; param.beginChangeGesture();
        if (e.getNumberOfClicks()>=2) { change(0); finish();return; }
        fine=e.mods.isShiftDown();
        anchor=e.position.y; start=processor.t->load();
        // A click picks up the line wherever the user starts, avoiding
        // sudden level changes when grabbing the graph away from the line.
    }
    void mouseDrag(const MouseEvent& e) override {
        if (gesture) change(valueAt(yFor(start)+(e.position.y-anchor)*(fine?.15f:1.f)));
    }
    void mouseUp(const MouseEvent&) override {finish();}
    float removed() const {
        if (maximum<1.e-6f) return 0;
        auto clipped=ba::transfer(maximum,ba::gain(processor.t->load()),processor.s->load());
        return std::max(0.f,level(maximum)-level(clipped));
    }
    bool refresh(bool force=false) {
        auto& h=processor.history;
        auto gen=h.generation.load(), next=h.end.load(std::memory_order_acquire);
        if (!force && gen==generation && next==seen) return false;
        generation=gen; seen=next;
        liveOut=0;
        if (!frozen) maximum=0;
        for (unsigned i=0;i<History::size;++i) {
            if (frozen && i<History::size-200) continue;
            auto v=h.get(next-History::size+i);
            if (!frozen) {
                input[i]=v.input;
                maximum=std::max(maximum,v.input);
            }
            if (i>=History::size-200) liveOut=std::max(liveOut,v.output);
        }
        if (!frozen) { dirty=true; repaint(); }
        return true;
    }
    void paint(Graphics& g) override {
        auto area = getLocalBounds().toFloat().reduced(1);
        g.setColour(Colour(0xff0a0f14));g.fillRoundedRectangle(area,10);
        g.setColour(line);g.drawRoundedRectangle(area,10,1);
        float t=processor.t->load(), soft=processor.s->load(), y=yFor(t);
        if (soft) {
            g.setColour(mint.withAlpha(.065f));
            g.fillRect(left,yFor(t+1.9382f),right-left,yFor(t-2.4988f)-yFor(t+1.9382f));
        }
        for (int d : {6,0,-6,-12,-18,-24,-36,-48}) {
            float at=yFor(float(d));
            clipui::text(g,(d>0?String("+"):String())+String(d),{4,at-9,33,18},13,d==0?white:muted,Justification::centredRight,0,false);
            g.setColour(d==0?Colour(0xff39434c):Colour(0xff242c34));
            g.drawHorizontalLine(roundToInt(at),left,right);
        }
        for (int i=0;i<=10;i++) {
            auto x=left+(right-left)*i*.1f;
            g.setColour(i%2?Colour(0xff171f26):Colour(0xff232b32));
            g.drawVerticalLine(roundToInt(x),top,bottom);
            if (!(i%2)) {
                auto label = i==10 ? (frozen ? "Held" : "Now") : String(i/2-5)+"s";
                clipui::text(g,label,{x-22,bottom+6,44,19},13,i==10?mint:dim,Justification::centred,0,false);
            }
        }
        if (maximum > .00001f) {
            int scale = g.getInternalContext().getPhysicalPixelScaleFactor()>1.05f ? 2 : 1;
            if (waveform.getWidth()!=810*scale) {
                waveform=Image(Image::ARGB,810*scale,253*scale,true,SoftwareImageType());
                dirty=true;
            }
            if (dirty || drawnAt!=t || drawnSoft!=soft) bake(t,soft);
            g.drawImage(waveform,Box(left,top,right-left,bottom-top));
        } else {
            clipui::text(g,"Play audio, then drag the line down", {left,127,right-left,36},18,muted,Justification::centred,0,false);
        }
        g.setColour(ink.withAlpha(.5f));g.fillRect(left,y-1.5f,right-left,4.f);
        g.setColour(white);g.fillRect(left,y-.9f,right-left,1.8f);
        g.fillRoundedRectangle(right-31,y-12,38,24,6);
        g.setColour(ink);
        for (int k:{-3,0,3}) g.fillRoundedRectangle(right-20,y+k-.65f,16,1.3f,.5f);
    }
};

struct Face : Component, Timer {
    Processor& p;
    Control threshold,output;
    Key hard{0,"Hard"},soft{1,"Soft"},freeze{2,"Freeze"};
    Plot plot;
    float lastThreshold=1, lastSoft=-1;
    explicit Face(Processor& proc) : p(proc),threshold(p,false),output(p,true),plot(p) {
        setOpaque(true);
        setSize(width,height);
        addAndMakeVisible(plot); plot.setBounds(20,87,880,302);
        addAndMakeVisible(threshold); threshold.setBounds(20,410,292,70);
        addAndMakeVisible(output); output.setBounds(608,410,292,70);
        addAndMakeVisible(hard);hard.setBounds(354,436,104,39);
        addAndMakeVisible(soft);soft.setBounds(462,436,104,39);
        addAndMakeVisible(freeze);freeze.setBounds(790,24,110,38);
        freeze.setClickingTogglesState(true);
        freeze.onClick=[this]{
            plot.frozen=freeze.getToggleState();
            plot.refresh(true); repaint();
        };
        freeze.setTooltip("Hold the input picture and try a different threshold. Sound and output meter stay live.");
        hard.setTooltip("Flat cutoff at the line. A starting point for drums and short peaks.");
        soft.setTooltip("A rounded knee starts about 2.5 dB below the line. Try it on bass.");
        hard.onClick=[this]{select(false);};
        soft.onClick=[this]{select(true);};
        plot.refresh(true);
        timerCallback();startTimerHz(25);
    }
    void select(bool rounded) {
        auto* param = p.state.getParameter("soft");
        param->beginChangeGesture();param->setValueNotifyingHost(rounded?1.f:0.f);param->endChangeGesture();
        timerCallback();
    }
    void timerCallback() override {
        float t=p.t->load(), s=p.s->load();
        bool changed=plot.refresh();
        if (lastThreshold!=t || lastSoft!=s) {
            hard.setToggleState(!bool(s),dontSendNotification);
            soft.setToggleState(bool(s),dontSendNotification);
            lastThreshold=t; lastSoft=s;
            plot.repaint();
            changed=true;
        }
        if (changed) repaint(248,0,528,86);
    }
    void paint(Graphics& g) override {
        g.fillAll(Colour(0xff151b21));
        for (int i=0;i<4;i++) {
            const float x=25+8*i, h=i==0?11.f:i==3?18.f:24.f;
            g.setColour(mint);
            g.fillRoundedRectangle(x,56-h,5.2f,h,1.9f);
            if (i==1||i==2) {
                g.setColour(coral);
                g.fillRoundedRectangle(x, i==1?25.f:20.f,5.2f,i==1?4.f:9.f,1.5f);
            }
        }
        clipui::text(g,"BA CLIP",{66,17,125,48},29,white,Justification::centredLeft,.04f);
        g.setColour(line); g.drawRoundedRectangle(190,31,42,21,4,1);
        clipui::text(g,CharPointer_UTF8("4\xc3\x97"),{190,31,42,21},14,muted);
        auto cell=[&](int x,const String& title,const String& number,Colour colour) {
            clipui::text(g,title,{float(x),14,150,20},12,muted,Justification::centred,.09f);
            clipui::text(g,number+" dB",{float(x),35,150,33},23,colour);
        };
        for (int x : {259,429,599,769}) {
            g.setColour(line);g.drawVerticalLine(x,23,62);
        }
        cell(269,plot.frozen?"IN HELD":"IN PEAK",peak(plot.maximum),mint);
        cell(439,"CLIPPED",String(plot.removed(),1),plot.removed()>.045f?coral:white);
        cell(609,"OUT PEAK",peak(plot.liveOut),plot.liveOut>1.f?coral:white);
        clipui::text(g,"CURVE",{348,401,224,33},14,muted,Justification::centred,.08f);
        g.setColour(line);
        for (int x:{332,588}) g.drawVerticalLine(x,413,473);
    }
};
}

struct Panel final : AudioProcessorEditor {
    clipui::Face face;
    TooltipWindow help{this,570};
    explicit Panel(Processor& p) : AudioProcessorEditor(p),face(p) {
        setOpaque(true);
        addAndMakeVisible(face);
        setResizable(true,true);
        setResizeLimits(690,377,1656,904);
        if (auto* c=getConstrainer()) c->setFixedAspectRatio(double(clipui::width)/clipui::height);
        setSize(clipui::width,clipui::height);
    }
    void paint(Graphics& g) override {g.fillAll(clipui::ink);}
    void resized() override {
        face.setTransform(AffineTransform::scale(getWidth()/float(clipui::width),getHeight()/float(clipui::height)));
    }
};
