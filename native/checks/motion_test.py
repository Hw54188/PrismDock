"""Run the same damping function at different timer cadences."""
import os,subprocess,tempfile
from pathlib import Path
src=Path(__file__).resolve().parents[1].joinpath('motion.inc').read_text('utf8')
func=src[src.index('inline void smoothMotion'):src.index('struct Node')]
with tempfile.TemporaryDirectory() as tmp:
    file=Path(tmp)/'motion-test.cpp'
    out=file.with_suffix('.exe')
    file.write_text('#include <cmath>\n#include <cassert>\n#include <cstdio>\n'+func+r"""
int main(){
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
