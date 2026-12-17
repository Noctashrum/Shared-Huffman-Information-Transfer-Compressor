// Offline artwork for the Windows icon. Self-contained orthographic
// ray marcher; signed distance fields in right-handed Z-up coordinates.
// Renders to RGBA8 stdout. The application only uses the embedded PNGs.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <thread>
#include <atomic>
#include <io.h>
#include <fcntl.h>
using namespace std;
struct V {
    float x,y,z;
    V(float a=0):x(a),y(a),z(a){}
    V(float a,float b,float c):x(a),y(b),z(c){}
    V operator+(V v)const{return {x+v.x,y+v.y,z+v.z};}
    V operator-(V v)const{return {x-v.x,y-v.y,z-v.z};}
    V operator*(V v)const{return {x*v.x,y*v.y,z*v.z};}
    float dot(V v)const{return x*v.x+y*v.y+z*v.z;}
    V unit()const{return *this*(1/sqrtf(dot(*this)));}
    V cross(V v)const{return {y*v.z-z*v.y,z*v.x-x*v.z,x*v.y-y*v.x};}
};
V rotate(V p,float angle){
    float co=cosf(angle),si=sinf(angle);
    return {co*p.x-si*p.y,si*p.x+co*p.y,p.z};
}
float clip(float x){return clamp(x,0.f,1.f);}
float frac(float x){return x-floorf(x);}
V mix(V a,V b,float t){return a+(b-a)*t;}
float box(V p,float x,float y,float z,float b,float lip=0) {
    float i=fabsf(p.x)-x+b,j=fabsf(p.y)-y+b;
    float a=sqrtf(max(i,0.f)*max(i,0.f)+max(j,0.f)*max(j,0.f))+min(max(i,j),0.f)-b+lip;
    float c=fabsf(p.z)-z+lip;
    return min(max(a,c),0.f)+sqrtf(max(a,0.f)*max(a,0.f)+max(c,0.f)*max(c,0.f))-lip;
}
enum {ORANGE=1, SHEETS, WEBBING, STEEL, BLACK, LABEL, PRINT, WELT, STITCH};
struct Hit {
    float d=100;
    int id=0;
    void put(float t,int k){if(t<d){d=t;id=k;}}
};
bool opened=false;
Hit shape(V p) {
    Hit h;
    const float gap=opened?.23f:0.f;
    // Rounded top and bottom plates, a stack of bound sheets and fine edge seams.
    V u=p;
    u.z=fabsf(u.z);
    h.put(box(u-V(0,0,.462f+gap),1.42,1.005,.09,.17,.065),ORANGE);
    h.put(box(u-V(0,0,.369f+gap),1.358,.957,.038,.155,.025),WELT);
    float z=p.z;
    if (opened) {
        for (int i=-1;i<=1;++i) {
            V s=rotate(p-V(i*.028f,0,i*.34f),i*.055f);
            h.put(box(s,1.365,.949,.116,.11,.015),SHEETS);
        }
    }else {
        h.put(box(p,1.36,.951,.355,.122,.025),SHEETS);
    }
    // Raised paper label, two bars and vertical marks.
    V top=p-V(.75f,-.42f,.555f+gap);
    h.put(box(top,.415,.25,.006,.05,.004),LABEL);
    if (top.z>-.04f) {
        for (int i=0;i<3;i++) {
            float w=i==2?.18f:.325f;
            h.put(box(top-V(w-.325f,.127f-i*.122f,.008f),w,.024,.003,.018,.002),PRINT);
        }
    }
    if (opened) return h;
    // Elastic strap over the covers. The polished buckle sits on the front edge.
    V q=p-V(-.482f,0,0);
    auto band=[](V r,float width,float thickness) {
        V w(r.y,r.z,r.x);
        return box(w,1.035f+thickness,.579f+thickness,width,.127,.012);
    };
    float shell=band(q,.302,0);
    h.put(max(shell,-band(q,.36,-.057)),WEBBING);
    V sides=q; sides.x=fabsf(q.x)-.257f;
    if (fabsf(sides.x)<.10f || shell<.10f) {
        float d=band(q,.322,.004);
        h.put(max(max(d,-band(q,.325,-.005)),fabsf(sides.x)-.009f),STITCH);
    }
    V r=q-V(0,-1.065f,.015f);
    V metal(r.x,r.z,r.y);
    h.put(box(metal,.387,.314,.058,.104,.037),BLACK);
    h.put(box(metal-V(0,0,-.056f),.377,.307,.055,.092,.036),STEEL);
    h.put(box(metal-V(0,0,-.104f),.286,.21,.013,.051,.009),BLACK);
    h.put(box(metal-V(0,.01f,-.117f),.249,.166,.028,.04,.018),WEBBING);
    h.put(box(metal-V(0,.058f,-.151f),.317,.044,.041,.038,.026),STEEL);
    h.put(box(metal-V(0,-.049f,-.17f),.041,.14,.027,.032,.017),STEEL);
    // Keeper loop.
    V loop=q-V(0,-.53f,.595f);
    h.put(box(loop,.321,.081,.041,.047,.022),BLACK);
    h.put(box(loop,.302,.072,.044,.044,.016),STEEL);
    return h;
}
V normal(V p){
    constexpr float s=.0007f;
    V i(s,0,0),j(0,s,0),k(0,0,s);
    return V(shape(p+i).d-shape(p-i).d,shape(p+j).d-shape(p-j).d,shape(p+k).d-shape(p-k).d).unit();
}
float visibility(V origin,V l){
    float t=.01f,a=1;
    for(int i=0;i<18 && t<1.5f;i++){
        float d=shape(origin+l*t).d;
        if(d<.0005)return .03f;
        a=min(a,6*d/t);
        t+=d;
    }
    return clip(a);
}
struct Color {V rgb;float a;};
Color render(float x,float y){
    const V view=V(3.7f,-8.5f,5.95f).unit();
    const V right=V(0,0,1).cross(view).unit();
    const V up=view.cross(right);
    V p=right*x+up*(y-.04f)+view*3;
    for(int i=0;i<100;i++) {
        Hit h=shape(p);
        if(h.d<.00045f){
            V n=normal(p);
            V color(.12,.12,.12);
            float metal=0,gloss=.20f;
            switch(h.id){
            case ORANGE:color=V(1,.205,.022);gloss=.34;break;
            case SHEETS:{
                float fibre=frac(sinf(floorf(p.z*167)*1.345f)*153.4f);
                float seam=frac((p.z+.036f)*12.6f);
                float w=(.86f+fibre*.15f)*(seam<.072f?.67f:1.f);
                float shadow=1-clip((fabsf(p.z)-.25f)*2.6f);
                if(!opened) shadow*=.6f+.4f*clip((fabsf(p.x+.48f)-.285f)*4);
                color=V(.93,.96,1)*(w*shadow);gloss=.03;break;
            }
            case WEBBING:color=V(.033,.039,.050)*(1+.19f*sinf(p.x*196)*cosf((p.y+p.z)*289));gloss=.08;break;
            case BLACK:color=V(.011,.013,.016);gloss=.11;break;
            case STEEL:color=V(.67,.72,.78);metal=.95;gloss=.61;break;
            case WELT:color=V(.58,.123,.011);break;
            case STITCH:color=V(.11,.115,.123);gloss=.05;break;
            case LABEL:color=V(1,.95,.827);gloss=.06;break;
            case PRINT:color=V(.38,.34,.305);gloss=.02;break;
            }
            V light=V(-4,-4,7).unit();
            V source=p+n*.003f;
            float shadow=visibility(source,light);
            float occlusion=0.f;
            for(float d:{.022f,.07f,.18f,.36f})occlusion+=clip(1-shape(source+n*d).d/d)*.20f;
            V env=V(.51f,.55f,.62f)*(.72f+.25f*n.z+.09f*max(-n.y,0.f));
            V direct=V(1.1,1.03,.94)*(clip(n.dot(light))*shadow);
            V reflection=n*(2*n.dot(view))-view;
            float f=powf(1-clip(n.dot(view)),3);
            float stripe=clip(.44f+.5f*sinf(8*reflection.z+2*reflection.y));
            float spec=powf(clip(reflection.dot(light)),16)*shadow;
            float rim=powf(clip(reflection.dot(V(.43f,.65f,.5f).unit())),15);
            float studio=(.24f+stripe*.68f+spec+rim)*metal;
            V lit=color*(env+direct)*(1-metal)+(color*studio)+V(gloss*(spec+rim+f*.68f));
            return {lit*(1-occlusion),1};
        }
        p=p-view*h.d;
        if(p.dot(view)<-2.8f)break;
    }
    float sx=(x-.10f)/1.28f,sy=(y+.73f)/.36f;
    float alpha=.29f*expf(-(sx*sx+sy*sy)*1.7f);
    return {V(.055,.034,.015),alpha};
}
int main(int argc,char** argv){
    opened=argc>1;
    constexpr int w=512,h=448,aa=2;
    vector<unsigned char> pixels(w*h*4);
    atomic<int> row{0};
    auto work=[&]{
        for(;;){
            int j=row++;
            if(j>=h)break;
            for(int i=0;i<w;++i){
                V sum;
                float a=0.f;
                for(int v=0;v<aa;v++)for(int u=0;u<aa;u++){
                    float x=(i+(u+.5f)/aa-w*.5f)*3.94f/w;
                    float y=(h*.5f-j-(v+.5f)/aa)*3.94f/w;
                    auto shot=render(x,y);
                    sum=sum+shot.rgb*shot.a;a+=shot.a;
                }
                auto* b=pixels.data()+4*(i+w*j);
                auto srgb=[&](float c){return (unsigned char)(.5f+255*powf(clip(c/max(a,1e-6f)),.454545f));};
                b[0]=srgb(sum.x);b[1]=srgb(sum.y);b[2]=srgb(sum.z);b[3]=(unsigned char)(.5f+255*clip(a/(aa*aa)));
            }
        }
    };
    vector<thread> group;
    for(int t=0;t<8;++t) group.emplace_back(work);
    for(auto& t:group)t.join();
    _setmode(_fileno(stdout),_O_BINARY);
    return fwrite(pixels.data(),1,pixels.size(),stdout)!=pixels.size();
}
