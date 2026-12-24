// Stereo. The game queues everything it draws and works the queue off with one call at the end of the frame. That call is made
// once per eye, so the game itself runs once and its screen effects are made for each eye. The matrix of a draw goes to the
// graphics card in c0-c3 during that call; there the game's camera is replaced by the eye.
struct Pose{float m[3][4];}; // as OpenVR gives it: columns right, up, back, position; metres
static const Pose straightAhead={{{1,0,0,0},{0,1,0,0},{0,0,1,0}}};
#ifdef HP6VR_TEST
static void traceEye();static bool listNear();static DWORD* itemNow;static float bonesNow[208][4];static UINT bonesCount; // for trace.h
#endif
static bool stereoOn;           // false: draw once, as the game does
static Pose eyePose[2];         // left, right; zero is the point the player stands at when the game's camera is there
static float eyeTanX,eyeTanY,eyeRise; // half the width and height the eye's picture shows, at 1 m, and how far its middle lies above straight ahead; 0: as wide as the game's camera

static BYTE *drawQueueCall=(BYTE*)0x648652,*drawItemCalls[2]={(BYTE*)0x64780C,(BYTE*)0x64794A}; // the queue draws each of its items with one of these two
static BYTE* frustumCalls[2]={(BYTE*)0x5F5A89,(BYTE*)0x6268CA};
static BYTE* queueMarks=(BYTE*)0xB14F30;static const size_t queueMarksSize=0xB170D0-0xB14F30; // one byte per material, cleared while drawing
static BYTE* views=(BYTE*)0xEA23D0;            // 8 views of 0xA0 bytes; +34h holds "clear me first", taken back once done
static void** lastMatrix=(void**)0xC76688;     // the game does not send the same matrix twice in a row
static float *projections=(float*)0xF82530,*cameras=(float*)0xF82970; // 16 floats per view each, view 0 is the scene
static volatile DWORD* currentView=(DWORD*)0xCF1914;
static IDirect3DDevice9** gameDevice=(IDirect3DDevice9**)0xCF1944;
static IDirect3DTexture9** sceneTexture=(IDirect3DTexture9**)0xCF1958; // finished picture, copied to the back buffer afterwards
static void(__cdecl* drawQueue)();static void(__cdecl* drawItem)(void**,void*,DWORD,DWORD,void*);static void(__stdcall* origFrustum)(BYTE*);
static IDirect3DTexture9* eyeTexture[2];
static int eyeNow=-1;           // the eye being drawn, -1: none
static float toEye[4][3];       // from the game's camera to the eye being drawn: three axes and the origin

// The eye's axes and place in the game's axes: x right, y up, z forward (OpenVR's z points back).
struct EyeAxes{float right[3],up[3],forward[3],at[3];};
static EyeAxes axesOf(const Pose& p){
 EyeAxes e;for(int i=0;i<3;i++){float s=i==2?-1.f:1.f;e.right[i]=s*p.m[i][0];e.up[i]=s*p.m[i][1];e.forward[i]=-s*p.m[i][2];e.at[i]=s*p.m[i][3];}
 return e;
}
static float dot(const float* a,const float* b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
// The horizon stays level whatever the game's camera does: only its place and the direction it is turned to count.
// right is the camera's right axis in the world. Gives the level right and forward axes. The world is right-handed (y up), the
// camera left-handed (z forward).
static void levelAxes(const float right[3],float r[3],float f[3]){
 static float x=1,z=0;float n=hypotf(right[0],right[2]);if(n>.1f){x=right[0]/n;z=right[2]/n;}
 r[0]=x;r[1]=0;r[2]=z;f[0]=z;f[1]=0;f[2]=-x;
}
// First person: the eyes are where Harry's are, and they look where the player turned. The game's camera only follows behind
// (useHands leads it), so neither its swing nor its lag is seen. Harry's feet are at harryFeet, 25 times a second. The game draws
// him from two such steps and a third one in between, made for every frame; that one is used, or the view would jerk.
static bool firstPerson;static const float* harryFeet=(float*)0xFCD550;static BYTE** harry=(BYTE**)0xD35CE8; // harry: whom the player moves, in the story and in a duel; +10h: his axes and place; null when he is gone
static const float bodyMiddle=.84f,eyeHeight=1.6f; // above his feet
static float lift;                 // the player's eyes above Harry's, from the VR options (vr.h)
static float seat[3],nowEyes[3],nowAhead[3],nowLook[3]; // Harry's eyes; the way the player's seat is turned and the way the game's camera is, both level; what that camera looks along
// Near a camera that stands still harryFeet is not where he is: in the Incendio lesson it is 1.5 m above him and 1 m aside.
static bool fixedCamera;           // it stands beside him and does not follow (lessons): the player looks where Harry does then, at first only: he turns to his subject, and following him loses the game's sign
static BYTE* liveHarry();
static const float* feet(){BYTE* h=fixedCamera?liveHarry():nullptr;return h?(float*)(h+0x40):harryFeet;}
static float way[16];              // through the last door that leads elsewhere (goThrough)
static void harryPlace(float at[3]){ // the middle of his body
 const float* stands=feet();
 __try{
  BYTE* p=*harry;
  if(p&&(p=*(BYTE**)(p+0x100))&&(p=*(BYTE**)(p+4))&&(p=*(BYTE**)(p+0x28))){
   const float* f=(float*)(p+0xB0);for(int go=0;go<2;go++){ // in the picture in which he goes through such a door this place is still on the other side at first
    for(int i=0;i<3;i++)at[i]=go?f[0]*way[i]+f[1]*way[4+i]+f[2]*way[8+i]+way[12+i]:f[i];
    if(hypotf(at[0]-stands[0],at[2]-stands[2])<1&&fabsf(at[1]-stands[1]-bodyMiddle)<.6f)return;
   }
  }
 }__except(EXCEPTION_EXECUTE_HANDLER){}
 for(int i=0;i<3;i++)at[i]=stands[i]+(i==1?bodyMiddle:0);
 static bool said;if(!said)note("frame %u: Harry's smooth place not found, steps are used",frameNo);said=true;
}
// How high the eyes are goes by the ground: the middle of the body that is drawn bobs 3 cm up and down with every step, and sways a little while he stands.
// The feet rise by 7 cm with every stair, so the eyes follow them on a spring that does not swing, an eighth of a second behind.
static void follow(float& now,float& speed,float to,float seconds){
 const float stiff=15,e=expf(-stiff*seconds),off=now-to,push=(speed+stiff*off)*seconds;
 if(fabsf(off)>.5f){now=to;speed=0;}else{now=to+(off+push)*e;speed=(speed-stiff*push)*e;} // further is a jump to another place
}
static float since(LONGLONG& last){LARGE_INTEGER t,f;QueryPerformanceCounter(&t);QueryPerformanceFrequency(&f);const float s=(float)(t.QuadPart-last)/f.QuadPart;last=t.QuadPart;return s;} // seconds
static float pictureTime(){static LONGLONG last;const float s=since(last);return s<.1f?s:.1f;} // since the last picture: the game often draws fewer than the headset shows. Once per picture.
static float ground;
static float groundHeight(){
 static float speed;static unsigned at;static LONGLONG last;const float to=feet()[1];
 if(at!=frameNo||fabsf(ground-to)>.5f){follow(ground,speed,to,since(last));at=frameNo;}
 return ground;
}
// The castle is no one place: some of its doors lead somewhere far off in the level that is turned another way (five in the Grand Staircase, by 15 to 145
// degrees). In the doorway the game moves Harry there and turns him and its camera, by this function (eax: camera manager, on the stack: a matrix, its last row
// the way). The player goes with them, or the corridor behind the door would stand turned around him.
static BYTE* throughCalls[2]={(BYTE*)0x445F93,(BYTE*)0x4C49DC};static void* moveCamera; // a door; Harry put somewhere by the story
static void __stdcall goThrough(const float* m){
 const float x=seat[0]*m[0]+seat[2]*m[8],z=seat[0]*m[2]+seat[2]*m[10],n=hypotf(x,z);if(n>.1f){seat[0]=x/n;seat[2]=z/n;}ground+=m[13];memcpy(way,m,64);
}
static __declspec(naked) void throughDoor(){__asm{
 pushad
 push dword ptr [esp+36]
 call goThrough
 popad
 jmp moveCamera
}}
static const DWORD bodyOffset=0x2210,facingOffset=0x30;
static BYTE** kinds=(BYTE**)0xD254C0; // of things, by the number at +50h: +10h a list of what they are made of and where, +1Ch the body's place in it
static BYTE* liveHarry(){ // or null: nobody there, or his body is somewhere else than Harry's, and using it there would crash the game
 __try{
  BYTE *h=*harry,*kind;const DWORD n=h?*(DWORD*)(h+0x50):~0u;
  return n<0x800&&(kind=kinds[n])&&kind[0x1C]!=0xFF&&(*(DWORD**)(kind+0x10))[kind[0x1C]*2]==bodyOffset?h:nullptr;
 }__except(EXCEPTION_EXECUTE_HANDLER){return nullptr;}
}
// From the game camera's right and forward axes and its place: the level axes the player sees along, and how far the view is from the camera, along them.
// After a talk or a loading screen the player looks where the game's camera does: a lesson points it at its subject and keeps it there.
// That camera still has its old direction in the first pictures and cuts to the new one a step (40 ms) later.
static const int settling=20;static int newView=settling; // pictures for which the view goes with that camera; a pause starts none (onScreen)
// Potions: the player keeps his place at the table, while the game's camera moves along with a bottle (potions.h; tableAhead is zero until it is known).
static bool potions;static float tableEye[3],tableAhead[3];
static void viewFrame(const float right[3],const float look[3],const float place[3],float r[3],float f[3],float shift[3]){
 levelAxes(right,r,f);memcpy(nowAhead,f,12);memcpy(nowLook,look,12);shift[0]=shift[1]=shift[2]=0;
 bool table=potions&&(tableAhead[0]||tableAhead[2]);if(!firstPerson&&!table)return;
 float s[3],eye[3];if(table)memcpy(eye,tableEye,12);else{harryPlace(eye);eye[1]=groundHeight()+eyeHeight+lift;}
 memcpy(nowEyes,eye,12);if(table)memcpy(seat,tableAhead,12);else if(newView){memcpy(seat,f,12);if(BYTE* h=fixedCamera?liveHarry():nullptr)seat[0]=*(float*)(h+facingOffset),seat[2]=*(float*)(h+facingOffset+8);}
 memcpy(f,seat,12);r[0]=-f[2];r[1]=0;r[2]=f[0];
 for(int i=0;i<3;i++)s[i]=eye[i]-place[i];
 shift[0]=dot(s,r);shift[1]=s[1];shift[2]=dot(s,f);
}
// Harry walks the way his body faces, and the game turns it bit by bit: right for a camera behind him, an arc through his own eyes.
// So he is turned at once, with the function the game itself uses to set a body's angles (eax: angles, on the stack: the body).
static void* setAngles=(void*)0x563230;
// In a duel he faces his opponent and walks sideways. The game asks for the same two flags before he may dodge.
static bool inDuel(){BYTE* h=liveHarry();return h&&(*(DWORD*)(h+0x1630)&0x480000)==0x480000;}
// Something floats at his wand (Wingardium Leviosa): the spell he casts is 2, its stage 3. The stick moves it then and he stands still.
static bool floating(){BYTE* h=liveHarry();return h&&*(int*)(h+0x20E8)==2&&*(int*)(h+0x20E4)==3;}
static float* bodyPlace(BYTE* thing){ // of anything in the level: x, y, z in the physics and from +4 on its speed in metres a second, or null
 __try{
  const BYTE* kind=thing?kinds[*(DWORD*)(thing+0x50)]:nullptr;if(!kind||kind[0x1C]==0xFF)return nullptr;
  const BYTE* b=thing+(*(DWORD**)(kind+0x10))[kind[0x1C]*2];if(!*(DWORD*)(b+0x2C0)||!*(BYTE**)(b+0x148))return nullptr;
  BYTE* p=*(BYTE**)(*(BYTE**)(b+0x148)+0x4C);return p?(float*)(p+0x10):nullptr;
 }__except(EXCEPTION_EXECUTE_HANDLER){return nullptr;}
}
static float* floatingBody(){return floating()?bodyPlace(*(BYTE**)(liveHarry()+0x2170)):nullptr;}
static bool leading;static float leadTo[2]; // the hand leads it (hands.h), to this x and z; how high it floats is up to the game
static bool heldBySpell(){return *(int*)(liveHarry()+0x3A74)==5;} // only in a duel
// Held by a spell (Levicorpus) he gets free at 1. The game adds .05 for every turn of the mouse, left or right, and takes .3 off in a second: easy for
// a mouse, too fast for an arm. So a turn counts .15 with the trigger held and nothing is lost between them: seven turns. One kind grows a little on its own.
static void shakeFree(bool held){
 static float last;float& free=*(float*)(liveHarry()+0x3AA4);
 if(held&&free>last+.008f)free+=.1f;else if(held&&free>0&&free<last)free=last; // 0: caught again
 last=free;
}
static void turnHarry(float right,float enough=.999f){ // to where the player's seat faces, and this much further to the right; enough: cosine of what may stay
 BYTE* body=liveHarry();if(!body)return;
 const float *faces=(float*)(body+facingOffset),c=cosf(right),s=sinf(right),x=seat[0]*c-seat[2]*s,z=seat[2]*c+seat[0]*s;
 body+=bodyOffset;if(x*faces[0]+z*faces[2]>enough||!*(DWORD*)(body+0x2C0))return;
 float angles[4]={0,atan2f(x,z),0,0};void* f=setAngles;__asm{
  push body
  lea eax,angles
  call f
 }
}
// How fast he goes is up to the game: a second of walking at 1.4 m/s, then a run at 3.6. So both halves of a step of the physics (ODE) are
// its own, walls and stairs included, and then he is put back by the part of the way that is too much.
static BYTE* stepCalls[2]={(BYTE*)0x5A3DDC,(BYTE*)0x5A3E1C};static void* stepWorld;static float walkPart=1; // of the game's speed
// The sounds of his steps come from the running animation, 2.6 a second however slowly he goes. So while he is slowed down they are left out,
// and paceSteps plays them by the way he makes, with longer strides the faster he goes: 1.8 a second at 1.4 m/s, 2.3 at 2.5. The game has no
// sound of Harry walking (his walk_left is empty), but on carpet and wood at Hogwarts one of the others walking, which he gets. Everywhere else
// it is his running one, heard from below the ground the slower he goes: 3 m make it 10 dB softer. The floor is found when a step is about to be
// played, so paceSteps gives them names of their own, and chooseStep turns those into one of the two. The others' floors end in "_npc".
static BYTE* stepSoundCall=(BYTE*)0x5443F1;static void* stepSound;static BYTE* stepper;static char stepGround[64]; // stepper: the part of Harry that plays them
static BYTE* stepFloorCall=(BYTE*)0x57C2A8;static void* stepFloor;static float stepSpeed; // m/s
static void __stdcall chooseStep(BYTE* step){ // +0Ch: hash of the floor, +10h: of the sound, +54h: height it comes from
 DWORD &floor=*(DWORD*)(step+0xC),&sound=*(DWORD*)(step+0x10);
 const bool left=sound==keyHash("pace_left");if(!left&&sound!=keyHash("pace_right"))return;
 if(stepSpeed<2.6f&&(floor==keyHash("footsteps_harry_carpet")||floor==keyHash("footsteps_harry_wood"))){floor=keyHash("_npc",floor);sound=left?keyHash("walk_left"):keyHash("walk_right");}
 else{sound=left?keyHash("run_left"):keyHash("run_right");*(float*)(step+0x54)-=max(0.f,3.2f-stepSpeed)*.7f;}
}
static __declspec(naked) void ownFloor(){__asm{ // esi: the step, on the stack: who plays it
 push dword ptr [esp+4]
 call stepFloor
 push esi
 call chooseStep
 ret 4
}}
static bool __stdcall leaveOut(BYTE* who,const char* ground,const char* how){
 if(walkPart>=1||!*harry||*(BYTE**)(who+4)!=*harry||!ground||!how||(strncmp(how,"run_",4)&&strncmp(how,"walk_",5)))return false;
 stepper=who;strncpy_s(stepGround,ground,_TRUNCATE);return true;
}
static __declspec(naked) void ownSteps(){__asm{ // eax: who, on the stack: ground, how
 pushad
 push dword ptr [esp+40]
 push dword ptr [esp+40]
 push eax
 call leaveOut
 test al,al
 popad
 jnz quiet
 jmp stepSound
quiet:
 ret 8
}}
static void paceSteps(float way){ // metres in a step of the game, 0.04 s; the physics moves him in one of its two halves only
 static float stride;static bool left;const float speed=way/.04f;stride+=way/(.4f+.27f*speed);
 if(stride<1||!stepper||!*harry||*(BYTE**)(stepper+4)!=*harry)return;
 stride=0;left=!left;stepSpeed=speed;const char *how=left?"pace_left":"pace_right",*ground=stepGround;BYTE* who=stepper;void* f=stepSound;__asm{
  push how
  push ground
  mov eax,who
  call f
 }
}
static void __stdcall stepSlowly(void* world){
 float part=walkPart,*at=part<1?bodyPlace(liveHarry()):nullptr,x=at?at[0]:0,z=at?at[2]:0;
 if(float* p=leading?floatingBody():nullptr){const float dx=leadTo[0]-p[0],dz=leadTo[1]-p[2],v=6/max(1.f,hypotf(dx,dz));p[4]=dx*v;p[6]=dz*v;} // at most 6 m/s, as fast as the game itself; walls stop it
 ((void(__stdcall*)(void*))stepWorld)(world);
 if(at){at[0]=x+(at[0]-x)*part;at[2]=z+(at[2]-z)*part;paceSteps(hypotf(at[0]-x,at[2]-z));}
}
static void turnSeat(float right){float c=cosf(right),s=sinf(right),x=seat[0],z=seat[2];seat[0]=x*c-z*s;seat[2]=z*c+x*s;}
static void cameraIs(float& right,float& up){right=atan2f(nowAhead[2]*seat[0]-nowAhead[0]*seat[2],dot(nowAhead,seat));up=asinf(max(-1.f,min(1.f,nowLook[1])));} // turned against the seat; above the horizon
// Right axis, forward axis and place of a camera in the world, from its view matrix.
static struct Camera{float right[3],look[3],place[3];}ownCamera;static bool headCamera; // the game's own camera while the scene is made for the head (makeFrustum)
static Camera cameraOf(const float* m){Camera c;for(int i=0;i<3;i++){c.right[i]=m[i*4];c.look[i]=m[i*4+2];c.place[i]=-dot(m+12,m+i*4);}return c;}
static void aimEye(const Pose& pose){
 EyeAxes e=axesOf(pose);const float* c=cameras;float r[3],f[3],shift[3],apart[3];Camera drawn=cameraOf(c),own=headCamera?ownCamera:drawn;
 viewFrame(own.right,own.look,own.place,r,f,shift);
 for(int i=0;i<3;i++)apart[i]=own.place[i]-drawn.place[i];
 shift[0]+=dot(apart,r);shift[1]+=apart[1];shift[2]+=dot(apart,f);for(int i=0;i<3;i++)e.at[i]+=shift[i];
 for(int a=0;a<3;a++){
  float axis[3]={c[a],c[4+a],c[8+a]},level[3]={dot(axis,r),axis[1],dot(axis,f)};
  toEye[a][0]=dot(level,e.right);toEye[a][1]=dot(level,e.up);toEye[a][2]=dot(level,e.forward);
 }
 toEye[3][0]=-dot(e.at,e.right);toEye[3][1]=-dot(e.at,e.up);toEye[3][2]=-dot(e.at,e.forward);
}

static bool isFlat(const float* m){return m[3]==0&&m[7]==0&&m[11]==0;} // screen effects, HUD, shadow maps: w does not depend on the position
// Takes the game's projection off a matrix (object to camera remains), goes on to the eye and projects again. Depth keeps the
// game's near and far planes and whatever offset the game gave this object.
static void eyeMatrix(const float in[16],float out[16]){
 const float* p=projections;float sx=eyeTanX?1/eyeTanX:p[0],sy=eyeTanY?1/eyeTanY:p[5];
 for(int i=0;i<4;i++){
  const float *m=in+i*4,v[4]={(m[0]-m[3]*p[8])/p[0],(m[1]-m[3]*p[9])/p[5],m[3],i==3?1.f:0.f};float e[3];
  for(int k=0;k<3;k++)e[k]=v[0]*toEye[0][k]+v[1]*toEye[1][k]+v[2]*toEye[2][k]+v[3]*toEye[3][k];
  out[i*4]=e[0]*sx;out[i*4+1]=(e[1]-e[2]*eyeRise)*sy;out[i*4+2]=m[2]+p[10]*(e[2]-m[3]);out[i*4+3]=e[2];
 }
}
// Fog reads a texture at the distance from the game's camera, measured along its forward axis. That makes one column of the fog
// matrix a multiple of the depth column (w) of the object's matrix; it gets the depth from the eye instead.
static void *meshNow,*blockNow,*bonesOf;static float gameMatrix[16],sentMatrix[16];      // the object being drawn: as the game made it, and for the eye; bonesOf: the list of the bones that bend it
static void fogDepth(float* fog){
 const float *g=gameMatrix,*s=sentMatrix,w[3]={g[3],g[7],g[11]},ww=dot(w,w);if(!ww)return;
 for(int col=0;col<2;col++){
  float u[3]={fog[col],fog[4+col],fog[8+col]},k=dot(u,w)/ww,rest[3];for(int i=0;i<3;i++)rest[i]=u[i]-k*w[i];
  if(k&&dot(rest,rest)<1e-6f*dot(u,u))for(int i=0;i<4;i++)fog[i*4+col]+=k*(s[i*4+3]-g[i*4+3]);
 }
}
// HUD and subtitles have a camera of their own. What it sees goes on a panel in front of the head, as wide as the player can read without looking around.
static const float panelAway=1.5f,panelHalf=.51f;  // metres; tangent of 27 degrees
static float panelShape=9/16.f;                    // height / width
static void panelMatrix(const float in[16],float out[16]){
 float d[3];for(int i=0;i<3;i++)d[i]=eyePose[1].m[i][3]-eyePose[0].m[i][3];
 float side=(eyeNow?.5f:-.5f)*sqrtf(dot(d,d))/panelAway;
 for(int i=0;i<16;i+=4){out[i]=(in[i]*panelHalf-in[i+3]*side)/eyeTanX;out[i+1]=(in[i+1]*panelHalf*panelShape-in[i+3]*eyeRise)/eyeTanY;out[i+2]=in[i+2];out[i+3]=in[i+3];}
}
// Where in the world an object stands, from the matrix it is drawn with (object to the game camera's picture).
static void objectPlace(const float* m,float out[3]){
 const float *p=projections,*c=cameras,v[3]={(m[12]-m[15]*p[8])/p[0]-c[12],(m[13]-m[15]*p[9])/p[5]-c[13],m[15]-c[14]};
 for(int i=0;i<3;i++)out[i]=dot(c+i*4,v);
}
static int scenes;                                 // objects of the world drawn in this frame
// First person: Harry himself is not drawn, or the player would look at the inside of his head. Characters are bent by bones in c48 and
// up, three rows each. Pupils wear the same robes and stand close in a duel, so the parts alone do not tell whose they are. The game goes
// through the things in sight one after the other and puts what their parts are drawn with into one piece of memory from front to back:
// where each of them begins is written down here. Harry is the one whose middle is nearest to his; height counts less, because Levicorpus lifts it 2 m above harryFeet.
static BYTE* ownerCode=(BYTE*)0x61F0A5;static const BYTE ownerOld[5]={0x8D,0x8B,0x50,0x03,0}; // lea ecx,[ebx+350h], a byte longer than a call
static DWORD* partsEnd=(DWORD*)0x96B48C;static struct{DWORD from;BYTE* who;}owners[4096];static int ownersCount;static BYTE* harrysThing;
static void __stdcall noteOwner(BYTE* who){ // +2E0h: its middle
 const DWORD at=*partsEnd;if(ownersCount==4096||(ownersCount&&at<owners[ownersCount-1].from))ownersCount=0;
 owners[ownersCount].from=at;owners[ownersCount++].who=who;
 static unsigned frame;static float nearest;if(frame!=frameNo){frame=frameNo;nearest=.5f;harrysThing=nullptr;}
 const float *p=(float*)(who+0x2E0),*at0=feet();float d[3]={p[0]-at0[0],(p[1]-at0[1]-bodyMiddle)*.2f,p[2]-at0[2]},away=sqrtf(dot(d,d));if(away<nearest){nearest=away;harrysThing=who;}
}
static __declspec(naked) void nextOwner(){__asm{
 inc dword ptr [esp]
 pushad
 push ebx
 call noteOwner
 popad
 lea ecx,[ebx+350h]
 ret
}}
static bool harrysPart(const void* block){int i=ownersCount;while(i&&owners[i-1].from>(DWORD)block)i--;return i&&harrysThing&&owners[i-1].who==harrysThing;}
// His hands and his wand are drawn all the same, where the controllers are. They are parts of their own, stiff, and the wand is always in the
// right hand. Before the bones bend them, all of a character's parts are in one pose, arms spread, x to his left: only hands and what they
// hold lie more than 40 cm to a side. The game keeps the vertices in its own memory as well, from +28h to +2Ch of the part, their number at
// +26h. What is fastened to him (wand and right hand) gets its entry anew for every frame, in some with the place of the other's vertices:
// then the number does not fit, and what is known of the part from an earlier frame counts. Its list of bones stays where it is. At times
// the right hand is given the left one's vertices for seconds, as many as its own. Two left hands: the one with the later bones is the right one.
static Pose handPose[2];static bool handSeen[2];   // right, left; like eyePose
static int handOf(const BYTE* mesh,const void* list){ // -1: no hand
 static struct{const void* list;int left;WORD count;unsigned seen;}known[16];static int next;int k=0;while(k<16&&known[k].list!=list)k++;
 __try{
  const DWORD kind=*(DWORD*)(mesh+8),size=kind==0x39102?64:kind==0x21102?40:0;const BYTE *v=*(BYTE**)(mesh+0x28),*end=v+*(WORD*)(mesh+0x26)*size;
  if(!size)return -1;
  if(v<end&&end==*(BYTE**)(mesh+0x2C)){
   int side=*(float*)v>0;for(;v<end&&side>=0;v+=size)if((side?1:-1)**(float*)v<.4f)side=-1;
   if(side<0)return -1;
   if(k==16)k=next++%16;known[k]={list,side,*(WORD*)(mesh+0x26),frameNo};
  }else if(k==16)return -1;
  const auto& me=known[k];const BYTE bone=((BYTE*)list)[1]; // how many bones, then which
  for(const auto& o:known)if(o.list&&o.left==me.left&&o.count==me.count&&frameNo-o.seen<100&&((BYTE*)o.list)[1]!=bone)return bone<((BYTE*)o.list)[1];
  return me.left;
 }__except(EXCEPTION_EXECUTE_HANDLER){return -1;}
}
static void handBone(int side,float out[12]){      // from that pose to the world, the wand along the controller
 static const float axes[3][3]={{-.7921f,.6104f,0},{.3083f,.4001f,.8631f},{.5268f,.6836f,-.5051f}},fist[3]={-.4772f,.8620f,.0621f}; // controller's right, up, back and place in the right hand
 const Pose& h=handPose[side];const float room[3][3]={{-seat[2],0,-seat[0]},{0,1,0},{seat[0],0,-seat[2]}}; // columns: right, up, back of the seat
 float m[3][3]={},at[3];for(int i=0;i<3;i++)for(int k=0;k<3;k++)for(int j=0;j<3;j++)m[i][k]+=h.m[i][j]*axes[j][k]*(side&&!j!=!k?-1.f:1.f); // the left hand is the mirror image
 for(int i=0;i<3;i++)at[i]=h.m[i][3]-(m[i][0]*(side?-fist[0]:fist[0])+m[i][1]*fist[1]+m[i][2]*fist[2]);
 for(int i=0;i<3;i++){for(int k=0;k<3;k++)out[i*4+k]=room[i][0]*m[0][k]+room[i][1]*m[1][k]+room[i][2]*m[2][k];out[i*4+3]=nowEyes[i]+dot(room[i],at);}
}
// The light of a spell starts at Harry's own wand, which the game puts in his right wrist 25 times a second, seen from where he stands. For the
// player that is where the controller is, so spells leave the wand he holds. As a fastcall, this takes the two parameters off the stack itself.
static BYTE* placeWandCode=(BYTE*)0x47DC33;static const BYTE placeWandOld[5]={0xFF,0xD2,0x83,0xC4,0x08}; // call edx; add esp,8
static const float wrist[4][3]={{.6077f,.7899f,-.0825f},{.7924f,-.6101f,-.0042f},{-.0536f,-.0628f,-.9966f},{-.4564f,.9487f,.0382f}}; // its axes and place before the bones bend it
static const float wandTip[3]={-.6469f,.6418f,.2248f};static float tipWas[5][3]; // in the same pose as wrist; where the game was told it is in the last five steps, newest first
static void tipOf(const float b[12],float out[3]){for(int i=0;i<3;i++)out[i]=dot(b+i*4,wandTip)+b[i*4+3];}
typedef bool(__cdecl* PlaceWandFn)(BYTE*,float*);
static bool __fastcall placeWand(DWORD,PlaceWandFn place,BYTE* who,float* m){
 if(firstPerson&&stereoOn&&handSeen[0]&&who==*harry){
  const float* p=(float*)(who+0x10);float b[12];handBone(0,b);
  for(int i=0;i<3;i++)b[i*4+3]-=nowEyes[i]-(i==1?eyeHeight+lift:0);
  memmove(tipWas[1],tipWas[0],sizeof(tipWas)-12);tipOf(b,tipWas[0]);for(int i=0;i<3;i++)tipWas[0][i]+=p[12+i];
  for(int r=0;r<4;r++){float w[3];for(int i=0;i<3;i++)w[i]=dot(b+i*4,wrist[r])+(r==3?b[i*4+3]:0);for(int i=0;i<3;i++)m[r*4+i]=dot(p+i*4,w);}
 }
 return place(who,m);
}
static bool callInstead(BYTE* code,const BYTE was[5],void* hook){
 DWORD old;if(memcmp(code,was,5)||!VirtualProtect(code,5,PAGE_EXECUTE_READWRITE,&old))return false;
 *code=0xE8;*(DWORD*)(code+1)=(DWORD)hook-(DWORD)code-5;VirtualProtect(code,5,old,&old);FlushInstructionCache(GetCurrentProcess(),code,5);return true;
}
typedef HRESULT(WINAPI* ConstantFn)(IDirect3DDevice9*,UINT,const float*,UINT);
static ConstantFn origConstant;static float lastClip[16]; // lastClip: for trace.h
// shortcut: Windows' own Direct3D 9 rewrites its table on Reset and drops this hook. DXVK does not, and VR needs DXVK anyway.
static HRESULT WINAPI hookConstant(IDirect3DDevice9* dev,UINT reg,const float* data,UINT count){
#ifdef HP6VR_TEST
 for(UINT i=0;i<count&&reg+i<4;i++)memcpy(lastClip+(reg+i)*4,data+i*4,16);
#endif
 float m[16];if(!reg&&count>=4&&!*currentView&&!isFlat(data))scenes++;
#ifdef HP6VR_TEST
 if(reg==48){bonesCount=min(count,208u);memcpy(bonesNow,data,bonesCount*16);}
 if(listNear()&&!eyeNow&&!*currentView&&reg==48){float x=data[3]-harryFeet[0],y=data[7]-harryFeet[1],z=data[11]-harryFeet[2];
  note("constants %u+%u: %.2f %.2f %.2f away %.2f, chest %.2f, mesh %p block %p",reg,count,x,y,z,hypotf(x,z),hypotf(x+data[1]*1.5f,z+data[9]*1.5f),meshNow,blockNow);
  DWORD* q=(DWORD*)meshNow;char t[500]="";for(int i=0;i<12;i++)sprintf_s(t+strlen(t),500-strlen(t)," %lX",q[i]);note("part %d:%s | item %lX %lX %lX %lX %lX %lX %lX %lX %lX %lX",handOf((BYTE*)q,bonesOf),t,itemNow[0],itemNow[1],itemNow[2],itemNow[3],itemNow[4],itemNow[5],itemNow[6],itemNow[7],itemNow[8],itemNow[9]);}
#endif
 if(firstPerson&&eyeNow>=0&&reg==48&&count>=3&&!*currentView&&harrysPart(blockNow)){
  static float bones[208*4];count=min(count,208u);int side=handOf((BYTE*)meshNow,bonesOf);
  memset(bones,0,sizeof(bones));
  if(side>=0&&handSeen[side])for(UINT i=0;i+3<=count;i+=3)handBone(side,bones+i*4);
  return origConstant(dev,48,bones,count);
 }
 if(eyeNow>=0&&!reg&&count==4&&*currentView==2&&eyeTanX){panelMatrix(data,m);return origConstant(dev,0,m,4);}
 if(eyeNow<0||count<4||*currentView||(reg!=0&&reg!=18&&reg!=35)||(!reg&&isFlat(data)))return origConstant(dev,reg,data,count);
 if(reg){memcpy(m,data,sizeof(m));fogDepth(m);} // c18: texture matrix, c35: fog matrix
 else{
#ifdef HP6VR_TEST
  if(listNear()&&!eyeNow){float w[3];objectPlace(data,w);float x=w[0]-harryFeet[0],y=w[1]-harryFeet[1],z=w[2]-harryFeet[2];static float before[3];
   if(x*x+z*z<9&&memcmp(before,w,12)){note("near %.3f %.3f %.3f away %.2f",x,y,z,hypotf(x,z));memcpy(before,w,12);}}
#endif
  eyeMatrix(data,m);memcpy(gameMatrix,data,sizeof(m));memcpy(sentMatrix,m,sizeof(m));}
 HRESULT hr=origConstant(dev,reg,m,4);return count>4&&SUCCEEDED(hr)?origConstant(dev,reg+4,data+16,count-4):hr;
}

// Smoke, sparks and glows are flat pictures and ribbons. The game turns them to the view matrix, which is the head's, but their other half, the
// place they are seen from, is that of its own camera: it pulls some towards it (the light of a spell 15 cm), so in VR they stood beside where
// they belong. They get the head's place (the left eye's) in the two spots that read it. As this, eax is the view and ecx x of its place.
static BYTE* viewPlaceCode[2]={(BYTE*)0x60B228,(BYTE*)0x611207};static const BYTE viewPlaceOld[5]={0x05,0x80,0x01,0,0}; // add eax,180h
static float headPlace[4];
static __declspec(naked) void placeOfView(){__asm{ // y and z are read from eax+194h on; +3ACh: view number, 0 is the scene
 cmp headCamera,0
 je own
 cmp dword ptr [eax+3ACh],0
 jne own
 mov ecx,headPlace
 mov eax,offset headPlace
 sub eax,190h
 ret
own:
 add eax,180h
 ret
}}
// What is pulled lies on the third of three axes that look at the viewer. Seen from a camera 2 m away the pull is nothing, but two eyes would see
// the light float in front of the wand. So nearer than that it shrinks with the distance. The light of a spell is drawn somewhere between the
// tip's places in the last steps (25 a second), 10 cm behind a swinging arm; what is found there goes to where the tip is in this frame.
static BYTE* faceViewCall=(BYTE*)0x60B6BB;static void* faceView;
static void __stdcall pullLess(BYTE* seen,float* m){ // seen: what the pictures are turned to; +90h: its view
 if(!headCamera||*(DWORD*)(*(BYTE**)(seen+0x90)+0x3AC))return;
 float d[3];for(int i=0;i<3;i++)d[i]=m[12+i]-headPlace[i];const float away=sqrtf(dot(d,d));if(away<2)for(int i=0;i<3;i++)m[8+i]*=away/2;
 if(firstPerson&&handSeen[0])for(int k=0;k<4;k++){
  float way[3],off[3];for(int i=0;i<3;i++){way[i]=tipWas[k+1][i]-tipWas[k][i];off[i]=m[12+i]-tipWas[k][i];}
  const float part=max(0.f,min(1.f,dot(off,way)/max(1e-9f,dot(way,way))));for(int i=0;i<3;i++)off[i]-=part*way[i];
  if(dot(off,off)<.03f*.03f){float b[12];handBone(0,b);tipOf(b,m+12);return;}
 }
}
static __declspec(naked) void faceHead(){__asm{ // eax: what is turned, edi: seen, on the stack: where the axes go
 push dword ptr [esp+4]
 call faceView
 push dword ptr [esp+4]
 push edi
 call pullLess
 ret 4
}}
// The stars that show the health of both sides in a duel are no HUD: the game hangs them in the scene, 3.91 m in front of its own camera, down in
// the corners of its picture. They go to the same corners of the panel, seen from the head.
static BYTE* sparksCall=(BYTE*)0x60B2BB;typedef void(__stdcall* SparksFn)(BYTE*,BYTE*,float**,DWORD,BYTE*,DWORD);static SparksFn sparks;
static float headAxes[3][3],ownWide=1; // right, up, forward in the world; half the width the game's own camera sees, at 1 m
// Two things hang in front of the camera, as far away as its angle asks for: these stars, and what goes by ScreenSpaceCamera. makeFrustum has made that
// angle the head's by then, so both read the game's own. Each is "fld [eax+...]", as long as reading a number of ours.
static float ownAngle=.65f;static BYTE* angleReads[2]={(BYTE*)0x5EC443,(BYTE*)0x5797E4};
static bool readOwnAngle(BYTE* code,DWORD from){
 DWORD old;if(*(WORD*)code!=0x80D9||*(DWORD*)(code+2)!=from||!VirtualProtect(code,6,PAGE_EXECUTE_READWRITE,&old))return false;
 code[1]=5;*(float**)(code+2)=&ownAngle;VirtualProtect(code,6,old,&old);FlushInstructionCache(GetCurrentProcess(),code,6);return true;
}
static void __stdcall sparksInView(BYTE* seen,BYTE* list,float** places,DWORD count,BYTE* kind,DWORD last){ // places: a matrix for every spark
 alignas(16) static float m[64][16];static float* moved[64];
 if(headCamera&&count&&count<=64&&*(DWORD*)(*(BYTE**)(kind+0x84)+0x20)&0x80000&&!*(DWORD*)(*(BYTE**)(seen+0x90)+0x3AC)){
  const float *r=ownCamera.right,*l=ownCamera.look,up[3]={r[1]*l[2]-r[2]*l[1],r[2]*l[0]-r[0]*l[2],r[0]*l[1]-r[1]*l[0]};
  const float k=panelHalf/ownWide;
  for(DWORD n=0;n<count;n++){
   float d[3];for(int i=0;i<3;i++)d[i]=places[n][12+i]-ownCamera.place[i];moved[n]=places[n];
   const float away=dot(d,l);if(fabsf(away-3.91f)<.05f){memcpy(moved[n]=m[n],places[n],64);for(int i=0;i<3;i++)m[n][12+i]=headPlace[i]+k*(dot(d,r)*headAxes[0][i]+dot(d,up)*headAxes[1][i])+away*headAxes[2][i];}
  }
  places=moved;
 }
 sparks(seen,list,places,count,kind,last);
}
// The game leaves out what its camera cannot see. While it works out the borders of that, it gets the head's place, direction
// and field of view instead, a little wider: the head moves on until the frame is drawn. Large things (houses, fences) are left out by the
// view matrix instead, so that stays the head's, too. The frame is then drawn with it, and aimEye goes on from there to each eye.
// c: +10h view matrix, +D0h to +18Fh the borders, +190h place, +1A0h sideways, +1B0h up, +1C0h forward, +1E0h and +1E4h half the
// angles across and down, +1E8h their proportion, +22Ch view number. Place and axes are put back: the game moves its own camera on from there.
// The angles stay: right after this the game makes the matrix from them by which it leaves out big things such as floors, and it sets them anew for every picture.
// Where rooms are joined by a passage (the yard of the Slytherin duels) a second camera with view number 0 looks through it, from another place: not the player's.
static const DWORD passageCamera=0xD69240;
// Running blurs the picture towards its edges, which makes people sick in a headset. The game sets both of these on every step, and draws the blur by them.
static float* blurs[2]={(float*)0xD70678,(float*)0xD70D24};
static void __stdcall makeFrustum(BYTE* c){
 origFrustum(c);if(*(DWORD*)(c+0x22C)||(DWORD)c==passageCamera)return;ownAngle=*(float*)(c+0x1E0);headCamera=stereoOn&&eyeTanX;if(!headCamera)return;*blurs[0]=*blurs[1]=0;ownCamera=cameraOf((float*)(c+0x10));
 BYTE own[0x200];memcpy(own,c,sizeof(own));
 float *side=(float*)(c+0x1A0),s=dot(side,ownCamera.right)<0?-1.f:1.f;
 EyeAxes e=axesOf(eyePose[0]);float r[3],f[3],shift[3];viewFrame(ownCamera.right,ownCamera.look,(float*)(c+0x190),r,f,shift);for(int i=0;i<3;i++)e.at[i]+=shift[i];
 auto turn=[&](const float* v,float* out,float k){for(int i=0;i<3;i++)out[i]=k*(r[i]*v[0]+(i==1?v[1]:0)+f[i]*v[2]);};
 float at[3];turn(e.at,at,1);for(int i=0;i<3;i++)headPlace[i]=((float*)(c+0x190))[i]+=at[i];
 turn(e.right,headAxes[0],1);turn(e.up,headAxes[1],1);turn(e.forward,headAxes[2],1);turn(e.right,side,s);turn(e.up,(float*)(c+0x1B0),1);turn(e.forward,(float*)(c+0x1C0),1);
 const float margin=.17f,most=1.4f; // about 10 and 80 degrees
 float *angle=(float*)(c+0x1E0),across=atanf(eyeTanX)+margin,down=atanf(eyeTanY+fabsf(eyeRise))+margin;
 angle[0]=across<most?across:most;angle[1]=down<most?down:most;
 ownWide=tanf(ownAngle);angle[2]=tanf(angle[0])/tanf(angle[1]);
 origFrustum(c);
 memcpy(own+0x10,c+0x10,0x40);memcpy(own+0xD0,c+0xD0,0xC0);memcpy(own+0x1E0,angle,12);memcpy(c,own,sizeof(own));
}
// A level is made of rooms, and the game draws from the one its camera is in, on through the doors in view. That camera is behind Harry: in a doorway
// it is still in the last room, and the room ahead was gone for a moment. The rooms are looked for from the head instead.
// views: +8h count, then 3C0h each: +320h place, +3BCh view number, +3C0h bit 1: in use.
static void** roomsSlot=(void**)0x840718;typedef int(__fastcall* RoomsFn)(void*,int,BYTE*,void*);static RoomsFn rooms;
static int __fastcall roomsFromHead(void* level,int edx,BYTE* views,void* more){
 float own[3],*place=nullptr;for(DWORD i=0;headCamera&&!place&&i<*(DWORD*)(views+8);i++){BYTE* v=views+i*0x3C0;if(v[0x3C0]&1&&!*(DWORD*)(v+0x3BC))place=(float*)(v+0x320);}
 if(place){memcpy(own,place,12);memcpy(place,headPlace,12);}
 const int r=rooms(level,edx,views,more);if(place)memcpy(place,own,12);return r;
}
// For its glow the game copies the finished picture into a small texture. It takes the screen for 4:3 with black bars around a 16:9 picture, whatever the
// window is like, and copies only the middle three quarters of the height. So every light had a second one, a third taller, that swam up and down as
// the head moved. Our picture is 16:9 without bars: "divss xmm0,[screen shape]" reads the game's own 16/9 instead.
static BYTE* copyShape=(BYTE*)0x648158;static const float* wideShape=(float*)0x728F04;
static bool copyWhole(BYTE* code){
 static const BYTE was[8]={0xF3,0x0F,0x5E,0x05,0xA8,0x63,0x86,0};
 DWORD old;if(memcmp(code,was,8)||!VirtualProtect(code,8,PAGE_EXECUTE_READWRITE,&old))return false;
 *(const float**)(code+4)=wideShape;VirtualProtect(code,8,old,&old);FlushInstructionCache(GetCurrentProcess(),code,8);return true;
}
static void releaseEyes(){for(auto& t:eyeTexture)if(t){t->Release();t=nullptr;}}
static bool keepFlat;            // no stereo, but the picture is wanted for the 2D screen
static bool keepEye(int eye){
 IDirect3DDevice9* dev=*gameDevice;IDirect3DSurface9 *from=nullptr,*to=nullptr;D3DSURFACE_DESC d;
 if(FAILED((*sceneTexture)->GetSurfaceLevel(0,&from)))return false;
 from->GetDesc(&d);
 if(!eyeTexture[eye]&&FAILED(dev->CreateTexture(d.Width,d.Height,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&eyeTexture[eye],nullptr)))note("eye texture %ux%u FAILED",d.Width,d.Height);
 bool ok=eyeTexture[eye]&&SUCCEEDED(eyeTexture[eye]->GetSurfaceLevel(0,&to))&&SUCCEEDED(dev->StretchRect(from,nullptr,to,nullptr,D3DTEXF_NONE));
 if(to)to->Release();from->Release();return ok;
}
// Objects that stand around in many copies (trees, plants, fences) are one item, and drawing it moves its matrix, bone and light
// pointers on, one copy at a time. The second eye needs them back at the first copy.
static void __cdecl drawItemAgain(void** item,void* mesh,DWORD flags,DWORD view,void* material){

#ifdef HP6VR_TEST
 bonesCount=0;itemNow=(DWORD*)item;
#endif
 meshNow=mesh;blockNow=item[0];bonesOf=item[8];void *matrix=item[0],*p5=item[5],*p6=item[6];drawItem(item,mesh,flags,view,material);item[0]=matrix;item[5]=p5;item[6]=p6;
}
// The glow, and whatever else shows the picture through something, works on a copy of it. The game makes each copy once a frame and writes "made" (3) into the upper
// two bits of the texture's +26h. So the right eye had the left one's glow: the same for a lamp across the room, but the light of the hands, 40 cm away, lay
// beside them. What was copied for the first eye gets its old mark back before the second.
static BYTE* copyCalls[2]={(BYTE*)0x64773D,(BYTE*)0x6478EC};typedef void(__cdecl* CopyFn)(DWORD,BYTE**,DWORD);static CopyFn makeCopies;
static struct{BYTE* texture;WORD mark;}copied[32];static int copiedCount;
static void __cdecl copyAndNote(DWORD used,BYTE** textures,DWORD flag){ // a bit for each of 8 textures, 12 bytes apart
 WORD was[8]={};for(int i=0;i<8;i++)if(used>>i&1&&textures[i*3])was[i]=*(WORD*)(textures[i*3]+0x26);
 makeCopies(used,textures,flag);if(eyeNow)return;
 for(int i=0;i<8;i++)if(used>>i&1&&textures[i*3]&&was[i]>>14!=3&&*(WORD*)(textures[i*3]+0x26)>>14==3&&copiedCount<32)copied[copiedCount++]={textures[i*3],was[i]};
}
static void __cdecl drawEyes(){
 // 0xBACB0FFE is the game's own mark for "no texture"
 bool picture=*sceneTexture&&*sceneTexture!=(void*)0xBACB0FFE;
 if(!stereoOn||!picture){drawQueue();if(keepFlat&&picture)keepEye(0);return;}
 static BYTE marks[queueMarksSize];memcpy(marks,queueMarks,sizeof(marks));
 DWORD clear[8];for(int i=0;i<8;i++)clear[i]=*(DWORD*)(views+i*0xA0+0x34);
 copiedCount=0;for(eyeNow=0;eyeNow<2;eyeNow++){
  if(eyeNow){for(int i=0;i<copiedCount;i++){WORD& mark=*(WORD*)(copied[i].texture+0x26);mark=mark&0x3FFF|copied[i].mark&0xC000;}memcpy(queueMarks,marks,sizeof(marks));for(int i=0;i<8;i++)*(DWORD*)(views+i*0xA0+0x34)=clear[i];*lastMatrix=nullptr;}
#ifdef HP6VR_TEST
  traceEye();
#endif
  aimEye(eyePose[eyeNow]);drawQueue();
  if(!keepEye(eyeNow)){static bool said;if(!said)note("frame %u: could not keep the picture of eye %d",frameNo,eyeNow);said=true;}
 }
 eyeNow=-1;
}
template<class F> static bool patchCall(BYTE* code,F hook,F* original){
 DWORD old;if((*code!=0xE8&&*code!=0xE9)||!VirtualProtect(code,5,PAGE_EXECUTE_READWRITE,&old))return false;
 *original=(F)(code+5+*(int*)(code+1));*(DWORD*)(code+1)=(DWORD)hook-(DWORD)code-5;
 VirtualProtect(code,5,old,&old);FlushInstructionCache(GetCurrentProcess(),code,5);return true;
}
