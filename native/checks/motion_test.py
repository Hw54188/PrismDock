"""Run the same damping function at different timer cadences."""
import os,subprocess,tempfile
from pathlib import Path
src=Path(__file__).resolve().parents[1].joinpath('motion.inc').read_text('utf8')
func=src[src.index('inline void smoothMotion'):src.index('struct Node')]
with tempfile.TemporaryDirectory() as tmp:
    file=Path(tmp)/'motion-test.cpp'
    out=file.with_suffix('.exe')
    file.write_text('#include <algorithm>\n#include <cmath>\n#include <cassert>\n#include <cstdio>\n'+func+r"""
int main(){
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
