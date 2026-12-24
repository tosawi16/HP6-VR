// Potions. The player sits at the table and nothing of him is drawn: bottles float, as they do in the game. The game's own step of a potion
// (25 a second) reads the mouse and the keyboard as axes and a button. Right before it, what the controller does is written there instead.
// The game finds what the pointer is on along a ray; here that is the controller's. A bottle is held as long as the trigger or the grip is,
// and floats above the spot pointed at. Turning the wrist tips it as if it were the controller, shaking the hand shakes it. With nothing in
// the air, trigger or grip held: circles stir, up and down fans the fire. Waving any way clears smoke, held or not. The left stick sends what is in the air away or brings it nearer.
static BYTE *potionStepCall=(BYTE*)0x5B03F1,*potionRayCode=(BYTE*)0x42F8A0;static void *potionStep,*potionRay;
static BYTE* pads=(BYTE*)0x89C7D0;static const BYTE* padNow=(BYTE*)0xCEF53D; // 28h bytes each: +0 away, +4 right: pours; +10h mouse down, +14h mouse right; +24h left button: 80h down, 100h new
static const DWORD* bottleClass=(DWORD*)0x89C2FC;
static const float tableBack=1.05f,tableAbove=.65f;   // the player's eyes from the middle of the cauldron and above its rim
static const float stepTime=.04f;
static bool brewing,brewGrab;static float brewFrom[4],brewAlong[4],brewRoll,brewMoved[3],brewTime,brewAway; // the controller in the world; its way to the right, up and ahead since the last step; how much further than pointed at the stick has sent the thing in the air
static bool takeSeat;                                // a potion begins: the player sits where his head is now (vr.h)
static float brewSkip;                               // for how many seconds the button that skips the potion has been held
static unsigned brewStepAt=0u-1000;static bool brewOver,brewHolds;static float brewThing[3],brewRim;    // of the last step: is the pointer on a thing, and where that is
static float& at(BYTE* g,int offset){return *(float*)(g+offset);}
static void brewSpot(float out[3]){               // what the pointer is on: a thing, or the place at the height of the cauldron's rim
 float t=2.5f,d[3];for(int i=0;i<3;i++)d[i]=brewThing[i]-brewFrom[i];
 if(brewOver&&!brewHolds)t=dot(d,brewAlong);else if(brewAlong[1]<-.05f)t=min(t,(brewRim-brewFrom[1])/brewAlong[1]);
 t=max(t,.1f);for(int i=0;i<3;i++)out[i]=brewFrom[i]+brewAlong[i]*t;
 const float n=hypotf(brewAlong[0],brewAlong[2]);if(brewHolds&&n>.1f)for(int i=0;i<3;i+=2)out[i]+=brewAlong[i]/n*max(brewAway,.15f-n*t); // not behind the hand
}
// The game tips a bottle by 15 % of what is missing in each step, half a second behind the hand. It works out how far it is tipped from the
// bottle's up axis (+20h), right before it goes on from there; so that one number is moved ahead. The pictures get the bottle from the physics,
// not from here. +B64h: the side it shall tip to, known a step after it was asked for; +B78h: the side it does, which may only change while
// the bottle stands, or it would swing around. want: radians to the right. Gives back how far to ask for.
static float tipBottle(BYTE* bottle,float want,const float* view){
 static BYTE* last;static float asked;if(bottle!=last)asked=0;last=bottle;
 float now=acosf(max(-1.f,min(1.f,at(bottle,0x24)))),side=-dot((float*)(bottle+0x20),view);
 if(want&&(want*asked<=0||(now>.1f&&side*want<0))){asked=want;at(bottle,0x24)=cosf(now*.6f);return copysignf(.15f,want);}
 asked=want;if(want&&now<.1f)at(bottle,0xB78)=at(bottle,0xB64);
 at(bottle,0x24)=cosf(now+.4f*(fabsf(want)-now));return want;
}
// Skips the potion. Behind the last step of a recipe (+614h: how many there are) stands one of kind 7, "done". The game ends the potion there, and calls it brewed if
// there is no smoke and time is left (+A4Ch, seconds). Practice (+AA0h bit 0) and what has no such step, as the endless recipe may, run out of time instead.
static void skipPotion(BYTE* g){
 const DWORD done=*(DWORD*)(g+0x614);at(g,0xA38)=at(g,0xA3C)=10;brewSkip=-1e9f; // the button has to be let go before it skips again
 if(!(g[0xAA0]&1)&&done<40&&*(DWORD*)(g+0x618+done*0x14)==7){*(DWORD*)(g+0x604)=*(DWORD*)(g+0x608)=done;at(g,0xA4C)=max(1.f,at(g,0xA4C));}else at(g,0xA4C)=0;
}
// Offsets in the minigame: +44h rim of the cauldron, +5FCh seconds since it began, +608h step of the recipe and +618h what each asks for (14h
// bytes each, 3: stir), +8B0h stirring (1, 2: which way round), +8C0h and +9C0h the stick's direction in the last step and the mouse's
// smoothed one, +960h thing under the pointer, +98Ch shaking when above .65, +990h what pours, smoothed, +A18h thing in the air,
// +A24h something is taken, +A38h 10: no smoke.
static void __stdcall brewStep(BYTE* g){
 static BYTE* game;static float begun,last[2],shaken[3],turned,place[3];static bool grabbed;static BYTE* before;
 const float* view=(float*)(*cameraManager+0x510); // the game's camera: left, up, ahead, place
 if(g!=game||(at(g,0x5FC)<begun&&frameNo-brewStepAt>30)){ // a new potion, not just smoke, which sets the seconds back, too: later on that camera follows the bottle
  float n=hypotf(view[8],view[10]);if(n<.1f)return;
  tableAhead[0]=view[8]/n;tableAhead[2]=view[10]/n;for(int i=0;i<3;i++)tableEye[i]=at(g,0x40+i*4)-tableAhead[i]*tableBack;tableEye[1]+=tableAbove;takeSeat=true;
  note("frame %u: potion, seen from %.2f %.2f %.2f along %.2f %.2f",frameNo,tableEye[0],tableEye[1],tableEye[2],tableAhead[0],tableAhead[2]);
 }
 // The second part of a potion (+B60h bit 0: Boil Cure after the talk with Hermione) goes on with the time left of the first, 7 seconds or more. The game notes that down
 // only when it breaks the first part off itself, so after a skip there was none, and every try was lost at once. Then it gets its recipe's own time (+5C8h, +134h: 25 s).
 if(g[0xB60]&1&&frameNo-brewStepAt>30&&at(g,0xA4C)<1)if(BYTE* recipe=*(BYTE**)(g+0x5C8))at(g,0xA4C)=at(recipe,0x134);
 game=g;begun=at(g,0x5FC);brewStepAt=frameNo;brewRim=at(g,0x44);
 if(brewSkip>=1)skipPotion(g);
 brewHolds=g[0xA24]!=0;BYTE *thing=*(BYTE**)(g+0x960),*held=brewHolds?*(BYTE**)(g+0xA18):nullptr;brewOver=thing!=nullptr;if(thing)memcpy(brewThing,thing+0x40,12);
 if(!brewHolds)brewAway=0;if(!brewing){grabbed=false;before=nullptr;return;}
 float* pad=(float*)(pads+*padNow*0x28);DWORD& button=((DWORD*)pad)[9];
 button&=~0x180;if(brewHolds?!brewGrab:brewGrab&&!grabbed)button|=0x180;grabbed=brewGrab;
 float v[3],speed;for(int i=0;i<3;i++){v[i]=brewTime?brewMoved[i]/brewTime:0;brewMoved[i]=0;}brewTime=0;speed=sqrtf(dot(v,v));
 pad[4]=pad[5]=0;bool smoke=fabsf(10-at(g,0xA38))>.001f; // in smoke the game leaves the bottle where it is and waits for the waving
 float way[3];bool swung=false;if(speed>(smoke?.3f:.5f)){for(int i=0;i<3;i++)way[i]=v[i]/speed;swung=dot(way,shaken)<-.3f;memcpy(shaken,way,12);}
 if(held&&!smoke){
  // The game pushes it with 10 times what comes in here and brakes with 6 times its speed; this much gets it there in a quarter of a second without overshooting.
  float to[3],push[3]={};brewSpot(to);
  for(int i=0;i<3;i+=2){float now=at(held,0x40+i*4),fast=held==before?(now-place[i])/stepTime:0;place[i]=now;push[i]=8.1f*(to[i]-now)-1.2f*fast;}
  float n=max(1.f,hypotf(push[0],push[2])),flat=view[8]*view[8]+view[10]*view[10];
  pad[5]=-.1f*dot(push,view)/n;pad[4]=-.1f*dot(push,view+8)/n/max(flat,.2f);
  // Up to 10 degrees the hand counts as straight. A bottle runs from 67 degrees on, by 7 (of the 15 to 60 a step wants) a second at 78 and 19 at 104: there, with the hand
  // at 68, it goes on by less than the hand, to be poured drop by drop.
  const float turned=max(0.f,fabsf(brewRoll)-.17f),roll=copysignf(min(1.15f*turned,.7f*turned+.458f),brewRoll);
  if(*(DWORD*)(held+0x50)==*bottleClass){pad[0]=at(g,0x998)=0;at(g,0x990)=pad[1]=tipBottle(held,roll,view)/3.14159f;}
  if(swung)at(g,0x98C)+=.5f;
 }else if(smoke){
  // The game counts every turn of the mouse from left to right and back that is level to within 32 degrees, and wants 16 (.25 each at +A3Ch, from 4 on
  // the smoke goes by itself). An arm swings in arcs, and most of its turns were lost. So it gets a level turn for each of the hand's, and that counts twice.
  static float side=1;if(swung){side=-side;at(g,0xA3C)+=.25f;}pad[5]=speed>.3f?side:0;
 }else{
  float x=v[0],y=v[1]+v[2],n=hypotf(x,y);bool stir=*(DWORD*)(g+0x618+*(DWORD*)(g+0x608)*0x14)==3;
  if(stir){
   // The game wants the mouse's direction to jump by 45 degrees in one step before it believes in stirring, so the first turn is given to it as one jump.
   // Without movement it ends the stirring at once, too early means smoke; a hand may slow down for a fifth of a second.
   static int still;bool on=brewGrab&&n>.15f;if(on){x/=n;y/=n;still=0;}else if(brewGrab&&*(DWORD*)(g+0x8B0)&&++still<6){x=last[0];y=last[1];}else x=y=0;
   turned=on&&(last[0]||last[1])?turned+atan2f(last[0]*y-last[1]*x,last[0]*x+last[1]*y):0;last[0]=x;last[1]=y;
   at(g,0x9C0)=x/.6f;at(g,0x9C8)=-y/.6f;
   if(!*(DWORD*)(g+0x8B0)&&fabsf(turned)>.8f){float a=turned<0?.9f:-.9f,c=cosf(a),s=sinf(a);at(g,0x8C0)=x*c-y*s;at(g,0x8C8)=-(x*s+y*c);}
  }else if(brewGrab){pad[5]=max(-1.f,min(1.f,x*.8f));pad[4]=max(-1.f,min(1.f,-y*.8f));}
 }
 before=held;
}
static __declspec(naked) void brewFirst(){__asm{ // eax: the minigame
 push eax
 push eax
 call brewStep
 pop eax
 jmp potionStep
}}
static __declspec(naked) void brewRay(){__asm{   // eax: gets the place, on the stack: the direction
 cmp brewing,0
 je game
 mov edx,[esp+4]
 movups xmm0,xmmword ptr brewFrom
 movups xmmword ptr [eax],xmm0
 movups xmm0,xmmword ptr brewAlong
 movups xmmword ptr [edx],xmm0
 ret 4
game:
 jmp potionRay
}}
// For every picture: where the controller is at the table, and how far a point 30 cm in front of it went, so the wrist counts as well.
static void brewHand(const Pose& right,bool grab,float stick,float seconds){
 static Pose before;Pose h=times(inverse(centre),right),tip=h;for(int i=0;i<3;i++)tip.m[i][3]-=h.m[i][2]*.3f;
 auto world=[&](float x,float y,float z,float* o){o[0]=-tableAhead[2]*x-tableAhead[0]*z;o[1]=y;o[2]=tableAhead[0]*x-tableAhead[2]*z;};
 world(h.m[0][3],h.m[1][3],h.m[2][3],brewFrom);for(int i=0;i<3;i++)brewFrom[i]+=tableEye[i];brewFrom[3]=1;
 world(-h.m[0][2],-h.m[1][2],-h.m[2][2],brewAlong);brewRoll=atan2f(-h.m[1][0],h.m[1][1]);brewGrab=grab;if(brewHolds&&fabsf(stick)>.2f)brewAway=max(-1.2f,min(1.2f,brewAway+1.85f*stick*seconds));
 if(brewing){for(int i=0;i<3;i++)brewMoved[i]+=(tip.m[i][3]-before.m[i][3])*(i==2?-1:1);brewTime+=seconds;}
 before=tip;brewing=true;
}
