#include <GLES3/gl3.h>
#include "cform.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <stdexcept>
#include <vector>
#ifdef __ANDROID__
#include <jni.h>
#endif

namespace {
using V = collision::Point;
struct Vertex { V point, color; };
struct Wall { float x,z,w,d; };
constexpr float pi = 3.14159265f;
constexpr const char* vs = R"(#version 300 es
layout(location=0) in vec3 position;
layout(location=1) in vec3 color;
uniform vec3 eye;
uniform vec3 rightAxis;
uniform vec3 forward;
uniform float aspect;
out vec3 tint;
out vec3 world;
void main(){
    vec3 v=color.r<0. ? position : position-eye;
    vec3 up=cross(forward,rightAxis);
    float z=dot(v,forward);
    gl_Position=vec4(1.58*dot(v,rightAxis)/aspect,1.58*dot(v,up),1.001*z-0.16,z);
    tint=color;
    world=color.r<0. ? position+eye : position;
})";
constexpr const char* fs = R"(#version 300 es
precision highp float;
in vec3 tint;
in vec3 world;
uniform vec3 eye;
uniform float time;
uniform bool flight;
out vec4 pixel;
float hash(vec2 p){
    vec3 a=fract(p.xyx*vec3(.1031,.1030,.0973));
    a+=dot(a,a.yzx+33.33);
    return fract((a.x+a.y)*a.z);
}
float noise(vec2 uv){
    vec2 p=floor(uv),t=fract(uv);
    t=t*t*(3.-2.*t);
    return mix(mix(hash(p),hash(p+vec2(1,0)),t.x),
               mix(hash(p+vec2(0,1)),hash(p+1.),t.x),t.y);
}
void main(){
    vec3 ray=normalize(world-eye);
    vec3 sun=normalize(vec3(.46,.22,1.));
    float s=max(0.,dot(ray,sun));
    vec3 fog=vec3(.69,.68,.58)+vec3(.29,.17,.055)*pow(s,8.);
    vec3 c;
    if(tint.r < 0.){
        float h=max(0.,ray.y);
        vec2 uv=ray.xz/(h+.12)*1.4+vec2(.009*time,0);
        float n=noise(uv)*.68+noise(uv*2.9)*.32;
        c=mix(fog,vec3(.19,.265,.285),smoothstep(0.,.86,h));
        c+=(n-.52)*.37*smoothstep(0.,.23,h);
        c+=vec3(1.,.72,.36)*(.33*pow(s,100.)+.88*smoothstep(.99945,.9998,s));
    } else {
        float d=distance(world,eye);
        vec2 uv=world.xz+world.y*vec2(.37,.91);
        float grain=noise(uv*2.)*.18+noise(uv*.27)*.28;
        c=tint*(.77+grain);
        if(!flight && world.y<.005 && world.y>-.01) {
            float x=abs(world.x);
            float road=smoothstep(2.45,3.,x+grain-.23);
            c=mix(vec3(.33,.305,.255),vec3(.31,.325,.17),road)*(.52+grain*2.);
            c*=1.-.21*(1.-smoothstep(.08,.32,abs(x-1.14+sin(world.z*.56)*.06)));
            c*=1.-.23*(1.-smoothstep(0.,.12,abs(x-2.15)));
            c+=vec3(.2,.18,.12)*(1.-smoothstep(.03,.065,x))*step(2.5,mod(world.z,4.));
            c*=1.-.42*(1.-smoothstep(.1,1.,length((world.xz-vec2(-6.8,10.))/vec2(6.,5.))));
        }
        if(tint.r>1.5) c=vec3(1.,.32,.035)*(.9+.38*sin(time*4.));
        c=mix(c,fog,1.-exp(-(flight?.00018:.00076)*d*d));
    }
    vec2 p=gl_FragCoord.xy;
    c+=(hash(p)-.5)*.028;
    pixel=vec4(c,1.);
})";

struct Scene {
    std::vector<Vertex> mesh;
    std::vector<Wall> walls;
    std::mt19937 rng{505};
    float x=0,z=-7,yaw=0,pitch=0,time=0;
    GLuint program=0, vao=0, vbo=0;
    GLint eyeLoc=-1, rightLoc=-1, forwardLoc=-1, aspectLoc=-1, timeLoc=-1;
    float rnd() { return float(rng()%10000)/10000.f; }
    void tri(V a,V b,V c,V rgb){
        mesh.insert(mesh.end(),{{a,rgb},{b,rgb},{c,rgb}});
    }
    void quad(V a,V b,V c,V d,V color){
        tri(a,b,c,color); tri(a,c,d,color);
    }
    void box(float cx,float cy,float cz,float w,float h,float d,V c,bool solid=false){
        if(solid) walls.push_back({cx,cz,w*.5f,d*.5f});
        float a=cx-w*.5f,b=cx+w*.5f,l=cz-d*.5f,r=cz+d*.5f,u=cy+h*.5f,v=cy-h*.5f;
        auto shade=[c](float light){return V{c.x*light,c.y*light,c.z*light};};
        quad({a,v,l},{a,u,l},{b,u,l},{b,v,l},shade(.76f));
        quad({a,v,r},{a,u,r},{b,u,r},{b,v,r},shade(.93f));
        quad({a,v,l},{a,u,l},{a,u,r},{a,v,r},shade(.6f));
        quad({b,v,l},{b,u,l},{b,u,r},{b,v,r},shade(.9f));
        quad({a,u,l},{a,u,r},{b,u,r},{b,u,l},shade(1.13f));
        quad({a,v,l},{a,v,r},{b,v,r},{b,v,l},shade(.45f));
    }
    void build(){
        V iron{.29f,.235f,.19f},dark{.12f,.14f,.13f},stone{.53f,.5f,.405f};
        V rust{.57f,.23f,.105f},light{2.8f,.5f,.1f};
        mesh.reserve(140000);
        quad({-90,0,-90},{90,0,-90},{90,0,90},{-90,0,90},stone);
        for(int i=0;i<90;i++){
            float a=i*2*pi/90,b=(i+1)*2*pi/90;
            V low{57*std::sin(a),-1,57*std::cos(a)};
            V next{57*std::sin(b),-1,57*std::cos(b)};
            quad(low,next,{next.x,9+5*std::sin(b*5),next.z},
                 {low.x,9+5*std::sin(a*5),low.z},dark);
        }
        for(int i=0;i<420;i++){
            float tx=rnd()*108-54,tz=rnd()*108-54,h=4+rnd()*9;
            if(std::abs(tx)<13 && tz>-19 && tz<38)continue;
            box(tx,h*.32f,tz,.24f,h*.65f,.24f,iron,true);
            for(int j=0;j<3;j++){
                float base=h*(.18f+j*.19f),rad=h*(.23f-j*.04f);
                for(int k=0;k<6;k++){
                    float a=k*pi/3,b=(k+1)*pi/3,t=.1f+rnd()*.095f;
                    tri({tx+rad*std::cos(a),base,tz+rad*std::sin(a)},
                        {tx+rad*std::cos(b),base,tz+rad*std::sin(b)},
                        {tx,base+h*.45f,tz},{t,t+.045f,t-.012f});
                }
            }
        }
        for(int i=0;i<6200;i++){
            float gx=rnd()*40-20,gz=rnd()*58-17;
            if(std::abs(gx)<2.75f) continue;
            float h=.08f+rnd()*.47f;
            tri({gx-.05f,0,gz},{gx+.05f,0,gz},{gx+.12f,h,gz-.06f},{.31f+h*.38f,.32f+h*.26f,.14f});
        }
        // Gatehouse and canopy.
        box(-6.5f,1.65f,11,7,3.3f,6,stone,true);
        box(-6.5f,3.42f,11,7.8f,.26f,6.7f,iron);
        box(-6.5f,.32f,11,7.1f,.64f,6.1f,dark);
        for(float wx:{-8.6f,-6.6f,-4.6f}){
            box(wx,1.92f,7.96f,1.65f,1.35f,.12f,dark);
            box(wx,1.92f,7.86f,.09f,1.4f,.1f,iron);
            box(wx,1.92f,7.86f,1.7f,.08f,.1f,iron);
        }
        box(-2.96f,1.2f,10,.15f,2.4f,1.5f,iron);
        for(float xx:{4.f,7.f})for(float zz:{12.f,15.f})
            box(xx,3,zz,.23f,6,.23f,iron,true);
        box(5.5f,5.7f,13.5f,4.6f,.28f,4.6f,dark);
        box(5.5f,6.3f,13.5f,3.5f,1.1f,3.5f,iron);
        box(5.5f,7.35f,13.5f,3.35f,1,3.35f,dark);
        for(float xx:{3.8f,5.5f,7.2f})for(float zz:{11.8f,15.2f})
            box(xx,7.35f,zz,.11f,1.2f,.11f,stone);
        box(5.5f,8,13.5f,4.35f,.28f,4.35f,rust);
        box(6,9.7f,14,.06f,3.5f,.06f,dark);
        box(6,11.5f,14,.18f,.18f,.18f,light);
        for(int i=0;i<16;i++) box(5.5f,.25f+i*.34f,12,.98f,.06f,.1f,iron);
        for(float xx:{5.f,6.f}) box(xx,2.8f,12,.07f,5.6f,.07f,iron,true);
        for(int i=-3;i<=5;i++){
            float p=1.f+i*9.f;
            box(-3.75f,3.6f,p,.21f,7.2f,.21f,iron,true);
            box(-3.75f,6.8f,p,1.9f,.14f,.18f,iron);
            for(float xx:{-4.46f,-3.04f})box(xx,6.91f,p+4.5f,.028f,.028f,9,dark);
        }
        for(int i=0;i<12;i++){
            float p=3.7f+i*1.55f;
            box(p,1.05f,19,1.5f,2.1f,.26f,stone,true);
            box(-p,1.05f,19,1.5f,2.1f,.26f,stone,true);
        }
        for(float side:{-1.f,1.f}){
            box(side*2.6f,.54f,5,2.45f,1.08f,.7f,stone,true);
            for(int i=-2;i<=2;i++)
                box(side*2.6f+i*.46f,.84f,4.64f,.22f,.32f,.05f,rust);
            box(side*2.7f,2.2f,18,.24f,4.4f,.26f,iron,true);
        }
        box(0,4.45f,18,6,.22f,.28f,iron);
        for(int i=0;i<9;i++) box(-2.4f+i*.6f,4.1f,18,.6f,.53f,.22f,i%2?stone:rust);
        for(int i=0;i<4;i++) {
            float p=4.1f+i*1.3f;
            box(p,.62f,7,1.24f,1.24f,1.24f,iron,true);
            box(p,.62f,6.35f,1.23f,.12f,.06f,dark);
        }
        box(0,.65f,26,1.2f,1.3f,1.2f,iron,true);
        box(0,1.55f,26,.45f,.55f,.45f,light);
        box(0,1.9f,26,.6f,.12f,.6f,dark);
        box(0,4.3f,26,.06f,4.8f,.06f,dark);
        box(0,6.75f,26,.22f,.22f,.22f,light);
    }
    struct Batch { float x,z,radius; GLint start; GLsizei count; };
    std::vector<Batch> batches;
    float altitude=1.68f;
    bool flight=false;
    GLsizei count=0;
    void loadMap(const char* path) {
        collision::Model data(path);
        flight=true;
        const auto& h=data.header;
        x=(h.low.x+h.high.x)*.5f;
        z=(h.low.z+h.high.z)*.5f-22;
        altitude=(h.low.y+h.high.y)*.5f+4;
        auto key=[&](const collision::Face& f){
            const V a=data.vertices[f.a],b=data.vertices[f.b],c=data.vertices[f.c];
            return std::make_pair(int(std::floor((a.x+b.x+c.x)/144.f)),
                                  int(std::floor((a.z+b.z+c.z)/144.f)));
        };
        std::sort(data.faces.begin(),data.faces.end(),[&](const auto& a,const auto& b){
            return key(a)<key(b);
        });
        mesh.reserve(data.faces.size()*3+36);
        std::pair<int,int> previous{};
        for(const auto& f:data.faces) {
            auto cell=key(f);
            if(batches.empty() || cell!=previous){
                batches.push_back({cell.first*48.f+24,cell.second*48.f+24,0,
                                   static_cast<GLint>(mesh.size()),0});
                previous=cell;
            }
            const V a=data.vertices[f.a],b=data.vertices[f.b],c=data.vertices[f.c];
            auto& batch=batches.back();
            for(auto p:{a,b,c}){
                float dx=p.x-batch.x,dz=p.z-batch.z;
                batch.radius=std::max(batch.radius,dx*dx+dz*dz);
            }
            const V u{b.x-a.x,b.y-a.y,b.z-a.z},v{c.x-a.x,c.y-a.y,c.z-a.z};
            const V n{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
            const float len=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);
            if(len<.000001f)continue;
            float lum=.55f+.58f*std::abs(n.x*.36f+n.y*.78f+n.z*.51f)/len;
            float slope=std::abs(n.y)/len;
            V base=slope>.94f?V{.39f,.42f,.25f}:slope>.65f?V{.56f,.28f,.15f}:
                slope>.09f?V{.18f,.26f,.19f}:V{.54f,.45f,.37f};
            tri(a,b,c,{base.x*lum,base.y*lum,base.z*lum});
            batch.count+=3;
        }
        if(mesh.empty())throw std::runtime_error("Empty CFORM");
        for(auto& group:batches)group.radius=std::sqrt(group.radius);
    }
    bool freeAt(float px,float pz) const {
        if(std::abs(px)>11.8f || pz< -14 || pz>34) return false;
        for(const auto& wall:walls)
            if(std::abs(px-wall.x)<wall.w+.32f && std::abs(pz-wall.z)<wall.d+.32f) return false;
        return true;
    }
    void move(float dx,float dz,float dt){
        if(flight){
            const float step=14.f*std::clamp(dt,0.f,.06f)/std::max(1.f,std::hypot(dx,dz));
            x+=step*(dx*std::cos(yaw)+dz*std::sin(yaw)*std::cos(pitch));
            z+=step*(dz*std::cos(yaw)*std::cos(pitch)-dx*std::sin(yaw));
            altitude+=step*dz*std::sin(pitch);
            return;
        }
        const float dist=3.8f*std::clamp(dt,0.f,.06f)/std::max(1.f,std::hypot(dx,dz));
        const float nx=x+dist*(dx*std::cos(yaw)+dz*std::sin(yaw));
        const float nz=z+dist*(dz*std::cos(yaw)-dx*std::sin(yaw));
        if(freeAt(nx,z)) x=nx;
        if(freeAt(x,nz)) z=nz;
    }
    static GLuint shader(GLenum type,const char* src){
        GLuint id=glCreateShader(type);
        glShaderSource(id,1,&src,nullptr);
        glCompileShader(id);
        GLint ok=0; glGetShaderiv(id,GL_COMPILE_STATUS,&ok);
        if(!ok){
            char info[512]{};
            glGetShaderInfoLog(id,sizeof(info),nullptr,info);
            glDeleteShader(id);
            throw std::runtime_error(info);
        }
        return id;
    }
    void init(const char* path=nullptr){
        if(path) loadMap(path); else build();
        count=static_cast<GLsizei>(mesh.size());
        box(0,0,0,180,180,180,{-1,0,0});
        program=glCreateProgram();
        for(auto type:{GL_VERTEX_SHADER,GL_FRAGMENT_SHADER}){
            GLuint id=shader(type,type==GL_VERTEX_SHADER?vs:fs);
            glAttachShader(program,id); glDeleteShader(id);
        }
        glLinkProgram(program);
        GLint ok=0; glGetProgramiv(program,GL_LINK_STATUS,&ok);
        if(!ok)throw std::runtime_error("GLES link failed");
        glUseProgram(program);
        glUniform1i(glGetUniformLocation(program,"flight"),flight);
        eyeLoc=glGetUniformLocation(program,"eye");
        rightLoc=glGetUniformLocation(program,"rightAxis");
        forwardLoc=glGetUniformLocation(program,"forward");
        aspectLoc=glGetUniformLocation(program,"aspect");
        timeLoc=glGetUniformLocation(program,"time");
        glGenVertexArrays(1,&vao); glBindVertexArray(vao);
        glGenBuffers(1,&vbo); glBindBuffer(GL_ARRAY_BUFFER,vbo);
        glBufferData(GL_ARRAY_BUFFER,mesh.size()*sizeof(Vertex),mesh.data(),GL_STATIC_DRAW);
        for(unsigned i=0;i<2;i++){
            glEnableVertexAttribArray(i);
            glVertexAttribPointer(i,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(i*sizeof(V)));
        }
        std::vector<Vertex>().swap(mesh);
        glEnable(GL_DEPTH_TEST);
        if(glGetError()!=GL_NO_ERROR)throw std::runtime_error("GLES buffer error");
    }
    float draw(int w,int h,float dt,float dx,float dz,float angle,float tilt){
        yaw=angle; pitch=tilt; time+=dt;
        move(dx,dz,dt);
        glViewport(0,0,w,h);
        glClearColor(.69f,.68f,.58f,1.f);
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        glUseProgram(program); glBindVertexArray(vao);
        glUniform3f(eyeLoc,x,altitude,z);
        glUniform3f(rightLoc,std::cos(yaw),0,-std::sin(yaw));
        glUniform3f(forwardLoc,std::sin(yaw)*std::cos(pitch),std::sin(pitch),std::cos(yaw)*std::cos(pitch));
        glUniform1f(aspectLoc,float(w)/std::max(1,h));
        glUniform1f(timeLoc,time);
        if(flight){
            for(const auto& b:batches){
                float range=115.f+b.radius;
                if((x-b.x)*(x-b.x)+(z-b.z)*(z-b.z)<=range*range)
                    glDrawArrays(GL_TRIANGLES,b.start,b.count);
            }
        } else glDrawArrays(GL_TRIANGLES,0,count);
        glDrawArrays(GL_TRIANGLES,count,36);
        return std::hypot(x,z-26);
    }
};
}

#ifdef __ANDROID__
namespace {
thread_local Scene level;
thread_local bool ready = false;
}

extern "C" JNIEXPORT jstring JNICALL
Java_org_xray_corecheck_LevelActivity_createScene(JNIEnv* env,jclass,jfloat x,jfloat y,jfloat z,jstring file){
    ready=false;
    const char* path=file?env->GetStringUTFChars(file,nullptr):nullptr;
    if(file && !path)return nullptr;
    struct Release {
        JNIEnv* env; jstring file; const char* path;
        ~Release(){if(path)env->ReleaseStringUTFChars(file,path);}
    } release{env,file,path};
    try {
        level=Scene{};
        level.init(path);
        if(level.flight){
            if(std::isfinite(y)){ level.x=x; level.z=z; level.altitude=y; }
        } else if(level.freeAt(x,z)){level.x=x;level.z=z;}
        ready=true;
        return nullptr;
    } catch(const std::exception& error) {
        return env->NewStringUTF(error.what());
    } catch(...) {
        return env->NewStringUTF("Scene creation failed");
    }
}

extern "C" JNIEXPORT jfloat JNICALL
Java_org_xray_corecheck_LevelActivity_renderScene(JNIEnv* env,jclass,jint w,jint h,jfloat dt,
    jfloat dx,jfloat dz,jfloat angle,jfloat tilt,jfloatArray coords){
    if(!ready || !coords || env->GetArrayLength(coords)!=3) return -1;
    const float distance=level.draw(w,h,dt,dx,dz,angle,tilt);
    const jfloat pos[]={level.x,level.z,level.altitude};
    env->SetFloatArrayRegion(coords,0,3,pos);
    if(env->ExceptionCheck() || glGetError()!=GL_NO_ERROR)return -1;
    return distance;
}
#endif
