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
