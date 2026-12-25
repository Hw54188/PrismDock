"""Run the same damping function at different timer cadences."""
import os,subprocess,tempfile
from pathlib import Path
src=Path(__file__).resolve().parents[1].joinpath('motion.inc').read_text('utf8')
func=src[src.index('inline void smoothMotion'):src.index('struct Node')]
with tempfile.TemporaryDirectory() as tmp:
    file=Path(tmp)/'motion-test.cpp'
    out=file.with_suffix('.exe')
    file.write_text('#include <algorithm>\n#include <functional>\n#include <vector>\n#include <cmath>\n#include <cassert>\n#include <cstdio>\n'+func+r"""
int main(){
    // A 24 DIP icon at 145% should lift about 4 DIP. Both neighbours
    // spread within their own buttons, with zero motion outside the radius.
    auto hover=[](double delta,double radius=80.,double cap=1.45,bool plates=false){
        IconTarget target;
        target.hover(delta,radius,500,44,24,cap,plates);
        return target;
    };
    for(double sign:{-1.,1.}){
        const auto side=hover(44*sign);
        assert(side.scale>1.25 && side.scale<1.32 && -sign*side.shift>=3 && -sign*side.shift<=5);
        assert(hover(0).shift==0 && hover(0).scale==1.45);
        assert(hover(80*sign).scale==1 && hover(80*sign).shift==0);
        assert(hover(44*sign,80,1).shift==0 && hover(44*sign,80,1.25,true).shift==0);
    }
    const double pivot=IconTarget::pivotY(24,false);
    assert((pivot-12)*.45>3.5 && 12-pivot*.5>=2 && IconTarget::pivotY(24,true)==12);
    for(double r:{40.,80.,96.,220.})for(double cap:{1.,1.01,1.3,1.45,1.50}){
        double last=cap;
        for(double d=0;d<=r;d+=.25){
            auto t=hover(d,r,cap);
            assert(t.scale<=last+1e-10 && t.scale>=1 && t.shift<=0);
            assert(12*t.scale-t.shift<=21+1e-9);
            last=t.scale;
        }
    }
    // Tray compression retains the old pivot and joins the lift at 1x.
    for(double scale:{1./6,.8,.99999,1.,1.00001,1.5}){
        double dy=(1-scale)*(IconTarget::pivotY(24,false,scale)-12);
        if(scale<1)assert(std::abs(dy-3.36*(1-scale))<1e-8);
        if(std::abs(scale-1)<.0001)assert(std::abs(dy)<.001);
    }
    // Reach 90% in 80 ms, reverse at full speed, settle exactly.
    for(double dt:{.004,.008,.016,.032}){
        double z=1,x=0,v=0,vx=0;
        for(double t=0;t<.08;t+=dt)hover(0).step(24,z,x,v,vx,std::min(dt,.08-t));
        assert(z>=1.405 && z<=1.45);
        for(int i=0;i<120;++i){
            auto target=hover(72*std::sin(i*dt*19));
            target.avoidTray(44,44,44,24);
            target.step(24,z,x,v,vx,dt);
            assert(z>=1 && z<=1.45+1e-8 && std::abs(x)+12*z<=20+1e-8);
        }
        for(double t=0;t<.33;t+=dt){
            IconTarget{}.step(24,z,x,v,vx,dt);
            assert(z>=1 && z<=1.45+1e-8);
        }
        assert(z==1 && !x && !v && !vx);
    }
    // A moving crest and its outgoing neighbour should trade places in
    // one response. During a real exit the return is deliberately softer.
    for(double dt:{.004,.008,.016,.032}){
        double a=1,b=1.45,x=0,y=0,va=0,vb=0,vx=0,vy=0;
        for(double t=0;t<.048;t+=dt){
            const double h=std::min(dt,.048-t);
            hover(0).step(24,a,x,va,vx,h);
            hover(90).step(24,b,y,vb,vy,h);
            assert(std::abs(a+b-2.45)<.001);
        }
        assert(a>1.405 && b<1.045);
        b=1.45;vb=0;
        for(double t=0;t<.048;t+=dt)
            IconTarget{}.step(24,b,y,vb,vy,std::min(dt,.048-t));
        assert(b>1.15 && b<1.3);
    }
    // Interrupt a rapid sweep in either direction at different velocities.
    for(double dt:{.004,.008,.016,.032})for(int stop=1;stop<=32;++stop){
        double z=1,x=0,v=0,vx=0;
        for(int i=0;i<stop+100;++i){
            const auto target=i<stop?hover(96*std::cos(i*dt*19.)):IconTarget{};
            target.step(24,z,x,v,vx,dt);
            assert(z>=1 && z<=1.45+1e-9 && std::abs(x)+12*z<=21+1e-8);
        }
        assert(z==1 && !x && !v && !vx);
    }
    // Exercise the production curve and separation together, including
    // a reversal while the trailing icon passes into the tray.
    for(double dt:{.004,.008,.016,.032}){
        double z=1,x=0,v=0,vx=0,b=1,y=0,w=0,vy=0;
        for(int i=0;i<240;++i){
            const double distance=i<150?33+11*std::cos(i*.18):44;
            const double overlap=i<150?7*(1-std::cos(i*.23)):0;
            const double pointer=24+62*std::sin(i*.32);
            auto left=i<150?hover(pointer):IconTarget{};
            auto right=i<150?hover(pointer-distance):IconTarget{};
            right.avoidTray(44,44-overlap,44,24);
            std::vector<IconSlot> pair{{nullptr,&z,0,24,left,0,z,x},{nullptr,&b,distance,24,right,0,b,y}};
            separateIcons(pair);
            pair[0].goal.step(24,z,x,v,vx,dt);
            pair[1].goal.step(24,b,y,w,vy,dt);
            assert(12*b+y<=20-overlap+1e-8);
            const double nativeGap=distance+right.restCenter(24)-24;
            assert(distance+y-x-12*(b+z)>=std::min(0.,nativeGap)-1e-8);
        }
        assert(z==1 && b==1 && !x && !y && !v && !vx && !w && !vy);
    }
    // The pink and cyan buttons briefly sit only 21.57 DIP apart on launch.
    // A returning spring can be much larger than its new goal.
    for(double dt:{.008,.016,.032,.12}){
        double a=1.35,b=1.5,x=.8,y=-.5,va=1,vb=2,vx=3,vy=-1;
        for(int i=0;i<160;++i){
            double distance=i<10?21.57:i<25?28.:44.;
            IconTarget left,right;
            if(i<40){
                left.scale=i%2?1.5:1.35;
                right.scale=i%2?1.35:1.5;
                left.shift=i%2?1.:-1.;
                right.shift=-left.shift;
            }
            if(i>=15 && i<32)right.avoidTray(44,40,44,24);
            std::vector<IconSlot> icons{{nullptr,&b,distance,24,right},{nullptr,&a,0,24,left}};
            separateIcons(icons);
            left=icons[0].goal;
            right=icons[1].goal;
            assert((left.scale+right.scale)*12+left.shift-right.shift<=std::max(distance,24.)+1e-8);
            left.step(24,a,x,va,vx,dt);
            right.step(24,b,y,vb,vy,dt);
            assert((a+b)*12+x-y<=std::max(distance,24.)+1e-8);
            assert(a>=1 && b>=1);
        }
        assert(a==1 && b==1 && x==0 && y==0 && va==0 && vb==0 && vx==0 && vy==0);
    }
    // Image layers, a different root at the same coordinate and a squeezed middle button.
    int a,b,c,other;
    std::vector<IconSlot> icons{{nullptr,&c,56,24,{1.5}},{nullptr,&b,28,24,{1.5}},
        {&other,&a,28,24,{1.5}},{nullptr,&a,0,24,{1.5}},{nullptr,&a,0,24,{1.5}}};
    separateIcons(icons);
    for(auto& icon:icons)assert(icon.goal.scale==(icon.root?1.5:28./24));
    // One spring can use all the free space. The old trailing button can
    // also move a half-button ahead of its neighbour on the first frame.
    for(double sweep:{0.,22.}){
        std::vector<IconSlot> pair{{nullptr,&a,0,24,{1.5}},{nullptr,&b,30,24,{},sweep}};
        separateIcons(pair);
        assert(pair[0].goal.scale==(sweep?1.:1.5));
    }
    for(double dpi:{1.,1.25,2.}){
        long origin=-1920,px=origin+long(32*dpi);
        assert(taskbarX(px,origin,dpi)==32);
        for(double overlap:{0.,4.,8.,9.,14.,44.}){
            std::vector<IconSlot> pair{{nullptr,&a,0,24,{1.5,1}},{nullptr,&b,taskbarX(px,origin,dpi),24,{1.5,-1}}};
            pair.back().goal.avoidTray(44,44-overlap,44,24);
            separateIcons(pair);
            auto& l=pair.front().goal;
            auto& r=pair.back().goal;
            assert(22+r.shift+12*r.scale<=42-overlap+1e-8);
            if(overlap<=14)assert(l.shift+12*l.scale<=32+r.shift-12*r.scale+1e-8);
        }
    }
    // A returning spring keeps unused room after its target changes to 1x.
    for(double dt:{.008,.016,.032,.12}){
        double zoom=1.5,offset=0,v=0,dx=0;
        std::vector<IconSlot> pair{{nullptr,&a,0,24,{},0,zoom,offset},{nullptr,&b,30,24,{}}};
        separateIcons(pair);
        smoothMotion(zoom,v,1,dt,29.,.0008);
        double freeReturn=zoom;
        pair.front().goal.constrain(24,zoom,offset,v,dx);
        if(zoom!=freeReturn){printf("return %.3f clipped to %.3f\n",freeReturn,zoom);return 1;}
    }
    for(bool tray:{true,false,true}){
        assert(!IconTarget::canHover(true,tray,tray,100,144));
        assert(IconTarget::canHover(false,tray,tray,100,144));
        assert(IconTarget::canHover(false,tray,tray,144,144)==!tray);
    }
    // Hover fades across the last button's padding. A pointer over the
    // chevron must not drive the last app even at the largest radius.
    for(double radius:{40.,80.,220.}){
        double previous=1.;
        assert(IconTarget::wave(0,radius,22,10)==1.);
        for(int i=0;i<=44;++i){
            const double strength=IconTarget::wave(i,radius,22-i,10);
            assert(strength>=0 && strength<=previous);
            if(i>=22)assert(strength==0);
            previous=strength;
        }
        assert(IconTarget::wave(0,radius,5,10)==.5);
        assert(IconTarget::wave(0,radius,1,0)==1);
    }

    // Keep the desired position when it fits, even while the native
    // button itself crosses the tray. Avoid only the excess otherwise.
    for(double overlap:{0.,7.999,8.,8.001,10.,14.}){
        IconTarget goal;
        goal.avoidTray(44,44-overlap,44,24);
        assert(goal.scale==1 && std::abs(goal.shift-std::min(0.,8.-overlap))<1e-8);
        if(overlap<=8.)assert(goal.shift==0);
        double s=1.5,dx=2,v=1,vx=1;
        goal.constrain(24,s,dx,v,vx);
        assert(22+12*s+dx<=42-overlap+1e-8);
        assert(22-12*s+dx>=2-1e-8);
    }
    IconTarget shifted{1.25,.7};
    shifted.avoidTray(44,42,44,24);
    assert(shifted.scale==1.25 && shifted.shift==.7);
    IconTarget narrow{1.5,1.};
    narrow.avoidTray(34,34,34,24);
    assert(narrow.scale==1.25 && narrow.shift==0);
    for(double gap:{0.,.5,2.,4.}){
        IconTarget rest;
        rest.avoidTray(34,34+gap,34,32);
        double s=1,dx=0,v=0,vx=0;
        rest.constrain(32,s,dx,v,vx);
        assert(rest.scale==1 && rest.shift==0 && s==1 && dx==0);
    }
    // Reflow reverses while the pointer enters the tray and then leaves it.
    for(double dt:{.008,.016,.032}){
        double s=1.35,dx=.55,v=0,vx=0;
        for(int i=0;i<160;++i){
            double overlap=i<45 ? 14*std::abs(std::sin(i*.21)) : 0;
            IconTarget goal;
            if(i<8 || (i>=20 && i<32))goal.scale=1.35;
            goal.avoidTray(44,44-overlap,44,24);
            double omega=goal.scale>s?34.:29.;
            smoothMotion(s,v,goal.scale,dt,omega,.0008);
            smoothMotion(dx,vx,goal.shift,dt,omega,.015);
            goal.constrain(24,s,dx,v,vx);
            assert(22+12*s+dx<=42-overlap+1e-8);
            assert(22-12*s+dx>=2-1e-8);
        }
        assert(s==1 && dx==0 && v==0 && vx==0);
    }
    for(double x:{1561.97,1539.70}){
        double tray=x>1550?1592:1570;
        double s=1.35, dx=.55, v=0, vx=0;
        for(int i=0;i<60;++i){
            // Click while hovered, leave immediately and return during native motion.
            IconTarget goal;
            if(i==0 || i==9)goal.scale=1.35;
            if(i<22)goal.avoidTray(x+44,tray,44,24);
            smoothMotion(s,v,goal.scale,.016,29.,.0008);
            smoothMotion(dx,vx,goal.shift,.016,29.,.015);
            goal.constrain(24,s,dx,v,vx);
            if(i<22)assert(x+22+12*s+dx<=tray-2+1e-8);
        }
        assert(s==1 && dx==0 && v==0 && vx==0);
    }

    double prior=0;
    for(double overlap:{35.9,36.,36.1,40.,44.}){
        IconTarget goal;
        goal.avoidTray(44,44-overlap,44,24);
        assert(goal.scale>0 && 22+goal.shift+goal.scale*12<=44-overlap-2+1e-8);
        if(prior)assert(goal.scale<=prior);
        prior=goal.scale;
    }
    for(int steps=4;steps<=16;steps*=2){
        double s=1,v=0;
        for(int i=0;i<steps;i++){
            double old=s;
            smoothMotion(s,v,1.3,.128/steps,34.,.0008);
            assert(s>=old && s<=1.3);
        }
        assert(s>1.27 && s<1.29);
        printf("%d ms: %.5f ",128/steps,s);
        for(int i=0;i<4*steps;i++){
            smoothMotion(s,v,1,.128/steps,29.,.0008);
            assert(s>=1 && s<=1.3);
        }
        assert(s==1 && v==0);
        printf("returned %.4f\n",s);
    }
}
""")
    root=Path(os.environ['LOCALAPPDATA'])/'Windhawk/Compiler/bin'
    subprocess.run([str(root/'clang++.exe'),'-std=c++23','-target','x86_64-w64-mingw32','-static',str(file),'-o',str(out)],check=True)
    subprocess.run([str(out)],check=True)
