#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <vector>
using std::vector;

// ---------- сенсорное управление ----------
float K=1, JX=0, JY=0; Vector2 Look={0,0}, joyO={0,0}, lookP={0,0}; int joyId=-1, lookId=-1;
bool cur[400], prv[400];
bool Down(int k){ return cur[k]; }
bool Pressed(int k){ return cur[k] && !prv[k]; }
// x<0: от правого края, x в пределах ±1000 от 5000: от центра; y<0: от низа
struct Btn { int key; const char *t; float x,y,r; int show; };
const Btn B[]={{KEY_ESCAPE,"II",300,40,30,5},{KEY_M,"КАРТА",300,115,36,5},
 {KEY_F,"СЕСТЬ",-80,-270,55,0},{KEY_LEFT_SHIFT,"ГАЗ+",-95,-110,70,0},{KEY_SPACE,"ПРЫЖ",-250,-90,60,0},
 {KEY_Q,"ОГОНЬ",-240,-240,60,1},{KEY_LEFT_CONTROL,"ВНИЗ",-390,-75,48,2},
 {KEY_ONE,"ПЕРЕД",4730,130,40,3},{KEY_TWO,"ЗАД",4820,130,40,3},{KEY_THREE,"ЛЕВО",4910,130,40,3},{KEY_FOUR,"ПРАВО",5000,130,40,3},
 {KEY_FIVE,"ВСЁ",5090,130,40,3},{KEY_H,"ХОП",5180,130,40,3},{KEY_T,"ТАНЕЦ",5270,130,40,3},
 {KEY_G,"НИТРО",4920,220,45,4},{KEY_R,"ЛЕЧ.",5080,220,45,4}};
bool vis[8];   // 0 игра, 1 пешком, 2 транспорт, 3 лоурайдер, 4 гараж, 5 пауза/карта
Vector2 At(const Btn &b){ float W=GetScreenWidth()/K; return { b.x<0?W+b.x : b.x>4000?W/2+b.x-5000 : b.x, b.y<0?720+b.y : b.y }; }
void Touch(){
  std::memcpy(prv,cur,sizeof cur); std::memset(cur,0,sizeof cur); Look={0,0}; bool j=false,l=false;
  for (int i=0;i<GetTouchPointCount();i++) {
    Vector2 p=Vector2Scale(GetTouchPosition(i),1/K); int id=GetTouchPointId(i);
    if (id==joyId) { j=true; JX=Clamp((p.x-joyO.x)/80,-1,1); JY=Clamp((p.y-joyO.y)/80,-1,1); continue; }
    if (id==lookId) { l=true; Look=Vector2Subtract(p,lookP); lookP=p; continue; }
    bool hit=false;
    for (auto &b:B) if (vis[b.show] && Vector2Distance(p,At(b))<b.r) cur[b.key]=hit=true;
    if (hit || !vis[0]) continue;
    if (p.x<GetScreenWidth()/K*.45f) { if (joyId<0) { joyId=id; joyO=p; j=true; } }
    else if (lookId<0) { lookId=id; lookP=p; l=true; }
  }
  if (!j) { joyId=-1; JX=JY=0; }
  if (!l) lookId=-1;
}

enum Type { CAR, BIKE, HELI, PLANE };
struct Def { const char *file, *name; Type type; float speed, accel; };
const Def D[] = {
 {"vaz_2106","Лоурайдер «Закат»",CAR,38,14},{"lada_priora","Приора",CAR,45,16},{"toyota_land_cruiser","Внедорожник",CAR,42,14},
 {"dodge_charger_sport","Маслкар",CAR,62,24},{"veyron_inspired_hypercar","Гиперкар",CAR,85,34},{"italian_mid_engine_coupe","Купе",CAR,75,30},
 {"japanese_track_coupe","Трек-купе",CAR,70,28},{"electric_gt_hypercar","Электро GT",CAR,80,40},{"offroad_buggy","Багги",CAR,45,20},
 {"formula_1_race_car","Болид",CAR,90,42},{"dragster","Драгстер",CAR,85,45},{"dragster_top_fuel","Топ-фьюел",CAR,100,55},
 {"mountain_bike","Горный велосипед",BIKE,14,6},{"bmx_trick_bike","BMX",BIKE,12,7},{"kugoo_g2_electric_scooter","Самокат",BIKE,16,8},
 {"standard_helicopter","Вертолёт",HELI,50,15},{"water_rescue_helicopter","Спасательный вертолёт",HELI,45,14},{"jetpack","Джетпак",HELI,30,18},
 {"fighter_jet","Истребитель",PLANE,160,35},{"crop_duster","Кукурузник",PLANE,60,14},{"passenger_airliner","Авиалайнер",PLANE,110,14},
 {"police_patrol_car","Патрульная машина",CAR,55,20},{"swat_armored_carrier","Бронеавтомобиль SWAT",CAR,35,10},
 {"light_territorial_armored_vehicle","Лёгкий броневик",CAR,35,10},{"police_tank","Танк",CAR,22,8},
 {"police_helicopter","Полицейский вертолёт",HELI,50,15},{"police_fighter_jet","Полицейский истребитель",PLANE,160,35}};
const int ND = sizeof(D)/sizeof(D[0]), PATROL=21, SWAT=22, TANK=24, PHELI=25, PJET=26;

struct Veh { int d; Vector3 p; float yaw=0, v=0, pitch=0, roll=0, nitro=0, h[4]={0}, hv[4]={0}; int ai=0, road=0, wp=0, dir=1; bool officer=false; };
struct Ped { Vector3 p; float yaw; int model; bool cop=false, dead=false; };
struct Item { Vector3 p; int kind; float wait=0; };

std::map<std::string, Model> models;
std::map<std::string, float> lift;
Material mat; Font font;
float G[181][181];
vector<BoundingBox> solid; vector<bool> hidden;
vector<vector<Vector3>> roads;
const Vector3 START={-1600,0,-110}, GARAGE={-1640,0,-110};

float Ground(float x, float z) {
  float fx=Clamp((x+3150)/35,0,179.99f), fy=Clamp((-z+3150)/35,0,179.99f); int i=(int)fx, j=(int)fy; fx-=i; fy-=j;
  float h=Lerp(Lerp(G[j][i],G[j][i+1],fx), Lerp(G[j+1][i],G[j+1][i+1],fx), fy);
  if (x>-367 && x<122 && z>2150 && z<2330) h=fmaxf(h,6);
  return h;
}
bool Blocked(Vector3 p, float r) {
  if (fabsf(p.x)>3100 || fabsf(p.z)>3100) return true;
  for (auto &b:solid) if (p.x>b.min.x-r && p.x<b.max.x+r && p.z>b.min.z-r && p.z<b.max.z+r && p.y<b.max.y && p.y+1.5f>b.min.y) return true;
  return false;
}
float Rnd(float a, float b) { return a+(b-a)*GetRandomValue(0,10000)/10000.f; }
Vector3 Fwd(float y) { return {cosf(y),0,-sinf(y)}; }
float Dist(Vector3 a, Vector3 b) { return Vector2Distance({a.x,a.z},{b.x,b.z}); }
float YawTo(Vector3 a, Vector3 b) { return atan2f(a.z-b.z, b.x-a.x); }
float Wrap(float a) { return atan2f(sinf(a),cosf(a)); }
void Text(const char *s, float x, float y, float size, Color c) {
  DrawTextEx(font,s,{x+2,y+2},size,1,Fade(BLACK,.7f)); DrawTextEx(font,s,{x,y},size,1,c);
}

void Draw(const std::string &n, Matrix m, Color tint=WHITE, int part=0) {   // part: 1 кузов, 2 колёса
  Model &md=models[n]; mat.maps[MATERIAL_MAP_DIFFUSE].color=tint;
  for (int i=0;i<md.meshCount;i++) {
    if (part) { BoundingBox b=GetMeshBoundingBox(md.meshes[i]);
      bool wheel = b.max.z<.85f && b.max.x-b.min.x<1.2f && fabsf(b.min.x+b.max.x)>1.6f && fabsf(b.min.y+b.max.y)>1.2f;
      if (wheel != (part==2)) continue; }
    DrawMesh(md.meshes[i], mat, m);
  }
}
Matrix Place(Vector3 p, float yaw, float scale=1, Matrix tilt=MatrixIdentity()) {
  Matrix m=MatrixMultiply(MatrixRotateX(-PI/2), MatrixScale(scale,scale,scale));
  m=MatrixMultiply(MatrixMultiply(m,tilt), MatrixRotateY(yaw));
  return MatrixMultiply(m, MatrixTranslate(p.x,p.y,p.z));
}
void DrawVeh(Veh &c) {
  Vector3 p=c.p; p.y+=lift[D[c.d].file];
  Matrix tilt=MatrixMultiply(MatrixRotateX(c.roll), MatrixRotateZ(c.pitch));
  if (c.d==0) {   // лоурайдер: колёса стоят на земле, кузов поднимает гидравлика
    Draw(D[0].file, Place(p,c.yaw), WHITE, 2);
    float f=(c.h[0]+c.h[1])/2, r=(c.h[2]+c.h[3])/2, l=(c.h[0]+c.h[2])/2, rt=(c.h[1]+c.h[3])/2;
    Matrix t=MatrixMultiply(MatrixRotateX(atan2f(l-rt,1.7f)), MatrixRotateZ(atan2f(f-r,2.6f)));
    t=MatrixMultiply(t, MatrixTranslate(0,(f+r)/2,0));
    Draw(D[0].file, Place(p,c.yaw,1,t), {200,70,255,255}, 1);
  } else Draw(D[c.d].file, Place(p,c.yaw,1,tilt));
}

const char *VS="#version 100\nattribute vec3 vertexPosition; attribute vec4 vertexColor; uniform mat4 mvp, matModel; varying vec3 wp; varying vec4 col;"
 "void main(){wp=vec3(matModel*vec4(vertexPosition,1.0)); col=vertexColor; gl_Position=mvp*vec4(vertexPosition,1.0);}";
const char *FS="#version 100\n#extension GL_OES_standard_derivatives : enable\nprecision highp float; varying vec3 wp; varying vec4 col; uniform vec4 colDiffuse; uniform vec3 eye; uniform float fog;"
 "void main(){vec3 n=normalize(cross(dFdx(wp),dFdy(wp))); float s=max(dot(n,normalize(vec3(-.3,.45,.85))),0.0);"
 "vec3 c=col.rgb*colDiffuse.rgb*(vec3(.50,.40,.65)+vec3(.85,.52,.38)*s);"
 "float f=clamp((length(wp-eye)-150.0)/2600.0,0.0,.9)*fog; gl_FragColor=vec4(mix(c,vec3(.95,.45,.55),f),1.0);}";

int main() {
  SetConfigFlags(FLAG_VSYNC_HINT);
  InitWindow(0,0,"Neon Coast"); SetExitKey(0); SetTargetFPS(60); rlSetClipPlanes(2,9000); rlDisableBackfaceCulling();
  vector<int> cp; for (int i=32;i<127;i++) cp.push_back(i); for (int i=0x400;i<0x460;i++) cp.push_back(i); cp.push_back(0xAB); cp.push_back(0xBB);
  font=LoadFontEx("font.ttf",48,cp.data(),cp.size()); SetTextureFilter(font.texture,TEXTURE_FILTER_BILINEAR);
  Shader sh=LoadShaderFromMemory(VS,FS); sh.locs[SHADER_LOC_MATRIX_MODEL]=GetShaderLocation(sh,"matModel");
  int eyeL=GetShaderLocation(sh,"eye"), fogL=GetShaderLocation(sh,"fog");
  mat=LoadMaterialDefault(); mat.shader=sh;

  auto load=[&](const std::string &n){ models[n]=LoadModel((std::string(ASSETS)+n+".glb").c_str());
    lift[n]=models[n].meshCount? -GetModelBoundingBox(models[n]).min.z : 0; };
  for (auto &d:D) load(d.file);
  const char *npc[]={"npc_civilian_man","npc_civilian_woman","npc_tourist","npc_biker","npc_worker","npc_driver","npc_shopkeeper","police_patrol_officer"};
  for (auto n:npc) load(n);
  load("map"); load("NITRO_PARTICLES_FX");
  Model &world=models["map"];
  if (!world.meshCount) { TraceLog(LOG_ERROR,"Нет файла assets/map.glb"); return 1; }
  Mesh &t=world.meshes[0];
  for (int i=0;i<t.vertexCount;i++) { float *v=t.vertices+i*3;
    int x=Clamp(roundf((v[0]+3150)/35),0,180), y=Clamp(roundf((v[1]+3150)/35),0,180); G[y][x]=v[2]; }
  hidden.assign(world.meshCount,false);
  for (int i=1;i<world.meshCount;i++) { BoundingBox b=GetMeshBoundingBox(world.meshes[i]);
    float w=b.max.x-b.min.x, d=b.max.y-b.min.y, h=b.max.z-b.min.z;
    if (h>6 && w<200 && d<200) {
      BoundingBox s={{b.min.x,b.min.z,-b.max.y},{b.max.x,b.max.z,-b.min.y}};
      if (s.max.x>-1665 && s.min.x<-1520 && s.max.z>-140 && s.min.z<-30) hidden[i]=true; else solid.push_back(s); }
    if (i>=6 && i<=9) { vector<Vector3> r; Mesh &m=world.meshes[i];   // шоссе: меши 6..9
      for (int k=0;k+1<m.vertexCount;k+=2) { float x=(m.vertices[k*3]+m.vertices[k*3+3])/2, z=-(m.vertices[k*3+1]+m.vertices[k*3+4])/2;
        r.push_back({x,Ground(x,z),z}); }
      roads.push_back(r); }
  }
  auto drawWorld=[&](){ mat.maps[MATERIAL_MAP_DIFFUSE].color=WHITE; Matrix m=MatrixRotateX(-PI/2);
    for (int i=0;i<world.meshCount;i++) if (!hidden[i]) DrawMesh(world.meshes[i],mat,m); };

  // карта: один раз снимаем мир сверху
  RenderTexture2D rt=LoadRenderTexture(1024,1024); Camera3D top={{0,3000,0},{0,0,0},{0,0,-1},6400,CAMERA_ORTHOGRAPHIC};
  float fog=0; SetShaderValue(sh,fogL,&fog,SHADER_UNIFORM_FLOAT);
  BeginTextureMode(rt); ClearBackground(DARKBLUE); BeginMode3D(top); drawWorld(); EndMode3D(); EndTextureMode();
  Image img=LoadImageFromTexture(rt.texture); ImageFlipVertical(&img); Texture2D mapTex=LoadTextureFromImage(img); UnloadImage(img);
  fog=1; SetShaderValue(sh,fogL,&fog,SHADER_UNIFORM_FLOAT);

  vector<Veh> cars; vector<Ped> peds; vector<Item> items; vector<Vector3> palms;
  Vector3 pos, target, way={0,0,0}; float yaw=0, camY=PI/2, camP=.25f, hp=100, vy=0, cool=0, dead=0, shot=0, bust=0, clockT=18.5f;
  int money=2000, stars=0, ammo=200, in=-1, state=0, sel=0; bool bigMap=false, hasWay=false, dance=false, quit=false;
  const char *deadText="";
  auto snap=[&](Vector3 p){ p.y=Ground(p.x,p.z); return p; };
  auto newTarget=[&](){ auto &r=roads[GetRandomValue(0,roads.size()-1)]; target=r[GetRandomValue(0,r.size()-1)]; };
  auto reset=[&](){ cars.clear(); peds.clear(); items.clear(); palms.clear();
    for (int i=0;i<ND;i++) { Veh c; c.d=i; c.p=snap({START.x-30+(i%7)*12.f,0,START.z+12+(i/7)*16.f}); c.yaw=PI/2; cars.push_back(c); }
    for (int r=0;r<(int)roads.size();r++) { auto &R=roads[r];
      for (int k=0;k<3;k++) { Veh c; c.d=1+GetRandomValue(0,6); c.ai=1; c.road=r; c.wp=(k*R.size())/3; c.p=R[c.wp]; cars.push_back(c); }
      for (int k=6;k<(int)R.size();k+=7) items.push_back({R[k],k%3}); }
    for (int i=0;i<6;i++) items.push_back({snap({START.x+40+i*25.f,0,START.z}),i%3});
    for (int i=0;i<60;i++) peds.push_back({snap({START.x+Rnd(-200,200),0,START.z+Rnd(-200,200)}),Rnd(0,6.28f),GetRandomValue(0,6)});
    for (int i=-20;i<=20;i++) for (int s=-1;s<=1;s+=2) palms.push_back(snap({START.x+i*18.f,0,START.z+s*9.f}));
    pos=snap(START); hp=100; money=2000; stars=0; ammo=200; in=-1; newTarget(); };
  reset();
  auto crime=[&](int n){ stars=std::min(5,stars+n); cool=0; };
  auto wasted=[&](const char *s){ dead=4; deadText=s; };

  while (!WindowShouldClose() && !quit) {
    float dt=fminf(GetFrameTime(),.05f); K=GetScreenHeight()/720.f; SetMouseScale(1/K,1/K); int W=GetScreenWidth(), H=GetScreenHeight();
    { bool g=state==1 && !bigMap && dead<=0; Veh *v=in>=0?&cars[in]:nullptr;
      vis[0]=g; vis[1]=g&&!v; vis[2]=g&&v; vis[3]=g&&v&&v->d==0; vis[4]=g&&v&&Dist(v->p,GARAGE)<9; vis[5]=state==1&&dead<=0; Touch(); }
    if (state==1 && Pressed(KEY_ESCAPE)) { if (bigMap) bigMap=false; else { state=0; EnableCursor(); } }
    bool play = state==1 && !bigMap && dead<=0;
    if (state==1 && Pressed(KEY_M) && dead<=0) { bigMap=!bigMap; if (bigMap) EnableCursor(); else DisableCursor(); }
    Veh *me = in>=0? &cars[in] : nullptr;
    Vector3 here = me? me->p : pos;

    if (play) {
      Vector2 md=Look; camY-=md.x*.003f; camP=Clamp(camP+md.y*.003f,-.3f,1.2f);
      clockT=fmodf(clockT+dt/60,24);
      float fw=fabsf(JY)>.2f?-JY:0, st=fabsf(JX)>.2f?-JX:0;
      if (Pressed(KEY_F)) {
        if (me) { if (me->p.y-Ground(me->p.x,me->p.z)<3 && fabsf(me->v)<12) { pos=snap(Vector3Add(me->p,Vector3Scale(Fwd(me->yaw-PI/2),2.5f))); in=-1; me->v=0; } }
        else for (int i=0;i<(int)cars.size();i++) if (Dist(cars[i].p,pos)<4.5f) {
          in=i; if (cars[i].ai==2 || cars[i].d>=PATROL) crime(2); else if (cars[i].ai==1) crime(1); cars[i].ai=0; break; }
        me = in>=0? &cars[in] : nullptr;
      }
      if (me) {
        const Def &d=D[me->d]; float ground=Ground(me->p.x,me->p.z);
        bool boost=Down(KEY_LEFT_SHIFT) && me->nitro>0;
        float top=d.speed*(boost?1.5f:1), acc=d.accel*(boost?2:1);
        if (boost) me->nitro=fmaxf(0,me->nitro-20*dt);
        me->v+=fw*acc*dt; if (fw==0) me->v*=1-.6f*dt;
        me->v=Clamp(me->v,-d.speed*.35f,fmaxf(top,me->v-30*dt));
        bool air=me->p.y>ground+1;
        if (d.type==HELI) { me->yaw+=st*1.8f*dt; me->p.y+=(Down(KEY_SPACE)-Down(KEY_LEFT_CONTROL))*16*dt; me->pitch=-me->v/d.speed*.25f; }
        else if (d.type==PLANE) { me->yaw+=st*(air?1.f:.7f)*dt; me->roll=Lerp(me->roll,air?-st*.6f:0,3*dt);
          float up=Down(KEY_SPACE)-Down(KEY_LEFT_CONTROL);
          if (me->v>30) me->p.y+=up*25*dt; else if (air) me->p.y-=15*dt;
          me->pitch=air||me->v>30? up*.3f : 0; }
        else { if (Down(KEY_SPACE)) me->v*=1-2.5f*dt;
          me->yaw+=st*Clamp(me->v/10,-1,1)*(Down(KEY_SPACE)?2.6f:1.6f)*dt; }
        Vector3 n=Vector3Add(me->p,Vector3Scale(Fwd(me->yaw),me->v*dt));
        ground=Ground(n.x,n.z);
        if (Blocked(n,1.5f) || (ground<-8 && n.y<-6)) { if (fabsf(me->v)>25) hp-=fabsf(me->v)*.3f; me->v*=-.3f; }
        else { me->p.x=n.x; me->p.z=n.z; }
        ground=Ground(me->p.x,me->p.z);
        if (d.type==CAR||d.type==BIKE) me->p.y=ground; else me->p.y=Clamp(me->p.y,ground,900);
        if (me->d==0) {   // гидравлика
          if (Pressed(KEY_T)) dance=!dance;
          bool k1=Down(KEY_ONE), k2=Down(KEY_TWO), k3=Down(KEY_THREE), k4=Down(KEY_FOUR), k5=Down(KEY_FIVE);
          bool on[4]={k1||k3||k5, k1||k4||k5, k2||k3||k5, k2||k4||k5};
          for (int i=0;i<4;i++) {
            float goal=on[i]?.55f:0; if (dance) goal=sinf(GetTime()*8+(i==1?PI/2:i==3?PI:i==2?PI*1.5f:0))>0?.5f:0;
            if (Pressed(KEY_H)) me->hv[i]=5;
            me->hv[i]+=((goal-me->h[i])*160-me->hv[i]*7)*dt; me->h[i]=Clamp(me->h[i]+me->hv[i]*dt,-.12f,.9f);
          }
        }
        for (auto &p:peds) if (!p.dead && fabsf(me->v)>6 && Vector3Distance(p.p,me->p)<2.2f) { p.dead=true; money+=20; crime(1); }
        pos=me->p; vy=0;
        if (Dist(me->p,GARAGE)<9) {
          if (Pressed(KEY_G) && money>=500) { money-=500; me->nitro=100; }
          if (Pressed(KEY_R) && money>=200) { money-=200; hp=100; }
        }
      } else {
        Vector3 mv=Vector3Add(Vector3Scale(Fwd(camY),fw), Vector3Scale(Fwd(camY+PI/2),st));
        if (Vector3Length(mv)>0) { mv=Vector3Normalize(mv); yaw=atan2f(-mv.z,mv.x);
          Vector3 n=Vector3Add(pos,Vector3Scale(mv,(Down(KEY_LEFT_SHIFT)?11:5)*dt));
          if (!Blocked(n,.4f) && Ground(n.x,n.z)>-9) { pos.x=n.x; pos.z=n.z; } }
        float g=Ground(pos.x,pos.z);
        if (Pressed(KEY_SPACE) && pos.y<=g+.1f) vy=6;
        vy-=16*dt; pos.y+=vy*dt; if (pos.y<g) { pos.y=g; vy=0; }
        shot-=dt;
        if (Down(KEY_Q) && shot<=0 && ammo>0) { shot=.18f; ammo--;
          Vector3 aim=Fwd(camY);
          for (auto &p:peds) { Vector3 to=Vector3Subtract(p.p,pos); float a=Vector3DotProduct(to,aim);
            if (!p.dead && a>0 && a<90 && Vector3Length(Vector3Subtract(to,Vector3Scale(aim,a)))<1.3f) { p.dead=true; money+=p.cop?0:30; crime(1); break; } }
        }
      }
      here = me? me->p : pos;

      int police=0; float nearest=1e9f; bool hasHeli=false, hasSwat=false, hasTank=false, hasJet=false;
      for (int i=0;i<(int)cars.size();i++) { Veh &c=cars[i]; if (i==in) continue;
        if (c.ai==1) { auto &R=roads[c.road]; Vector3 g=R[c.wp];
          if (Dist(c.p,g)<4) { if (c.wp+c.dir<0 || c.wp+c.dir>=(int)R.size()) c.dir=-c.dir; c.wp+=c.dir; }
          c.yaw=YawTo(c.p,g); c.p=snap(Vector3Add(c.p,Vector3Scale(Fwd(c.yaw),16*dt))); }
        if (c.ai==2) { police++; float dd=Dist(c.p,here); nearest=fminf(nearest,dd); Type ty=D[c.d].type;
          hasHeli|=c.d==PHELI; hasSwat|=c.d==SWAT; hasTank|=c.d==TANK; hasJet|=c.d==PJET;
          c.yaw+=Clamp(Wrap(YawTo(c.p,here)-c.yaw),-2*dt,2*dt);
          float sp=ty==PLANE?70: dd<(ty==HELI?20:7)?0: D[c.d].speed*.45f+stars*2;
          Vector3 n=Vector3Add(c.p,Vector3Scale(Fwd(c.yaw),sp*dt));
          if (ty==CAR) { if (!Blocked(n,1.2f)) c.p=snap(n); else c.yaw+=2.5f*dt; }
          else { c.p=n; c.p.y=Lerp(c.p.y,here.y+(ty==HELI?18:50),dt); }
          if (dd<30) hp-=(c.d==TANK?8:2)*dt;
          if (!c.officer && ty==CAR && dd<9) { c.officer=true; peds.push_back({c.p,c.yaw,7,true}); }
          if (in<0 && dd<8) bust+=dt;
        }
      }
      for (auto &p:peds) { if (p.dead) continue;
        if (p.cop) { float dd=Dist(p.p,here); p.yaw=YawTo(p.p,here);
          if (dd>8 && stars) p.p=snap(Vector3Add(p.p,Vector3Scale(Fwd(p.yaw),5*dt)));
          if (stars && dd<25) hp-=3*dt; if (in<0 && dd<2.5f) bust+=dt*2; }
        else if (Dist(p.p,here)<300) { Vector3 n=snap(Vector3Add(p.p,Vector3Scale(Fwd(p.yaw),1.4f*dt)));
          if (Blocked(n,.5f) || GetRandomValue(0,300)==0) p.yaw+=Rnd(1,3); else p.p=n; }
      }
      if (stars) {
        if (police<stars+1) { Veh c; c.ai=2; float a=Rnd(0,6.28f); c.p=snap(Vector3Add(here,Vector3Scale(Fwd(a),Rnd(90,150))));
          c.d = stars>=5&&!hasTank? TANK : stars>=4&&!hasJet? PJET : stars>=3&&!hasHeli? PHELI : stars>=3&&!hasSwat? SWAT : PATROL;
          if (!Blocked(c.p,3)) { if (D[c.d].type!=CAR) c.p.y+=40; cars.push_back(c); if (in>=0) me=&cars[in]; } }
        cool = nearest>80? cool+dt : 0;
        if (cool>15) stars=0;
        if (bust>3) wasted("АРЕСТОВАН");
      } else { bust=0; bool removed=false;
        for (int i=cars.size()-1;i>=0;i--) if (cars[i].ai==2 && i!=in) { cars.erase(cars.begin()+i); if (in>i) in--; removed=true; }
        if (removed) peds.erase(std::remove_if(peds.begin(),peds.end(),[](const Ped &p){return p.cop;}),peds.end());
        me = in>=0? &cars[in] : nullptr; }
      for (auto &it:items) { it.wait-=dt;
        if (it.wait>0 || Vector3Distance(it.p,here)>4) continue;
        if (it.kind==0) { if (!me) continue; me->nitro=fminf(100,me->nitro+50); }
        else if (it.kind==1) { money+=250; ammo+=30; } else hp=fminf(100,hp+40);
        it.wait=60; }
      if (Dist(here,target)<12) { money+=750; newTarget(); }
      if (hp<=0) wasted("ТЫ ВЫРУБИЛСЯ");
    }
    if (dead>0 && state==1) { dead-=dt; if (dead<=0) { money=std::max(0,money-500); stars=0; hp=100; bust=0; in=-1; pos=snap(START); } }
    me = in>=0? &cars[in] : nullptr; here = me? me->p : pos;

    // камера
    float dist = me? (D[me->d].type==PLANE?22:10) : 6;
    if (me && fabsf(me->v)>3 && fabsf(Look.x)<.5f) camY+=Wrap(me->yaw-camY)*2*dt;
    if (state==0) { camY+=dt*.08f; dist=30; }
    Vector3 look=Vector3Add(here,{0,1.6f,0});
    Vector3 eye=Vector3Add(look,Vector3Scale(Fwd(camY),-dist*cosf(camP))); eye.y+=dist*sinf(camP);
    eye.y=fmaxf(eye.y,Ground(eye.x,eye.z)+.8f);
    Camera3D cam={eye,look,{0,1,0},65,CAMERA_PERSPECTIVE};
    SetShaderValue(sh,eyeL,&eye,SHADER_UNIFORM_VEC3);

    BeginDrawing();
    ClearBackground(BLACK);   // очищает и буфер глубины
    DrawRectangleGradientV(0,0,W,H*2/3,{45,20,95,255},{255,95,140,255});
    DrawRectangleGradientV(0,H*2/3,W,H/3+1,{255,95,140,255},{255,170,110,255});
    Vector3 sun={-.32f,.1f,.94f};
    if (Vector3DotProduct(Vector3Subtract(look,eye),sun)>0) { Vector2 s=GetWorldToScreen(Vector3Add(eye,Vector3Scale(sun,1000)),cam);
      DrawCircleGradient(s.x,s.y,H*.13f,{255,240,130,255},{255,70,150,255});
      for (int i=0;i<5;i++) DrawRectangle(s.x-H*.14f,s.y+i*H*.022f,H*.28f,2+i*2,{255,110,140,255}); }
    BeginMode3D(cam);
    drawWorld();
    for (auto &p:palms) if (Dist(p,here)<350) { Vector3 tp={p.x+.6f,p.y+7,p.z};
      DrawCylinderEx(p,tp,.3f,.18f,6,{130,80,70,255});
      for (int i=0;i<6;i++) { Vector3 e=Vector3Add(tp,Vector3Scale(Fwd(i*PI/3),3.2f)); e.y-=1; DrawCylinderEx(tp,e,.45f,0,3,{30,160,120,255}); } }
    for (auto &c:cars) if (Dist(c.p,here)<700) { DrawVeh(c);
      if (&c==me && Down(KEY_LEFT_SHIFT) && c.nitro>0) Draw("NITRO_PARTICLES_FX", Place(Vector3Add(c.p,Vector3Add(Vector3Scale(Fwd(c.yaw),-3),{0,.5f,0})),c.yaw)); }
    for (auto &p:peds) if (Dist(p.p,here)<250) Draw(npc[p.model], Place(Vector3Add(p.p,{0,p.dead?.2f:0,0}), p.yaw+PI/2, .72f, p.dead?MatrixRotateX(PI/2):MatrixIdentity()));
    if (!me || D[me->d].type==BIKE || me->d==17) Draw("npc_driver", Place(pos, (me?me->yaw:yaw)+PI/2, .72f), {90,255,230,255});
    float pulse=1+sinf(GetTime()*4)*.15f;
    for (auto &it:items) if (it.wait<=0 && Dist(it.p,here)<300) { Color c=it.kind==0?SKYBLUE:it.kind==1?GREEN:RED;
      DrawCylinder(Vector3Add(it.p,{0,.6f,0}),.5f*pulse,.5f*pulse,1.2f,8,c); DrawCylinderWires(it.p,1,1,2.5f,8,c); }
    DrawCylinderWires(snap(GARAGE),8,8,3,24,MAGENTA);
    DrawCylinder(target,3,3,60,12,Fade(YELLOW,.3f));
    if (shot>.12f && !me) DrawLine3D(Vector3Add(pos,{0,1.3f,0}),Vector3Add(pos,Vector3Add(Vector3Scale(Fwd(camY),60),{0,1.3f,0})),YELLOW);
    EndMode3D();

    W=W/K; H=720; Camera2D ui={{0,0},{0,0},0,K}; BeginMode2D(ui);
    auto uv=[&](Vector3 p){ return Vector2{(p.x+3200)/6.25f,(p.z+3200)/6.25f}; };
    if (state==0) {
      DrawRectangle(0,0,W,H,Fade(BLACK,.35f));
      Text("NEON COAST",60,60,H*.13f,{255,80,180,255}); Text("открытый мир на закате",64,60+H*.14f,30,SKYBLUE);
      const char *it[]={"Продолжить","Новая игра","Выход"};
      for (int i=0;i<3;i++) { Rectangle r={60,H*.4f+i*60,320,50};
        if (CheckCollisionPointRec(GetMousePosition(),r)) sel=i;
        DrawRectangleRounded(r,.3f,6,i==sel?Color{255,60,160,220}:Fade(BLACK,.6f)); Text(it[i],80,r.y+10,30,WHITE);
        if (i==sel && (IsMouseButtonPressed(0) || Pressed(KEY_ENTER))) { if (i==2) quit=true; else { if (i==1) reset(); state=1; DisableCursor(); } } }
      sel=(sel+Pressed(KEY_DOWN)-Pressed(KEY_UP)+3)%3;
      Text("Левый палец — ход и руль, правый — камера. ГАЗ+ — бег и нитро, ПРЫЖ — прыжок, тормоз, взлёт",30,H-50,20,WHITE);
    } else if (bigMap) {
      float s=fminf(W,H)-40; Rectangle r={(W-s)/2,20,s,s};
      DrawTexturePro(mapTex,{0,0,1024,1024},r,{0,0},0,WHITE);
      auto dot=[&](Vector3 p, Color c, float rad){ Vector2 q=uv(p); DrawCircle(r.x+q.x*s/1024,r.y+q.y*s/1024,rad,c); };
      dot(here,WHITE,7); dot(GARAGE,MAGENTA,6); dot(target,YELLOW,6); if (hasWay) dot(way,PURPLE,7);
      Vector2 m=GetMousePosition();
      if (IsMouseButtonPressed(0) && CheckCollisionPointRec(m,r)) { way={(m.x-r.x)/s*6400-3200,0,(m.y-r.y)/s*6400-3200}; hasWay=true; }
      Text("Тап — метка, КАРТА — закрыть",20,H-30,20,WHITE);
    } else {
      Rectangle r={20,55,220,220}; Vector2 q=uv(here); float span=90;
      DrawTexturePro(mapTex,{q.x-span/2,q.y-span/2,span,span},r,{0,0},0,WHITE); DrawRectangleLinesEx(r,3,{255,80,180,255});
      auto dot=[&](Vector3 p, Color c){ Vector2 a=uv(p); float x=Clamp((a.x-q.x)*220/span,-105,105), y=Clamp((a.y-q.y)*220/span,-105,105); DrawCircle(130+x,165+y,5,c); };
      dot(GARAGE,MAGENTA); dot(target,YELLOW); if (hasWay) dot(way,PURPLE);
      for (auto &c:cars) if (c.ai==2) dot(c.p,(int)(GetTime()*4)%2?RED:BLUE);
      Vector3 f=Fwd(me?me->yaw:yaw); DrawCircle(130,165,6,WHITE); DrawLineEx({130,165},{130+f.x*16,165+f.z*16},3,WHITE);
      DrawRectangle(20,285,200,14,Fade(BLACK,.6f)); DrawRectangle(20,285,Clamp(hp,0,100)*2,14,{80,230,120,255});
      DrawRectangle(20,305,200,8,Fade(BLACK,.6f)); if (me) DrawRectangle(20,305,me->nitro*2,8,SKYBLUE);
      Text(TextFormat("$%d",money),W-220,20,34,{120,255,170,255});
      Text(TextFormat("%02d:%02d",(int)clockT,(int)(fmodf(clockT,1)*60)),W-110,60,26,WHITE);
      for (int i=0;i<5;i++) DrawPoly({(float)W-200+i*42,110},4,17,0,i<stars?Color{255,60,160,255}:Fade(BLACK,.45f));
      if (me) Text(TextFormat("%s   %d км/ч",D[me->d].name,(int)(fabsf(me->v)*3.6f)),W/2-150,H-45,28,WHITE);
      else { Text(TextFormat("Патроны: %d",ammo),W-220,135,24,WHITE); DrawCircleLines(W/2,H/2,6,WHITE);
        for (auto &c:cars) if (Dist(c.p,pos)<4.5f) { Text(TextFormat("СЕСТЬ — %s",D[c.d].name),W/2-100,H*.75f,28,YELLOW); break; } }
      if (me && Dist(me->p,GARAGE)<9) Text("ГАРАЖ: нитро $500, лечение $200",W/2-260,90,28,MAGENTA);
      Text(TextFormat("Доставка: %d м",(int)Dist(here,target)),20,20,24,YELLOW);
      if (dead>0) { DrawRectangle(0,0,W,H,Fade(BLACK,.6f)); Text(deadText,W/2-180,H/2-30,60,{255,80,180,255}); }
    }
    for (auto &b:B) if (vis[b.show]) { Vector2 p=At(b); DrawCircleV(p,b.r,Fade(cur[b.key]?Color{255,60,160,255}:BLACK,.45f));
      DrawCircleLines(p.x,p.y,b.r,WHITE); Vector2 m=MeasureTextEx(font,b.t,19,1); Text(b.t,p.x-m.x/2,p.y-10,19,WHITE); }
    if (joyId>=0) { DrawCircleLines(joyO.x,joyO.y,80,WHITE); DrawCircle(joyO.x+JX*80,joyO.y+JY*80,30,Fade(WHITE,.5f)); }
    EndMode2D();
    EndDrawing();
  }
  CloseWindow(); return 0;
}
