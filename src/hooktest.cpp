// Checks hp6vr.cpp without the game: unknown exe stays untouched, hooks log a real device, crashes leave a note.
#include "hp6vr.cpp"
#undef NDEBUG
#include <assert.h>
#include <array>

static bool fileHas(const wchar_t* name,const char* text){
 wchar_t path[MAX_PATH+32];swprintf_s(path,L"%s%s",folder,name);
 FILE* f=nullptr;if(_wfopen_s(&f,path,L"rb"))return false;
 static char buf[65536];size_t n=fread(buf,1,sizeof(buf)-1,f);buf[n]=0;fclose(f);
 return strstr(buf,text)!=nullptr;
}
// Stands in for the game's draw queue: wants its marks set, sends a scene matrix and a flat one, and paints each pass in its own colour.
static IDirect3DDevice9* testDevice;static int passes;static float sentX[4],sentFlat[4];static ConstantFn realConstant;
static HRESULT WINAPI catchConstant(IDirect3DDevice9* d,UINT r,const float* p,UINT n){assert(r==0&&n==4);(isFlat(p)?sentFlat:sentX)[passes]=p[12];return realConstant(d,r,p,n);}
static void* item[9]={(void*)0x100,0,0,0,0,(void*)0x200,(void*)0x300};
static void __cdecl fakeItem(void** it,void*,DWORD flags,DWORD view,void*){assert(flags==3&&view==4&&it[0]==(void*)0x100&&it[5]==(void*)0x200&&it[6]==(void*)0x300);it[0]=it[5]=it[6]=nullptr;}
static BYTE pictureCopy[0x28];static int copies[2]; // a texture that is a copy of the picture, and how often it was made for each eye
static void __cdecl fakeCopy(DWORD used,BYTE** t,DWORD flag){assert(used==5&&!t[0]&&flag==1);WORD& mark=*(WORD*)(t[6]+0x26);if(mark>>14!=3){copies[passes]++;mark|=0xC000;}}
static void __cdecl fakeQueue(){
 BYTE* textures[7]={nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,pictureCopy};for(int i=0;i<2;i++)copyAndNote(5,textures,1);
 drawItemAgain(item,nullptr,3,4,nullptr);
 const float scene[16]={2,0,0,0, 0,3,0,0, 0,0,1,1, 5,0,0,0},flat[16]={2,0,0,0, 0,3,0,0, 0,0,1,0, 5,0,0,1};
 DWORD& clear=*(DWORD*)(views+0xA0+0x34);assert(queueMarks[7]==9&&!*lastMatrix&&clear==6);queueMarks[7]=0;clear=0;*lastMatrix=(void*)1;
 testDevice->SetVertexShaderConstantF(0,scene,4);testDevice->SetVertexShaderConstantF(0,flat,4);
 IDirect3DSurface9* s;(*sceneTexture)->GetSurfaceLevel(0,&s);testDevice->ColorFill(s,nullptr,passes?0xFF0000FF:0xFFFF0000);s->Release();passes++;
}
static DWORD pixelOf(IDirect3DTexture9* t){
 IDirect3DSurface9 *from,*to;t->GetSurfaceLevel(0,&from);assert(SUCCEEDED(testDevice->CreateOffscreenPlainSurface(32,32,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&to,nullptr))&&SUCCEEDED(testDevice->GetRenderTargetData(from,to)));
 D3DLOCKED_RECT l;to->LockRect(&l,nullptr,D3DLOCK_READONLY);DWORD c=*(DWORD*)l.pBits;to->UnlockRect();to->Release();from->Release();return c;
}
static float seen[3],angle;
static void __stdcall seeFrustum(BYTE* c){memcpy(seen,c+0x1C0,12);angle=*(float*)(c+0x1E0);((float*)c)[4]=seen[2]<-.5f?1.f:0;*(float*)(c+0xD0)=angle;} // [4]: view matrix, sideways
static void* turnedBody;static float turnedTo;
static __declspec(naked) void seeAngles(){__asm{
 mov ecx,[eax+4]
 mov dword ptr turnedTo,ecx
 mov ecx,[esp+4]
 mov turnedBody,ecx
 ret 4
}}
// VR Options: a made-up ring of option states, as the game keeps them, and stand-ins for the commands of its menu.
struct Node{Node *next,*prev;void* table;const char* name;DWORD gap[3];char **keys,**end;DWORD gap2[2],shown;};
static int opened,closed,prepared;
static const float* cameraMoved;static void __stdcall fakeMoveCamera(const float* m){cameraMoved=m;}
static float* moved;static void __stdcall oneStep(void*){moved[0]+=2;moved[1]+=1;moved[2]-=4;}
static int stepsHeard;static char stepHeard[16];static void __stdcall hearStep(const char*,const char* how){stepsHeard++;strcpy_s(stepHeard,how);}
static BYTE* passThing(BYTE* thing){BYTE *code=ownerCode,*back;__asm{ // as the game goes on to the next thing in sight
 push ebx
 mov ebx,thing
 call code
 mov back,ecx
 pop ebx
 }return back;}
static BYTE* readPlace(BYTE* view,float& x){void* spot=viewPlaceCode[1];float was=x;__asm{ // as the game reads where a view is seen from
  mov eax,view
  mov ecx,was
  call spot
  mov view,eax
  mov was,ecx
 }x=was;return view;}
static void stepEvent(BYTE* who,const char* how){const char* ground="footsteps_harry_stone";__asm{
 push how
 push ground
 mov eax,who
 call ownSteps
}}
static BYTE* textCode;
static const wchar_t* text(DWORD key){const wchar_t* t;DWORD after;__asm{
 mov edx,key
 mov eax,1
 call textCode
 mov t,eax
 mov after,edx
}assert(after==key);return t;}
static void testOptions(BYTE* code){
 // The text hook: our words for our keys, the game's own code for all others (here: gives the hash back).
 static const BYTE rest[5]={0x5F,0x5E,0x8B,0xC2,0xC3};memcpy(code,findTextBytes,9);memcpy(code+9,rest,5);findTextRest=code+9;assert(patchFindText(code)&&!patchFindText(code));
 textCode=code;input->pointing=0;
 static char keys[4][2][8];static char* lists[4][8];static Node nodes[4];static DWORD map[4];Node* head=(Node*)(map+1);head->next=nodes;
 for(int i=0;i<4;i++){strcpy_s(keys[i][0],i?"GUI_OFF":"GUI_ON");strcpy_s(keys[i][1],i?"GUI_ON":"GUI_OFF");lists[i][0]=keys[i][0];lists[i][4]=keys[i][1];nodes[i]={i<3?nodes+i+1:head,nullptr,nullptr,rows[i].state,{},lists[i],lists[i]+8};}
 static BYTE* states=(BYTE*)map;optionStates=&states;
 static void* table[63*2];for(int i=0;i<63;i++)table[i*2]=(void*)"";const char* names[]={"Presentation.ToggleSubtitles","Presentation.ToggleCameraControlsX","Presentation.ToggleCameraControlsY","Presentation.ToggleFlightControls","Presentation.PrepareOptionsFromSaveGame","Presentation.Screens.ActivateScreenWithFocus","Presentation.Screens.DeactivateScreenWithFocus","Presentation.QuitGame"};
 commandTable=table;assert(!patchCommands());for(int i=0;i<8;i++){table[20+i*2]=(void*)names[i];table[21+i*2]=(void*)(CommandFn)[](const char*){return true;};}
 table[29]=(void*)(CommandFn)[](const char*){prepared++;return true;};table[31]=(void*)(CommandFn)[](const char*){opened++;return true;};table[33]=(void*)(CommandFn)[](const char*){closed++;return true;};assert(patchCommands());
 auto run=[](int i,const char* arg){assert(((CommandFn)table[21+i*2])(arg));};
 const DWORD label=keyHash("GUI_CONTROLLER_CONFIGURATION"),subtitles=keyHash("GUI_SUBTITLES");DeleteFileW(iniPath());readSettings();assert(optTurn==3&&optHeight==170&&optSitting==1);
 assert(text(0xD250D977)==(void*)0xD250D977);vrTexts=true;assert(!wcsncmp(text(0xD250D977),L"Wave your right hand",20)&&text(label)==(void*)label);vrTexts=false; // the mouse is only named without a headset
 run(5,"A.ScreenControllerConfig");assert(opened==1&&!optionPage&&text(label)==(void*)label); // no headset: the game's own page
 headset=(vr::IVRSystem*)1;assert(!wcscmp(text(label),L"VR Options")&&text(subtitles)==(void*)subtitles);run(5,"ScreenOther");assert(opened==2);
 run(5,"AFrontEnd.ScreenControllerConfig");assert(opened==2&&optionPage&&!wcscmp(text(subtitles),L"Turning")&&!strcmp(keys[0][0],"VR0_ON")&&!strcmp(keys[3][0],"VR3_OFF"));
 auto value=[&](int row){return text(keyHash(lists[row][nodes[row].shown*4]));};assert(!wcscmp(value(0),L"Smooth 60")&&!wcscmp(value(1),L"70%")&&!wcscmp(value(2),L"Medium")&&!wcscmp(value(3),L"170 cm"));
 run(0,"");assert(optTurn==4&&fabsf(turnBy(1,.01f,true)-degree)<1e-5f);run(0,"");assert(optTurn==5&&!wcscmp(value(0),L"Smooth 150")&&fabsf(turnBy(1,.01f,true)-1.5f*degree)<1e-5f);run(0,"");assert(optTurn==0&&!wcscmp(value(0),L"Snap 15"));{static int wide=800;pointerWide=&wide;input->pointing=1;input->x=520;run(0,"");assert(optTurn==5);input->x=570;run(0,"");input->pointing=0;}run(3,"");assert(optTurn==0&&optHeight==175&&!wcscmp(value(3),L"175 cm"));run(4,"");assert(!prepared);
 run(5,"A.ScreenControllerConfig");assert(!optSitting&&!wcscmp(text(label),L"Play mode: Standing"));settings[3].now=0;readSettings();assert(optTurn==0&&optHeight==175&&!optSitting); // kept in the file
 WritePrivateProfileStringW(L"HP6VR",L"HeightCm",L"9999",iniPath());readSettings();assert(optHeight==200);
 assert(turnBy(1,.01f,false)==0&&turnBy(1,.01f,true)==0&&turnBy(0,.01f,true)==0&&fabsf(turnBy(1,.01f,true)-15*degree)<1e-5f&&turnBy(1,.01f,true)==0&&fabsf((turnBy(.1f,.01f,true),turnBy(-1,.01f,true))+15*degree)<1e-5f); // one step per push
 // The picture of the controls: the next thing the page is told only closes it.
 for(int i:{0,5,6}){run(5,"A.ScreenResolutionScreen");assert(controlsPage&&optTurn==0);run(i,"ScreenMainMenu");assert(!controlsPage&&optionPage&&optTurn==0&&!optSitting);}
 assert(!wcscmp(text(rows[5].label),L"Controls")&&wcsstr(text(keyHash("GUI_BACK_MENU")),L"Defaults"));resetSettings();assert(optTurn==3&&optHeight==170&&optSitting==1&&!wcscmp(value(3),L"170 cm"));
 run(5,"ScreenMainMenu");assert(!optionPage&&opened==2&&prepared==1&&!strcmp(keys[0][0],"GUI_ON")&&!strcmp(keys[3][0],"GUI_OFF")&&text(subtitles)==(void*)subtitles);run(5,"ScreenMainMenu");assert(opened==3);
 run(7,"");assert(quitAsked);run(5,"Herb1ScreenNoticeboardMissions");assert(!quitAsked&&opened==4); // Quit Club goes to the notice board
 run(5,"A.ScreenControllerConfig");run(6,"");assert(!optionPage&&!closed);run(6,"");assert(closed==1);headset=nullptr;DeleteFileW(iniPath());readSettings();
 // Walking speed: the physics moves him 2 to the right, 1 up and 4 ahead; at half the speed half of it is left, but all of the step up.
 static BYTE kind[0x1D],*list[2]={kind};static DWORD made[2]={bodyOffset};*(DWORD**)(kind+0x10)=made;kinds=list;
 static BYTE him[bodyOffset+0x2C4],object[0x50],body[0x20];static BYTE* who=him;float* at=moved=(float*)(body+0x10);harry=&who;setAngles=(void*)seeAngles;*(BYTE**)(him+bodyOffset+0x148)=object;*(BYTE**)(object+0x4C)=body;
 stepWorld=(void*)oneStep;
 walkPart=.5f;stepSlowly(nullptr);assert(at[0]==2&&at[2]==-4);him[bodyOffset+0x2C0]=1;stepSlowly(nullptr);assert(at[0]==3&&at[1]==2&&at[2]==-6);walkPart=1;stepSlowly(nullptr);assert(at[0]==5&&at[2]==-10);
 // His steps: the game's own at full speed, other people's always; slowed down, 1.8 steps a second at 1.4 m/s, left and right in turn; walking ones on wood, elsewhere softer running ones.
 static BYTE legs[8],others[8];*(BYTE**)(legs+4)=him;stepSound=(void*)hearStep;stepEvent(legs,"run_left");assert(stepsHeard==1);
 walkPart=.4f;stepEvent(legs,"run_left");stepEvent(legs,"walk_right");assert(stepsHeard==1);stepEvent(others,"run_left");stepEvent(legs,"scrape");assert(stepsHeard==3);
 stepsHeard=0;for(int i=0;i<250;i++)paceSteps(.056f);assert(stepsHeard==17||stepsHeard==18);
 {char one[16];strcpy_s(one,stepHeard);for(int n=stepsHeard;n==stepsHeard;)paceSteps(.056f);assert(strcmp(one,stepHeard));}
 auto step=[&](const char* floor,const char* sound,const char* floorAfter,const char* soundAfter,float lower){DWORD m[28]={};float& high=*(float*)&m[21];high=5;m[3]=keyHash(floor);m[4]=keyHash(sound);
  chooseStep((BYTE*)m);assert(m[3]==keyHash(floorAfter)&&m[4]==keyHash(soundAfter)&&fabsf(5-high-lower)<.01f);};
 strcpy_s(stepHeard,"");for(int i=0;i<25;i++)paceSteps(.056f);assert(!strncmp(stepHeard,"pace_",5));
 step("footsteps_harry_wood","pace_left","footsteps_harry_wood_npc","walk_left",0);step("footsteps_harry_stone","pace_right","footsteps_harry_stone","run_right",1.26f);step("footsteps_harry_wood","run_left","footsteps_harry_wood","run_left",0);
 for(int i=0;i<25;i++)paceSteps(.14f);step("footsteps_harry_wood","pace_left","footsteps_harry_wood","run_left",0);walkPart=1;stepper=nullptr;
}
// Potions: a cauldron with its rim at 10 5 3, the game's camera looks along -z.
// A picture of ours goes over the game's of the same name and size, over no other, and never past the end of the file.
static int read;static bool __stdcall fakeRead(void*,BYTE*,DWORD){read++;return true;}
static void testPictures(){
 assert(loadPictures()&&ourPicturesSize>100000);readPicture=fakeRead;
 static BYTE file[0x20+16+32*32+16],*p=file+0x20;auto make=[&](const char* name,WORD w,WORD h){
  memset(file,0x11,sizeof file);memcpy(file,"SHPI",4);*(DWORD*)(file+0x14)=0x20;*(DWORD*)p=0x62|(16+32*32)<<8;((WORD*)p)[2]=w;((WORD*)p)[3]=h;*(DWORD*)(p+16+32*32)=0x70;strncpy_s((char*)p+16+32*32+4,12,name,11);};
 auto changed=[&]{int n=0;for(int i=0;i<32*32;i++)n+=p[16+i]!=0x11;return n;};
 make("tf_key_back",32,32);assert(readOurPicture(0,file,sizeof file)&&changed()>900&&*(DWORD*)(p+16+32*32)==0x70&&!strcmp((char*)p+16+32*32+4,"tf_key_back"));
 make("tf_key_bacc",32,32);readOurPicture(0,file,sizeof file);assert(!changed());
 make("tf_key_back",16,64);readOurPicture(0,file,sizeof file);assert(!changed());
 make("tf_key_esc",128,128);readOurPicture(0,file,sizeof file);assert(!changed());
 make("tf_key_back",32,32);readOurPicture(0,file,0x30);assert(!changed()&&read==5);
 // Every packed picture fills its size exactly.
 int n=0;for(const BYTE* o=ourPictures;*o;n++){int blocks=0;const BYTE *q=o+32,*end=q+*(DWORD*)(o+28);while(q<end){blocks+=((WORD*)q)[0]+((WORD*)q)[1];q+=4+((WORD*)q)[1]*16;}assert(q==end&&blocks*16==*(WORD*)(o+24)**(WORD*)(o+26));o=end;}assert(n==35);
}
static void testPotions(float dt){
 static BYTE manager[0x614],*m=manager,g[0xC00],bottle[0xC00],pad[0x50],one=1;float* view=(float*)(manager+0x510);view[0]=-1;view[5]=1;view[10]=-1;BYTE** was=cameraManager;cameraManager=&m;pads=pad;padNow=&one;
 float *a=(float*)(pad+0x28),*air=(float*)(bottle+0x40);DWORD& button=((DWORD*)a)[9];at(g,0x40)=10;at(g,0x44)=5;at(g,0x48)=3;at(g,0xA38)=10;const unsigned then=frameNo;frameNo+=2000;
 auto near1=[](float x,float y){return fabsf(x-y)<.01f;};potions=true;brewStep(g);assert(takeSeat&&near1(tableEye[0],10)&&near1(tableEye[1],5.65f)&&near1(tableEye[2],4.05f)&&tableAhead[2]==-1);
 // The controller, 30 cm under the eyes and 30 degrees down, points at the rim's height 0.61 m ahead; the game's search for a thing gets that ray.
 Hands h={};h.tracked=1;h.right={{{1,0,0,0},{0,.8660254f,.5f,-.3f},{0,-.5f,.8660254f,0}}};auto step=[&](int pictures){for(int i=0;i<pictures;i++)useHands(h,straightAhead,false,dt);frameNo++;brewStep(g);};
 step(2);float spot[3],from[4],along[4];brewSpot(spot);assert(brewing&&near1(spot[0],10)&&near1(spot[1],5)&&near1(spot[2],3.444f)&&!(button&0x180));
 __asm{
  lea eax,along
  push eax
  lea eax,from
  call brewRay
 }
 assert(near1(from[1],5.35f)&&near1(along[1],-.5f)&&near1(along[2],-.866f));
 // Grip or trigger take once, letting go drops; the mouse button stays out of it. The bottle, 30 cm to the left of the spot, is pushed to the right.
 h.held=Grab;step(2);assert((button&0x180)==0x180&&!input->buttons);step(2);assert(!(button&0x180));
 g[0xA24]=1;*(BYTE**)(g+0xA18)=bottle;air[0]=9.7f;air[1]=5.3f;air[2]=3.444f;static DWORD kind=77;bottleClass=&kind;*(DWORD*)(bottle+0x50)=kind;at(bottle,0x24)=1;step(2);assert(!(button&0x180)&&a[5]>.05f&&fabsf(a[4])<.01f&&!a[1]);
 // A quarter turn to the right pours to the right by half, to the left the other way; 8 degrees do nothing.
 const Pose level=h.right;auto roll=[&](float r){const float c=cosf(r),s=sinf(r);for(int i=0;i<3;i++){float x=level.m[i][0],y=level.m[i][1];h.right.m[i][0]=x*c-y*s;h.right.m[i][1]=y*c+x*s;}};
 // The bottle follows at once: 40 % of the way in front of the game's own 15 %, and first upright again when the hand changes sides.
 a[1]=0;roll(.14f);step(2);assert(!a[1]);at(bottle,0xB64)=-1.57f;roll(1.5708f);step(2);assert(near1(a[1],.048f)&&at(bottle,0x24)==1);
 at(bottle,0xB64)=1.57f;step(2);assert(near1(a[1],.458f)&&at(g,0x990)==a[1]&&near1(acosf(at(bottle,0x24)),.575f)&&at(bottle,0xB78)==1.57f);
 at(bottle,0x20)=.53f;roll(-1.5708f);step(2);assert(near1(a[1],-.048f)&&near1(acosf(at(bottle,0x24)),.345f));at(bottle,0x20)=0;at(bottle,0x24)=1;step(2);assert(near1(a[1],-.458f));at(bottle,0x24)=1;roll(0);step(2);assert(!a[1]);
 // Shaking up and down at 3 strokes back and forth a second passes the game's limit of .65, which falls by .05 a step.
 at(g,0x98C)=0;float most=0;for(int i=0;i<25;i++){for(int k=0;k<4;k++){h.right.m[1][3]=-.3f+.06f*sinf((i+k*.25f)*stepTime*18.85f);useHands(h,straightAhead,false,stepTime/4);}frameNo++;brewStep(g);most=max(most,at(g,0x98C)=max(0.f,min(1.f,at(g,0x98C))-.05f));}assert(most>.65f);
 // In smoke the hand's waving goes through, bottle or not.
 at(g,0xA38)=0;float least=0;most=0;for(int i=0;i<25;i++){h.right=level;h.right.m[0][3]=.1f*sinf(i*stepTime*15.7f);useHands(h,straightAhead,false,stepTime);frameNo++;brewStep(g);most=max(most,a[5]);least=min(least,a[5]);}assert(most>.8f&&least<-.8f);
 // Waving up and down counts as much: 2 strokes a second back and forth are 4 turns a second, each a level one for the game, and a hand that rests is none.
 {float& gone=at(g,0xA3C);gone=0;int turns=0;float was=0;for(int i=0;i<50;i++){h.right=level;h.right.m[1][3]=-.3f+.08f*sinf(i*stepTime*12.566f);useHands(h,straightAhead,false,stepTime);frameNo++;brewStep(g);if(a[5]*was<0)turns++;if(a[5])was=a[5];assert(!a[4]);}
 assert(turns>=7&&turns<=9&&fabsf(gone-turns*.25f)<.3f);h.right=level;for(int i=0;i<3;i++)step(2);const float then=gone;step(2);assert(gone==then&&!a[5]);}
 // The left stick sends the bottle away from the player and back, never behind the hand; what is taken next starts where it is pointed at.
 at(g,0xA38)=10;{float p[3],q[3];step(2);brewSpot(p);h.ly=1;for(int i=0;i<50;i++)step(1);h.ly=0;step(2);brewSpot(q);assert(near1(q[0],p[0])&&near1(q[1],p[1])&&near1(p[2]-q[2],1.85f*50*dt)&&a[4]&&!input->keys[DIK_W]);
 h.ly=-1;for(int i=0;i<400;i++)step(1);h.ly=0;brewSpot(q);assert(near1(from[2]-q[2],.15f));g[0xA24]=0;step(2);g[0xA24]=1;step(2);brewSpot(q);assert(near1(q[2],p[2]));}
 // A held for a second goes to the step behind the last one, "done", with the smoke gone; held on it does not skip the next potion. Practice and a recipe without that step run out of time.
 {auto &now=*(DWORD*)(g+0x604),&next=*(DWORD*)(g+0x608),&many=*(DWORD*)(g+0x614),&end=*(DWORD*)(g+0x618+2*0x14);const DWORD was[4]={now,next,many,end};many=2;end=7;at(g,0xA38)=at(g,0xA3C)=0;at(g,0xA4C)=0;
 h.held=Grab|Confirm;step((int)(.9f/dt));assert(!next);step((int)(.2f/dt));step(1);assert(now==2&&next==2&&!input->keys[DIK_SPACE]&&at(g,0xA38)==10&&at(g,0xA4C)==1);
 now=next=0;step((int)(1.5f/dt));assert(!next);h.held=Grab;step(1);g[0xAA0]=1;h.held=Grab|Confirm;step((int)(1.1f/dt));assert(!next&&!at(g,0xA4C));g[0xAA0]=0;h.held=Grab;step(1);end=1;at(g,0xA4C)=9;h.held=Grab|Confirm;step((int)(1.1f/dt));assert(!next&&!at(g,0xA4C));h.held=Grab;step(2);now=was[0];next=was[1];many=was[2];end=was[3];
  static BYTE recipe[0x138];at(recipe,0x134)=25;*(BYTE**)(g+0x5C8)=recipe;float& left=at(g,0xA4C);auto begin=[&](float has){left=has;frameNo+=100;step(1);return left;};assert(!begin(0));
  g[0xB60]=1;assert(begin(7)==7&&begin(0)==25);left=0;step(1);assert(!left);g[0xB60]=0;*(BYTE**)(g+0x5C8)=nullptr;} // a second part that begins without time gets its recipe's; one that runs out of it is lost
 h.right=level;h.held=0;step(2);assert((button&0x180)==0x180);g[0xA24]=0;*(BYTE**)(g+0xA18)=nullptr;
 // Circles to the right with the grip held: the first turn is given to the game as a jump of 0.9, from then on the direction follows the hand.
 for(int way=-1;way<2;way+=2){
  *(DWORD*)(g+0x618)=3;h.held=0;step(2);h.held=Grab;float jump=0;
  for(int i=0;i<40&&!jump;i++){float w=i*stepTime*6.283f*way;h.right.m[0][3]=.1f*cosf(w);h.right.m[1][3]=-.3f+.1f*sinf(w);at(g,0x8C0)=at(g,0x9C0)*.6f;at(g,0x8C8)=at(g,0x9C8)*.6f;step(1);
   float x=at(g,0x9C0)*.6f,y=-at(g,0x9C8)*.6f,X=at(g,0x8C0),Y=-at(g,0x8C8);if(i>3&&(x||y)){float t=atan2f(X*y-Y*x,X*x+Y*y);if(fabsf(t)>.8f)jump=t;}}
  assert(near1(jump,.9f*way)&&!a[4]&&!a[5]);
  // While it stirs, a hand that stops keeps on for 5 steps; letting go ends it at once.
  *(DWORD*)(g+0x8B0)=1;for(int i=0;i<5;i++){step(1);assert(at(g,0x9C0)||at(g,0x9C8));}step(1);assert(!at(g,0x9C0)&&!at(g,0x9C8));*(DWORD*)(g+0x8B0)=0;
 }
 // Fanning the fire: the mouse goes up and down with the hand, but only while the grip is held.
 *(DWORD*)(g+0x618)=2;h.right=level;h.held=0;step(2);h.right.m[1][3]+=.03f;step(1);assert(!a[4]);h.held=Grab;step(1);h.right.m[1][3]+=.03f;step(1);assert(a[4]<-.2f&&!a[5]);
 // The seat stays when smoke sets the seconds back, and moves with the next potion.
 at(g,0x5FC)=9;step(1);at(g,0x5FC)=1;at(g,0x40)=20;step(1);assert(near1(tableEye[0],10));at(g,0x5FC)=0;frameNo+=100;brewStep(g);assert(near1(tableEye[0],20));
 potions=false;tableAhead[2]=0;useHands(Hands(),straightAhead,false,dt);assert(!brewing);cameraManager=was;frameNo=then;
}
int main(int argc,char**){
 DllMain(GetModuleHandleW(nullptr),DLL_PROCESS_ATTACH,nullptr);
 static BYTE flags[2]={0,1};static DWORD paused;transposeFlag=&flags[0];fullscreenFlag=&flags[1];pauseCount=&paused;origDirectInputCreate=DirectInput8Create;
 origRegOpen=RegOpenKeyExA;origCreateWindow=CreateWindowExA;gameWindowClass="STATIC";HKEY key;RECT r;
 const DWORD style=WS_OVERLAPPEDWINDOW;auto open=[&]{return hookCreateWindow(0,gameWindowClass,"",style,0,0,300,200,nullptr,nullptr,nullptr,nullptr);};

 // This exe is not hp6.exe: the object must come back with nothing hooked.
 static int told;showMessage=[](HWND,LPCWSTR,LPCWSTR,UINT)->int{return ++told;};
 IDirect3D9* d3d=Direct3DCreate9(D3D_SDK_VERSION);assert(d3d&&told==1); // this exe is not the game, and the player is told
 assert((*(void***)d3d)[16]!=(void*)hookCreateDevice&&fileHas(L"HP6VR.log","HP6VR stays off"));
 d3d->Release();
 HWND g=open();GetWindowRect(g,&r);assert(r.right==300&&r.bottom==200);DestroyWindow(g);
 assert(!hookRegOpen(HKEY_CURRENT_USER,"Software",0,KEY_READ,&key)&&flags[1]==1);RegCloseKey(key);

 // Pretend this exe is the game.
 wchar_t exe[MAX_PATH];static char own[65];GetModuleFileNameW(nullptr,exe,MAX_PATH);assert(hashFile(exe,own));
 expectedHash=own;
 // Window mode: the flag is cleared, the window gets our client size, other windows keep theirs.
 assert(!hookRegOpen(HKEY_CURRENT_USER,"Software",0,KEY_READ,&key)&&flags[1]==0);RegCloseKey(key);
 g=open();GetClientRect(g,&r);assert(r.right==windowWidth&&r.bottom==windowHeight);DestroyWindow(g);
 static char other[]="STATIC";g=hookCreateWindow(0,other,"",style,0,0,300,200,nullptr,nullptr,nullptr,nullptr);GetWindowRect(g,&r);assert(r.right==300);DestroyWindow(g);
 // Virtual input: our window never has the focus, so the real devices fail and only what we put in may arrive.
 IDirectInput8A* di=nullptr;IDirectInputDevice8A *kb=nullptr,*ms=nullptr,*other8=nullptr;
 assert(SUCCEEDED(hookDirectInputCreate(GetModuleHandleW(nullptr),0x800,IID_IDirectInput8A,(void**)&di,nullptr)));
 assert(SUCCEEDED(di->CreateDevice(GUID_SysKeyboard,&kb,nullptr))&&SUCCEEDED(di->CreateDevice(GUID_SysMouse,&ms,nullptr))&&SUCCEEDED(di->CreateDevice(GUID_SysMouse,&other8,nullptr)));
 assert(fileHas(L"HP6VR.log","keyboard hook installed")&&fileHas(L"HP6VR.log","mouse hook installed")&&!fileHas(L"HP6VR.log","hook FAILED"));
 g=open();keyboard=&kb;mouse=&ms;static DWORD now=500,last=500;gameTime=&now;mouseTime=&last;kb->SetDataFormat(&c_dfDIKeyboard);ms->SetDataFormat(&c_dfDIMouse2);
 kb->SetCooperativeLevel(g,DISCL_FOREGROUND|DISCL_NONEXCLUSIVE);ms->SetCooperativeLevel(g,DISCL_FOREGROUND|DISCL_EXCLUSIVE);
 BYTE keys[256];DIMOUSESTATE2 m;memset(keys,0xFF,256);memset(&m,0xFF,sizeof(m));
 input->keys[DIK_N]=0x80;input->dx=7;input->dy=-3;input->buttons=1|4;
 assert(kb->GetDeviceState(256,keys)==DI_OK&&keys[DIK_N]==0x80&&!keys[DIK_W]);
 assert(ms->GetDeviceState(sizeof(m),&m)==DI_OK&&m.lX==7&&m.lY==-3&&!m.lZ&&m.rgbButtons[0]==0x80&&!m.rgbButtons[1]&&m.rgbButtons[2]==0x80);
 assert(ms->GetDeviceState(sizeof(m),&m)==DI_OK&&!m.lX&&!m.lY&&m.rgbButtons[0]==0x80); // movement counts once, buttons stay down
 assert(last==499); // the reading in the same millisecond was moved apart, the next one was left alone
 assert(FAILED(other8->GetDeviceState(sizeof(m),&m))); // a device we do not know keeps its own answer
 other8->Release();ms->Release();kb->Release();di->Release();DestroyWindow(g);
 // Menu pointer: run the patched instruction on a made-up pointer object.
 BYTE* code=(BYTE*)VirtualAlloc(nullptr,4096,MEM_COMMIT,PAGE_EXECUTE_READWRITE);memcpy(code,pointerMoveBytes,8);code[8]=0xC3;pointerMoveCode=code+64;memcpy(pointerMoveCode,pointerMoveBytes,8);
 static BYTE object[0x400];BYTE* obj=object;float* at=(float*)(object+0x3C0);float down=22;
 assert(patchPointerMove(code)&&!patchPointerMove(code)); // the second time the bytes no longer match
 // Video reader fix: the second record's place and count; the place changes only when nothing was waiting.
 pieceReadyCode=code+256;memcpy(pieceReadyCode,pieceReadyOld,24);BYTE* ready=code+320;memcpy(ready,pieceReadyOld,24);ready[24]=0xC3;assert(patchPieceReady(ready)&&!patchPieceReady(ready));
 {DWORD records[8]={9,9,9,9,1,2,0,77},reader[13]={};reader[12]=(DWORD)records;DWORD* r=reader;
 for(DWORD piece=100;piece<=200;piece+=100){__asm{
   mov esi,r
   mov edi,40
   mov ebx,piece
   mov edx,ready
   xor eax,eax
   push ebp
   mov ebp,esp
   sub esp,16
   mov dword ptr [ebp-0Ch],2
   call edx
   add esp,16
   pop ebp
  }assert(records[6]==(piece==100?40u:80u)&&records[7]==100&&records[2]==9&&records[3]==9&&records[5]==2);}}
 for(int i=0;i<2;i++){
  at[0]=11;input->x=640.5f;input->y=360.25f;input->pointing=(BYTE)i;
  __asm{
   push edi
   mov edi,obj
   movss xmm2,down
   call code
   pop edi
  }
  assert(i?at[0]==640.5f&&at[1]==360.25f:at[0]==11&&at[1]==22);
 }
 testOptions(code+512);for(int i=0;i<2;i++){stepCalls[i]=code+640+i*16;*stepCalls[i]=0xE8;}stepSoundCall=code+800;*stepSoundCall=0xE8;stepFloorCall=code+864;*stepFloorCall=0xE8;for(int i=0;i<2;i++){static const BYTE go[12]={0xFF,0x74,0x24,0x04,0xE8,0,0,0,0,0xC2,0x04,0};BYTE* c=code+960+i*16;memcpy(c,go,12);throughCalls[i]=c+4;*(DWORD*)(c+5)=(DWORD)fakeMoveCamera-(DWORD)c-9;}potionStepCall=code+720;potionRayCode=code+736;*potionStepCall=0xE8;*potionRayCode=0xE9;findTextCode=code+704;memcpy(findTextCode,findTextBytes,9);
 // As the game calls what places the wand: void(place, who, matrix), with the place in edx and both parameters on the stack.
 static const BYTE wandCall[18]={0x8B,0x54,0x24,0x04,0xFF,0x74,0x24,0x0C,0xFF,0x74,0x24,0x0C,0xFF,0xD2,0x83,0xC4,0x08,0xC3};BYTE* wand=code+768;memcpy(wand,wandCall,18);placeWandCode=wand+12;for(int i=0;i<2;i++){viewPlaceCode[i]=code+816+i*16;memcpy(viewPlaceCode[i],viewPlaceOld,5);viewPlaceCode[i][5]=0xC3;}faceViewCall=code+848;*faceViewCall=0xE8;sparksCall=code+864;*sparksCall=0xE8;for(int i=0;i<2;i++){static const BYTE reads[2][7]={{0xD9,0x80,0xE0,1,0,0,0xC3},{0xD9,0x80,0x70,3,0,0,0xC3}};memcpy(angleReads[i]=code+896+i*16,reads[i],7);}ownerCode=code+880;memcpy(ownerCode,ownerOld,5);ownerCode[5]=0;ownerCode[6]=0xC3;
 // "hooktest dxvk" expects DXVK next to the exe, plain "hooktest" expects the way back to Windows' own Direct3D 9.
BYTE* call=code+128;call[0]=0xE8;*(DWORD*)(call+1)=(DWORD)fakeQueue-(DWORD)call-5;call[5]=0xC3;drawQueueCall=call;
 for(int i=0;i<2;i++){drawItemCalls[i]=call+16+i*16;*drawItemCalls[i]=0xE8;*(DWORD*)(drawItemCalls[i]+1)=(DWORD)fakeItem-(DWORD)drawItemCalls[i]-5;frustumCalls[i]=call+64+i*16;*frustumCalls[i]=0xE8;}
  static void* roomsTable=(void*)0x627A60;roomsSlot=&roomsTable;{static BYTE shape[8]={0xF3,0x0F,0x5E,0x05,0xA8,0x63,0x86,0};copyShape=shape;}
 static BYTE copyCode[16];for(int i=0;i<2;i++){copyCalls[i]=copyCode+i*8;*copyCalls[i]=0xE8;*(DWORD*)(copyCalls[i]+1)=(DWORD)fakeCopy-(DWORD)copyCalls[i]-5;}
 const char* dll=argc>1?"dxvk_d3d9.dll":"d3d9.dll";char want[80];
 d3d=Direct3DCreate9(D3D_SDK_VERSION);assert(d3d&&fileHas(L"HP6VR.log","game exe recognised")&&fileHas(L"HP6VR.log","menu pointer hook installed")&&fileHas(L"HP6VR.log","video reader fix installed")&&fileHas(L"HP6VR.log","walking speed hook installed, VR Options installed, wand installed"));
 assert(fileHas(L"HP6VR.log","could not load ")==(argc==1));
 char from[300]="";where((DWORD)origCreateDevice,from,sizeof(from));
 // The first time an exe runs from a new place, Windows puts its compatibility layer (apphelp.dll) in front of its own Direct3D 9.
 if(argc==1&&strstr(from,"apphelp.dll")==from)dll="apphelp.dll";
 assert(strstr(from,dll)==from);
 HWND w=CreateWindowExW(0,L"STATIC",L"hooktest",WS_POPUP,0,0,64,64,nullptr,nullptr,nullptr,nullptr);
 D3DPRESENT_PARAMETERS p={};p.Windowed=TRUE;p.SwapEffect=D3DSWAPEFFECT_DISCARD;p.BackBufferWidth=p.BackBufferHeight=64;p.BackBufferFormat=D3DFMT_X8R8G8B8;
 IDirect3DDevice9* dev=nullptr;
 // Same flags as the game: hardware vertex processing + pure device.
 assert(SUCCEEDED(d3d->CreateDevice(0,D3DDEVTYPE_HAL,w,0x50,&p,&dev))&&fileHas(L"HP6VR.log","device hooks installed"));
 for(int i=0;i<3;i++)assert(SUCCEEDED(dev->Present(nullptr,nullptr,nullptr,nullptr)));
 assert(frameNo==3&&fileHas(L"HP6VR.log","first frame: transpose flag 0, fullscreen flag 0"));
 assert(SUCCEEDED(dev->Reset(&p))&&fileHas(L"HP6VR.log","Reset: result 0x00000000"));
 assert(SUCCEEDED(dev->Present(nullptr,nullptr,nullptr,nullptr))&&frameNo==4);
 // Stereo: the queue runs once per eye, only the scene matrix moves, both pictures are kept.
 static BYTE marks[queueMarksSize];static void* last8;static float proj[16]={2,0,0,0, 0,3,0,0, 0,0,1,1},camera[16]={1,0,0,0, 0,1,0,0, 0,0,-1,0};cameras=camera;static DWORD view=0;IDirect3DTexture9* scene=nullptr;
 assert(fileHas(L"HP6VR.log","stereo hooks installed")&&drawQueue==fakeQueue&&drawItem==fakeItem&&!patchCall(code+200,drawEyes,&drawQueue));
 assert(SUCCEEDED(dev->CreateTexture(32,32,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&scene,nullptr)));
 static BYTE viewTable[8*0xA0];views=viewTable;DWORD& clear=*(DWORD*)(views+0xA0+0x34);
 queueMarks=marks;lastMatrix=&last8;projections=proj;currentView=&view;gameDevice=&dev;sceneTexture=&scene;testDevice=dev;
 patch(dev,94,hookConstant,&origConstant);realConstant=origConstant;origConstant=catchConstant;auto runQueue=(void(*)())call;
 marks[7]=9;clear=6;runQueue();assert(passes==1&&sentX[0]==5&&!eyeTexture[0]); // no headset: once, unchanged
 assert(copies[0]==1);copies[0]=0;*(WORD*)(pictureCopy+0x26)=0x4123;
 passes=0;marks[7]=9;clear=6;last8=nullptr;stereoOn=true;for(int i=0;i<2;i++){eyePose[i]=straightAhead;eyePose[i].m[0][3]=i?.25f:-.25f;}runQueue();
 assert(passes==2&&!marks[7]&&sentX[0]==5.5f&&sentX[1]==4.5f&&sentFlat[0]==5&&sentFlat[1]==5&&eyeNow==-1&&copies[0]==1&&copies[1]==1&&*(WORD*)(pictureCopy+0x26)==0xC123); // each eye a copy of its own picture, once
 assert(pixelOf(eyeTexture[0])==0xFFFF0000&&pixelOf(eyeTexture[1])==0xFF0000FF);
 // DXVK gives the Vulkan image behind an eye, and drawing goes on after it was lent out.
 if(argc>1){
  VrPicture pic;assert(SUCCEEDED(dev->QueryInterface(__uuidof(DxvkDevice),(void**)&dxvk))&&openPicture(eyeTexture[1],pic));const auto& v=pic.data;bool lent=false;
  assert(v.m_nImage&&v.m_pInstance&&v.m_pPhysicalDevice&&v.m_pDevice&&v.m_pQueue&&v.m_nWidth==32&&v.m_nHeight==32&&v.m_nFormat==44&&v.m_nSampleCount==1); // 44: B8G8R8A8_UNORM
  lendPictures(&pic,1,[&]{lent=true;});assert(lent&&pixelOf(eyeTexture[1])==0xFF0000FF);dxvk->Release();dxvk=nullptr;
 }
 stereoOn=false;scene->Release();assert(SUCCEEDED(dev->Reset(&p))&&!eyeTexture[0]&&!eyeTexture[1]);
 // Head turned to the right: what was 4 m to the right is now 4 m ahead, what was ahead is to the left.
 auto near0=[](float a,float b){return fabsf(a-b)<1e-4f;};float out[16];
 const Pose right90={{{0,0,-1,0},{0,1,0,0},{1,0,0,0}}};aimEye(right90);
 const float atRight[16]={2,0,0,0, 0,3,0,0, 0,0,1,1, 8,0,0,0},ahead[16]={2,0,0,0, 0,3,0,0, 0,0,1,1, 0,0,4,4};
 eyeMatrix(atRight,out);assert(near0(out[12],0)&&near0(out[14],4)&&near0(out[15],4));
 eyeMatrix(ahead,out);assert(near0(out[12],-8)&&near0(out[15],0));
 // The game's camera looks down 30 degrees, the head straight ahead: a point 10 m away at camera height stays in the middle.
 const float straight[16]={1,0,0,0, 0,1,0,0, 0,0,-1,0},tilted[16]={1,0,0,0, 0,.8660254f,-.5f,0, 0,-.5f,-.8660254f,0};memcpy(camera,tilted,sizeof(tilted));aimEye(straightAhead);
 const float level[16]={2,0,0,0, 0,3,0,0, 0,0,1,1, 0,15,8.660254f,8.660254f};
 eyeMatrix(level,out);assert(near0(out[12],0)&&near0(out[13],0)&&near0(out[15],10));
 eyeTanX=.5f;eyeMatrix(atRight,out);assert(near0(out[12],8));eyeTanX=1;eyeTanY=1; // 4 m to the right, seen with half the width
 // A headset that sees 1 up and 1.4 down: straight ahead has to come out at its place in the part of the picture SteamVR gets.
 {const float r[4]={-1.4f,1,-1.4f,1};eyeTanX=1.4f;eyeTanY=1.2f;eyeRise=-.2f;eyeMatrix(level,out);const auto part=eyePart(r);const float v=.5f-.5f*out[13]/out[15];assert(near0(part.vMin,0)&&near0(part.vMax,1)&&near0((v-part.vMin)/(part.vMax-part.vMin),1/2.4f));eyeTanX=eyeTanY=1;eyeRise=0;}
 pictureSize(2900,3104);assert(windowWidth==3200&&windowHeight==1800);pictureSize(2200,2200);assert(windowWidth==2816&&windowHeight==1584);pictureSize(1512,1680);assert(windowWidth==2560&&windowHeight==1440);
 // HUD panel 1.5 m ahead: its middle is there for both eyes, its right edge 27 degrees to the right.
 eyePose[0]=eyePose[1]=straightAhead;eyePose[0].m[0][3]=-.03f;eyePose[1].m[0][3]=.03f;const float whole[16]={1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
 for(eyeNow=0;eyeNow<2;eyeNow++){panelMatrix(whole,out);assert(near0(out[12],eyeNow?-.02f:.02f)&&near0(out[0],.51f)&&near0(out[5],.51f*9/16)&&out[15]==1);}
 eyeNow=-1;
 // Controllers. Menu: straight ahead is the middle of the screen, the trigger clicks there; a trigger held since the menu does not cast.
 static int wide=800,high=450;pointerWide=&wide;pointerHigh=&high;centre=straightAhead;centre.m[0][3]=5;Hands h={};h.tracked=1;h.right=centre;input->dx=input->dy=0;const float dt=.011f;
 useHands(h,straightAhead,true,dt);h.trigger=1;h.held=Confirm;useHands(h,straightAhead,true,dt);
 assert(input->pointing&&near0(input->x,400)&&near0(input->y,225)&&input->buttons==1&&input->keys[DIK_SPACE]);
 useHands(h,straightAhead,false,dt);assert(!input->pointing&&!input->buttons&&!input->keys[DIK_SPACE]);
 // The trigger on Back at the bottom of a page: once back, no click. Without a Back on the page it is a click.
 {const Pose low={{{1,0,0,5},{0,.971f,.239f,0},{0,-.239f,.971f,0}}};for(int i=0;i<2;i++){Hands b={};b.tracked=1;b.right=low;backSeen=i?frameNo:frameNo-9;useHands(b,straightAhead,true,dt);b.trigger=1;useHands(b,straightAhead,true,dt);assert(input->buttons==(i?0:1)&&!input->keys[DIK_ESCAPE]==!i);useHands(Hands(),straightAhead,true,dt);}
  // On our page "Defaults" stands to the right of "Back": the click is neither for the game nor a way back.
  optionPage=true;backSeen=frameNo;setSetting(settings[4],0);Hands b={};b.tracked=1;b.right=low;b.right.m[0][2]=-.17f;b.trigger=1;useHands(b,straightAhead,true,dt);assert(!input->buttons&&!input->keys[DIK_ESCAPE]&&optSitting==1);useHands(Hands(),straightAhead,true,dt);
  controlsPage=true;useHands(b,straightAhead,true,dt);assert(input->keys[DIK_ESCAPE]);useHands(Hands(),straightAhead,true,dt);optionPage=controlsPage=false;DeleteFileW(iniPath());}
 // A new press casts: 20 cm to the right and 10 cm up is 280 counts right and 140 up. The stick walks where the head looks.
 h.trigger=0;h.held=0;useHands(h,straightAhead,false,dt);h.trigger=1;useHands(h,straightAhead,false,dt);assert(input->buttons==1&&!input->dx&&!input->dy);
 for(int i=0;i<20;i++){h.right.m[0][3]+=.01f;h.right.m[1][3]+=.005f;useHands(h,straightAhead,false,dt);}
 assert(abs(input->dx-280)<=1&&abs(input->dy+140)<=1);
 {const float ahead[3]={0,0,-1};memcpy(seat,ahead,12);memcpy(nowAhead,ahead,12);memcpy(nowLook,ahead,12);}firstPerson=true;newView=0;input->dx=0;static BYTE* nobody;harry=&nobody;static float feet[3]={6,2.5f-eyeHeight,5};harryFeet=feet;
 h.trigger=0;h.ly=1;const Pose lookRight={{{0,0,-1,0},{0,1,0,0},{1,0,0,0}}};useHands(h,lookRight,false,dt);assert(!input->buttons&&input->keys[DIK_D]&&!input->keys[DIK_W]);
 useHands(h,lookRight,false,dt);assert(input->dx>0);{float across,up;h.rx=1;for(int i=0;i<91;i++)useHands(h,lookRight,false,dt);h.rx=0;cameraIs(across,up);assert(fabsf(across+1.05f)<.01f);}
 {Hands s=h;s.ly=.5f;useHands(s,lookRight,false,dt);const float pace=walkPart;s.ly=0;useHands(s,lookRight,false,dt);assert(pace<1&&walkPart==pace);for(int i=0;i<140;i++)useHands(s,lookRight,false,dt);assert(walkPart==1);} // his pace lasts until he stands
 firstPerson=false; // the game's camera is led to the right, too; a second of turning is 60 degrees
 useHands(Hands(),straightAhead,false,dt);assert(!input->keys[DIK_D]);centre=straightAhead;input->dx=input->dy=0;
 // Broom: pointing 0.3 to the right and 0.2 up moves Harry by that much, once, and the trigger does not draw.
 {Hands b={};b.tracked=1;b.right=straightAhead;b.right.m[0][2]=-.3f;b.right.m[1][2]=-.2f;b.trigger=1;broom=true;input->dx=input->dy=0;for(int i=0;i<90;i++)useHands(b,straightAhead,false,dt);
 assert(abs(input->dx-175)<6&&abs(input->dy+116)<6&&input->buttons==1);broom=false;useHands(Hands(),straightAhead,false,dt);input->dx=input->dy=0;}
 testPotions(dt);testPictures();
 {const float a[3]={1,0,0},look[3]={0,0,-1},b[3]={0,0,1},look2[3]={1,0,0};float r[3],f[3],sh[3],across,up,at[3]={5,2,7};viewFrame(a,look,at,r,f,sh);assert(near0(r[0],1)&&near0(f[2],-1)&&!sh[0]&&!sh[2]);
 {static float proj[16]={2,0,0,0, 0,3,0,0, .1f,.2f,1,1, 0,0,-1,0},view[16]={0,0,1,0, 0,1,0,0, -1,0,0,0, 7,-2,-5,1};float *wasP=projections,*wasC=cameras;projections=proj;cameras=view; // camera at 5 2 7, looking along x
 // an object at 9 3 6: 4 ahead, 1 up, 1 to the right of it
 const float clip[16]={0,0,0,0, 0,0,0,0, 0,0,0,0, 1*2+4*.1f,1*3+4*.2f,3,4};float w[3];objectPlace(clip,w);assert(near0(w[0],9)&&near0(w[1],3)&&near0(w[2],6));projections=wasP;cameras=wasC;}
 assert(!playerQuit(mainMenu,true));quitAsked=true;assert(!playerQuit(1,true)&&!playerQuit(mainMenu,false)&&playerQuit(mainMenu,true)&&!playerQuit(mainMenu,true)); // only after Save and Quit, once
 // First person: Harry's eyes 1 m to the right, 0.5 up and 2 m ahead of the camera, which looks along -z.
 firstPerson=true;newView=1;viewFrame(a,look,at,r,f,sh);newView=0;assert(near0(sh[0],1)&&near0(sh[1],.5f)&&near0(sh[2],2));
 viewFrame(b,look2,at,r,f,sh);cameraIs(across,up);assert(near0(r[0],1)&&near0(f[2],-1)&&near0(sh[0],1)&&near0(sh[2],2)&&near0(across,1.5707963f)&&near0(up,0)); // the game's camera swings to the right: the view stays
 turnSeat(1.5707963f);viewFrame(b,look2,at,r,f,sh);cameraIs(across,up);assert(near0(f[0],1)&&near0(r[2],1)&&near0(across,0));                                       // the player follows
 {static BYTE him[0x3AA8],model[8],drawn[0x2C],state[0xBC];static BYTE* who=him;harry=&who;*(BYTE**)(him+0x100)=model;*(BYTE**)(model+4)=drawn;*(BYTE**)(drawn+0x28)=state; // the smooth place wins
 float* mid=(float*)(state+0xB0);mid[0]=6.1f;mid[1]=feet[1]+bodyMiddle;mid[2]=5;auto again=[&]{firstPerson=false;viewFrame(b,look2,at,r,f,sh);firstPerson=true;viewFrame(b,look2,at,r,f,sh);};
 turnSeat(-1.5707963f);
 pictureTime();Sleep(30);{const float s=pictureTime();assert(s>.025f&&s<=.1f);}
 // In the picture in which he goes through a door that leads elsewhere, the smooth place is still on the other side: the eyes are where it will be.
 {again();float way0[3],stood[3];memcpy(way0,seat,12);memcpy(stood,feet,12);const float g=ground,m[16]={0,0,-1,0,0,1,0,0,1,0,0,0,300,-40,9,1};goThrough(m);feet[0]=stood[2]+300;feet[1]-=40;feet[2]=9-stood[0];
  viewFrame(b,look2,at,r,f,sh);assert(near0(nowEyes[0],mid[2]+300)&&near0(nowEyes[1],g-40+eyeHeight+lift)&&near0(nowEyes[2],9-mid[0]));memcpy(feet,stood,12);memcpy(seat,way0,12);ground=g;memset(way,0,64);}
 // The body bobs, the eyes do not. A stair of 7 cm is taken in small steps, never too far, and a jump to another place at once.
 {again();const float was=nowEyes[1];mid[1]+=.03f;frameNo++;again();assert(near0(nowEyes[1],was));mid[1]-=.03f;frameNo--;
  float now=0,speed=0,most=0;for(int i=0;i<40;i++){const float then=now;follow(now,speed,.07f,dt);most=max(most,now-then);assert(now>=then&&now<.0701f);}assert(most<.007f&&now>.069f);follow(now,speed,3,dt);assert(now==3&&!speed);}
 // A door that leads to a place 40 m down and turned by 90 degrees: the way the player sits and the height of the eyes go along, and so does the game's camera.
 for(auto c:throughCalls){float was[3];memcpy(was,seat,12);seat[0]=1;seat[2]=0;const float g=ground,m[16]={0,0,-1,0,0,1,0,0,1,0,0,0,300,-40,9,1};cameraMoved=nullptr;((void(__stdcall*)(const float*))(c-4))(m);assert(cameraMoved==m&&near0(seat[0],0)&&near0(seat[2],-1)&&near0(ground,g-40));ground=g;memcpy(seat,was,12);}
 // after a talk the way the game's camera looks, after a pause as before
 {static BYTE manager[0x614],*m=manager;static DWORD kind;*(DWORD**)(manager+0x610)=&kind;static DWORD player;static BYTE skips,chapter,loaded,codec[8],*codecNow=codec;video=&player;videoSkips=&skips;decoder=&codecNow;chapterSkips=&chapter;chapterLoaded=&loaded;BYTE** was=cameraManager;cameraManager=&m;auto show=[&](DWORD k){kind=k;scenes=1;onScreen();};
 show(menuCamera);again();assert(near0(f[2],-1));show(railCamera);show(menuCamera);again();assert(near0(f[0],1));for(int i=0;i<settling;i++)show(0x82B63C);assert(!newView);turnSeat(-1.5707963f);
  // The fixed camera of a duel is a film, that of the Reparo lesson is play: the player looks where Harry does, not where it does.
  static DWORD phase=1;duelPhase=&phase;kind=staticCamera;scenes=1;assert(onScreen()&&!firstPerson&&newView);phase=0;scenes=1;assert(!onScreen()&&firstPerson&&fixedCamera);
  *(float*)(him+facingOffset)=-1;viewFrame(b,look2,at,r,f,sh);assert(near0(seat[0],-1)&&near0(seat[2],0));*(float*)(him+facingOffset)=0;
 {float* stands=(float*)(him+0x40);stands[0]=70;stands[1]=30;stands[2]=-9;viewFrame(b,look2,at,r,f,sh);assert(near0(nowEyes[0],70)&&near0(nowEyes[1],30+eyeHeight+lift)&&near0(nowEyes[2],-9));} // beside such a camera the eyes are where he is
 show(0x82B63C);assert(!fixedCamera);again();for(int i=0;i<settling;i++)show(0x82B63C);assert(!newView);turnSeat(-1.5707963f);
  // A video in the middle of play goes on the screen and can be skipped, walking on cannot.
  show(0x82B63C);assert(!canSkip&&!skips);player=1;kind=0x82B63C;scenes=1;assert(onScreen()&&canSkip&&skips);player=0;for(int i=0;i<settling;i++)show(0x82B63C);assert(!canSkip&&!newView);
  codec[4]=1;kind=0x82B63C;scenes=1;assert(onScreen()&&!canSkip);loaded=1;show(0x82B63C);assert(canSkip&&chapterFilm);skipScene(false);assert(!chapter);skipScene(true);assert(chapter);codec[4]=0;for(int i=0;i<settling;i++)show(0x82B63C);assert(!canSkip&&!newView);skipScene(true);assert(!chapter);skipScene(false);cameraManager=was;scenes=0;
  // A talk of three lines: one press ends all of them, each only once it is spoken; without a talk nothing is called.
  static int ended;struct Table{static void __fastcall next(BYTE* t,int){ended++;*(int*)(t+0x74)=4;}};static void* table[4]={0,0,0,(void*)Table::next};static BYTE lines[0x80],*now=lines;*(void***)lines=table;talkTable=table;talk=&now;
  auto line=[](bool press){*(int*)(lines+0x74)=3;skipScene(press);skipScene(false);};talking=false;line(true);assert(!ended);skipScene(true);talking=true;*(int*)(lines+0x74)=3;skipScene(true);line(false);assert(!ended);line(true);assert(ended==1);line(false);assert(ended==2);now=nullptr;skipScene(false);talking=false;line(false);talking=true;now=lines;line(false);assert(ended==2);talking=false;
  // A skipped scene takes its recording along, but only once it plays; a scene that is watched keeps it, and so does what is not a recording.
  static int stopped;struct Sound{static void __fastcall stop(BYTE* s,int){stopped++;*(DWORD*)(s+0x2C)=0;}};static void* sounds[10];sounds[9]=(void*)Sound::stop;static BYTE sound[0x30],*soundNow=sound,play[0x24],*playNow=play;static __int64 clock;
  *(void***)sound=sounds;sceneSound=&soundNow;scenePlayer=&playNow;clockSeen=&clock;cameraManager=&m;kind=sceneCamera;*(DWORD*)(sound+0x2C)=7;*(DWORD*)(play+0x20)=5;rushing=true;rush();assert(!stopped);soundTable=sounds;
  rushing=false;assert(!rush()&&!stopped);rushing=true;*(DWORD*)(play+0x20)=4;rush();assert(!stopped);*(DWORD*)(play+0x20)=5;rush();rush();assert(stopped==1&&rushing);*(DWORD*)(sound+0x2C)=8;kind=0x82B63C;assert(!rush()&&!rushing&&stopped==1);cameraManager=was;}
 turnedBody=nullptr;*(float*)(him+facingOffset+8)=1;turnHarry(1.5707963f);assert(!turnedBody);him[bodyOffset+0x2C0]=1;
  {BYTE* kind=kinds[0];kinds[0]=nullptr;turnHarry(1.5707963f);assert(!turnedBody);kinds[0]=kind;} // no longer Harry
  turnHarry(1.5707963f);assert(turnedBody==him+bodyOffset&&near0(turnedTo,1.5707963f));turnedBody=nullptr;turnHarry(3.1415927f);assert(!turnedBody); // looks along -z: right of it is +x; he faces +z already
 // Pulling the trigger alone turns him to the view, though his back is to it.
 {Hands t={};t.tracked=1;t.right=straightAhead;useHands(t,straightAhead,false,dt);assert(!turnedBody);t.trigger=1;useHands(t,straightAhead,false,dt);assert(turnedBody&&near0(fabsf(turnedTo),3.1415927f));*(int*)(him+0x20E8)=2;*(int*)(him+0x20E4)=3;useHands(t,straightAhead,false,dt);assert(input->buttons==1);
 t.trigger=0;useHands(t,straightAhead,false,dt);assert(input->buttons==2);*(int*)(him+0x20E4)=0;useHands(t,straightAhead,false,dt);assert(!input->buttons);turnedBody=nullptr;} // what floats comes down with the trigger let go
 // It goes where the wand points, 15 times as far out as the hand, at 6 m/s at most. The stick pushes it as well, 7 m at most, and Harry stands still.
 // The hand cannot throw it while the trigger is held. Let go in a swing it flies: the game sees the button down and a way up; let go at rest, or in the first 2 s after it was lifted, it comes down.
 {static BYTE thing[0x400],shape[0x50],lump[0x30],kind[0x1D];static DWORD made[4]={0,0,0x60,0};kind[0x1C]=1;*(DWORD**)(kind+0x10)=made;kinds[1]=kind;*(DWORD*)(thing+0x50)=1;*(DWORD*)(thing+0x60+0x2C0)=1;*(BYTE**)(thing+0x60+0x148)=shape;*(BYTE**)(shape+0x4C)=lump;*(BYTE**)(him+0x2170)=thing;float* p=(float*)(lump+0x10);const float side[2]={-seat[2],seat[0]};
 auto at=[&](float ahead,float right,const float* q){return fabsf(q[0]-nowEyes[0]-ahead*seat[0]-right*side[0])<.01f&&fabsf(q[1]-nowEyes[2]-ahead*seat[2]-right*side[1])<.01f;};
 p[0]=nowEyes[0]+3*seat[0];p[2]=nowEyes[2]+3*seat[2];*(int*)(him+0x20E4)=3;stepWorld=(void*)oneStep;
 Hands t={};t.tracked=1;t.trigger=1;t.right=straightAhead;useHands(t,straightAhead,false,dt);assert(leading&&at(3,0,leadTo));stepSlowly(nullptr);assert(near0(p[4],0)&&near0(p[6],0));
 t.right.m[2][3]=-.1f;useHands(t,straightAhead,false,dt);assert(at(4.6f,0,leadTo));stepSlowly(nullptr);assert(near0(p[4]*seat[0]+p[6]*seat[2],6)&&!p[5]);
 Pose& r=t.right;r.m[0][0]=r.m[2][2]=0;r.m[0][2]=-1;r.m[2][0]=1;useHands(t,straightAhead,false,dt);assert(at(.1f,4.5f,leadTo));
 t.ly=1;for(int i=0;i<180;i++)useHands(t,straightAhead,false,dt);assert(at(.1f,7,leadTo)&&!input->keys[DIK_W]&&!input->keys[DIK_S]&&!input->keys[DIK_A]&&!input->keys[DIK_D]);t.ly=0;
 auto letGo=[&](float speed,float before){int thrown=0;*(int*)(him+0x20E4)=0;t.trigger=1;useHands(t,straightAhead,false,dt);*(int*)(him+0x20E4)=3;input->dy=0;for(int i=0;i<(int)(before/dt);i++){r.m[1][3]+=speed*dt;useHands(t,straightAhead,false,dt);}assert(!input->dy);
  t.trigger=0;for(int i=0;i<60;i++){useHands(t,straightAhead,false,dt);thrown+=input->buttons==1;}assert(input->buttons==2);return thrown?(int)-input->dy:0;};
 {p[0]+=3*side[0];p[2]+=3*side[1];const int flies=letGo(1.5f,2.1f);assert(fabsf(sinf(turnedTo-atan2f(p[0]-nowEyes[0],p[2]-nowEyes[2])))<.01f&&flies>300&&flies<450&&!letGo(.5f,2.1f)&&!letGo(1.5f,1.9f));}kind[0x1C]=0xFF;t.trigger=1;useHands(t,straightAhead,false,dt);assert(!leading); // a thing without a body
 *(int*)(him+0x20E4)=0;useHands(t,straightAhead,false,dt);assert(!leading);useHands(Hands(),straightAhead,false,dt);input->dx=input->dy=0;turnedBody=nullptr;*(BYTE**)(him+0x2170)=nullptr;}
 // Reparo: with the first circle of the hand, slow and the other way round here, the game gets steady ones clockwise and the button stays down; they end when the hand rests or lets go.
 {fixedCamera=true;Hands t={};t.tracked=1;t.right=straightAhead;float x=0,y=0,turned=0,last=9;int down=0,late=0;input->dx=input->dy=0;auto draw=[&](float seconds,bool moves){static float at;for(int i=0;i<(int)(seconds/dt);i++){if(moves)at-=dt*4.5f;t.right.m[0][3]=.1f*cosf(at);t.right.m[1][3]=.1f*sinf(-at);
  useHands(t,straightAhead,false,dt);down+=input->buttons&1;const float dx=input->dx-x,dy=input->dy-y;x+=dx;y+=dy;late=dx||dy?0:late+1;if(hypotf(dx,dy)<12)continue;const float way=atan2f(dy,dx);if(last<9)turned+=atan2f(sinf(way-last),cosf(way-last));last=way;}};
  t.trigger=1;draw(1.5f,true);turned=0;draw(4,true);assert(turned>25&&turned<36&&down==(int)(1.5f/dt)+(int)(4/dt));draw(1.5f,false);assert(late>30);draw(1.5f,true);draw(.1f,true);t.trigger=0;draw(.1f,false);assert(late>5&&!(input->buttons&1));fixedCamera=false; // and nothing tries to lead that camera
  useHands(Hands(),straightAhead,false,dt);input->dx=input->dy=0;turnedBody=nullptr;}
 // In a duel the game keeps him turned to his opponent and at its own pace, and each grip makes him leap to its side.
 {Hands d={};d.tracked=1;d.right=straightAhead;d.held=Sprint|Grab;float was[3];memcpy(was,nowAhead,12);memcpy(nowAhead,seat,12);*(DWORD*)(him+0x1630)=0x480000;d.lx=1;useHands(d,straightAhead,false,dt);const bool e=input->keys[DIK_E]&&!input->keys[DIK_Q];d.held=Sprint|Previous;useHands(d,straightAhead,false,dt);
 assert(!turnedBody&&walkPart==1&&e&&input->keys[DIK_Q]&&!input->keys[DIK_E]&&!input->keys[DIK_LSHIFT]);
 // Held by a spell: seven turns of the arm free him, however slowly. With the trigger let go, or caught again, the game's own count stands.
 {float& f=*(float*)(him+0x3AA4);d.trigger=1;int turns=0;while(f<1&&turns<99){f+=.05f;useHands(d,straightAhead,false,dt);for(int i=0;i<25;i++){f=max(0.f,f-.012f);if(i<24||f<.9f)useHands(d,straightAhead,false,dt);}turns++;}assert(turns==7&&f>1);
  f=0;useHands(d,straightAhead,false,dt);assert(f==0);f=.004f;useHands(d,straightAhead,false,dt);assert(f==.004f);d.trigger=0;f=.5f;useHands(d,straightAhead,false,dt);f=.4f;useHands(d,straightAhead,false,dt);assert(f==.4f);f=0;}
 // A click is a click, a trigger held still charges, and gestures leave the button alone. The first circle, however slow, brings one for the game: 180 counts on from where the hand is.
 {auto pull=[&](float seconds,float wide,float high,float turn,float rest){int down=0,n=(int)(seconds/dt);LONG least=0,most=0;d.held=0;d.trigger=1;input->dx=0;
   for(int i=0;i<n;i++){const float a=6.2832f*max(0.f,i*dt-rest)/turn;d.right.m[0][3]=wide*sinf(a);d.right.m[1][3]=high*cosf(a);useHands(d,straightAhead,false,dt);down+=input->buttons&1;least=min(least,input->dx);most=max(most,input->dx);}
   d.trigger=0;int after=0;for(int i=0;i<200;i++){useHands(d,straightAhead,false,dt);after+=input->buttons&1;least=min(least,input->dx);}return std::array<int,4>{down,after,(int)most,(int)-least};};
  auto click=pull(.15f,0,0,1,0),still=pull(1.5f,0,0,1,0),circle=pull(1.2f,.07f,.07f,1.2f,0),slow=pull(2.6f,.1f,.1f,2.5f,0),flat=pull(2,.15f,.02f,1,0),flick=pull(.2f,.3f,.3f,1.2f,0),late=pull(2,.1f,.1f,1.2f,.6f);const int tenth=(int)(.1f/dt);
  assert(!click[0]&&abs(click[1]-tenth)<2&&abs(still[0]-(int)(1.2f/dt))<4&&!still[1]&&!flick[0]&&flick[1]);
  assert(!circle[0]&&!circle[1]&&circle[2]>135&&circle[3]>250&&!slow[0]&&!slow[1]&&slow[3]>300&&!flat[0]&&!flat[1]&&flat[3]<330);
  assert(late[0]>10&&late[0]<1.7f/dt&&!late[1]&&late[3]>300); // rested first: the charged Stupefy goes, then the circle comes
  *(int*)(him+0x3A74)=5;auto held=pull(.2f,.07f,.07f,1.2f,0);assert(held[0]>10&&!held[1]);*(int*)(him+0x3A74)=0;d.trigger=0;d.right=straightAhead;} // held by a spell the button stays down, as before
 *(DWORD*)(him+0x1630)=0;d.held=Grab;useHands(d,straightAhead,false,dt);assert(turnedBody&&!input->keys[DIK_Q]&&!input->keys[DIK_E]);turnedBody=nullptr;useHands(Hands(),straightAhead,false,dt);input->dx=input->dy=0;memcpy(nowAhead,was,12);}
 int hand,ron,b1,b2;
 // Whose a part is: of three things in sight the one nearest to his middle is he, somebody 0.4 m away is not; the next frame starts from the front of the memory again.
 {static BYTE things[3][0x2F0];static DWORD end;partsEnd=&end;auto pass=[&](DWORD at,int n,float x){end=at;float* p=(float*)(things[n]+0x2E0);p[0]=x;p[1]=feet[1]+.7f;p[2]=feet[2];assert(passThing(things[n])==things[n]+0x350);};
 frameNo++;pass(100,0,feet[0]+.4f);pass(200,1,feet[0]+.1f);pass(300,2,feet[0]+3);assert(!harrysPart((void*)199)&&harrysPart((void*)200)&&harrysPart((void*)299)&&!harrysPart((void*)300)&&!harrysPart((void*)50));
 frameNo++;pass(80,2,feet[0]+3);pass(120,0,feet[0]+.6f);assert(ownersCount==2&&!harrysPart((void*)130));
 frameNo++;feet[1]-=1.9f;pass(140,1,feet[0]);feet[1]+=1.9f;ownersCount=0;pass(150,1,feet[0]);assert(harrysPart((void*)150));frameNo-=3;}
 viewFrame(a,look,at,r,f,sh);assert(near0(sh[0],1.1f)&&near0(sh[1],.5f)&&near0(sh[2],2));
 // The wand's tip is 0.32 m ahead of the right controller, which is 0.2 to the right of the eyes, 0.3 below and 0.4 ahead; the left hand mirrors it.
 {static float points[2][16]={{-.65f},{-.45f}};static BYTE mesh[0x30];*(DWORD*)(mesh+8)=0x39102;*(WORD*)(mesh+0x26)=2;*(float**)(mesh+0x28)=points[0];*(float**)(mesh+0x2C)=points[2];assert(handOf(mesh,&b1)==0);
 points[1][0]=.45f;assert(handOf(mesh,&b2)==-1);points[0][0]=.65f;assert(handOf(mesh,&ron)==1);*(WORD*)(mesh+0x26)=3;for(int i=0;i<20;i++)handOf(mesh,points[0]+i);assert(handOf(mesh,&b1)==0&&handOf(mesh,&b2)==-1&&handOf(mesh,&ron)==1&&handOf(mesh,&hand)==-1); // the last ones: a mixed up entry
  // The right hand with the left one's vertices is still the right one while the left hand is there, too, whichever is drawn first; a hand alone goes by its vertices.
  {*(WORD*)(mesh+0x26)=2;const BYTE two[2][4]={{2,2,3},{2,4,5}};auto give=[&](float x){points[0][0]=x;points[1][0]=x*.7f;};frameNo+=200;
  give(-.65f);assert(handOf(mesh,two[1])==0);give(.65f);assert(handOf(mesh,two[0])==1&&handOf(mesh,two[1])==0&&handOf(mesh,two[0])==1);
  *(WORD*)(mesh+0x26)=3;assert(handOf(mesh,two[1])==0);*(WORD*)(mesh+0x26)=2;frameNo+=200;assert(handOf(mesh,two[1])==1);frameNo-=400;}
 for(int side=0;side<2;side++){handPose[side]=straightAhead;Pose& p=handPose[side];p.m[0][3]=.2f;p.m[1][3]=-.3f;p.m[2][3]=-.4f;float m[12];handBone(side,m);const float tip[4]={side?.6469f:-.6469f,.6418f,.2248f,1},want[3]={nowEyes[0]+.2f,nowEyes[1]-.3f,nowEyes[2]-.722f};
 for(int i=0;i<3;i++)assert(fabsf(dot(m+i*4,tip)+m[i*4+3]-want[i])<.002f);}
 // The game gets the wrist that holds it, seen from Harry, who faces +x: his eyes count from where his feet are now, 0.1 beside the smooth place. Nobody else gets it.
 float* stands=(float*)(him+0x10);stands[2]=-1;stands[5]=1;stands[8]=1;stands[10]=0;memcpy(stands+12,feet,12);static BYTE *placed;static float given[16];static bool wasOn;wasOn=stereoOn;stereoOn=handSeen[0]=true;
 auto place=[&](BYTE* who,float* m){((void(__cdecl*)(PlaceWandFn,BYTE*,float*))wand)([](BYTE* w,float* g)->bool{placed=w;memcpy(given,g,64);return true;},who,m);assert(placed==who);};
 float m[16]={7};place(who+4,m);assert(given[0]==7&&!given[12]);place(who,m);
 // Its light follows the hand in every frame: one half way between two steps goes to the tip, one 5 cm beside it stays.
 {static DWORD noView[0x3B0/4];BYTE seenBy[0x94];*(void**)(seenBy+0x90)=noView;const float x=handPose[0].m[0][3];handPose[0].m[0][3]=x+.1f;place(who,m);handPose[0].m[0][3]=x+.15f;headCamera=true;
 for(int beside=0;beside<2;beside++){float g[16]={};for(int i=0;i<3;i++)g[12+i]=(tipWas[0][i]+tipWas[1][i])/2+(i==1?beside*.05f:0);const float stays=g[12];pullLess(seenBy,g);float b[12],tip[3];handBone(0,b);tipOf(b,tip);assert(near0(g[12],beside?stays:tip[0])&&!near0(stays,tip[0]));}
 headCamera=false;handPose[0].m[0][3]=x;place(who,m);}
 stereoOn=wasOn;handSeen[0]=false;
 const float tip[3]={-.6469f-wrist[3][0],.6418f-wrist[3][1],.2248f-wrist[3][2]},want[3]={feet[0]+.2f,feet[1]+eyeHeight+lift-.3f,feet[2]-.722f};float at[3]; // the tip as the wrist sees it, then as Harry does, then in the world
 for(int i=0;i<3;i++)at[i]=given[12+i]+dot(tip,wrist[0])*given[i]+dot(tip,wrist[1])*given[4+i]+dot(tip,wrist[2])*given[8+i];
 for(int i=0;i<3;i++)assert(fabsf(at[0]*stands[i]+at[1]*stands[4+i]+at[2]*stands[8+i]+stands[12+i]-want[i])<.003f);}}firstPerson=false;}
 // Head pose maths: seen from a centre that is turned and moved, the head is straight ahead at that place, and tilting it does not tilt the centre.
 const Pose turned={{{0,0,-1,3},{0,1,0,1},{1,0,0,2}}},tilt={{{1,0,0,0},{0,.8f,-.6f,0},{0,.6f,.8f,0}}};Pose back=times(inverse(turned),turned),lev=levelled(times(turned,tilt));
 for(int i=0;i<3;i++)for(int k=0;k<4;k++)assert(near0(back.m[i][k],straightAhead.m[i][k])&&near0(lev.m[i][k],turned.m[i][k]));
 // Fog 10 m to 80 m from the game's camera: a point 4 m to its right is 4 m from the turned head. A matrix that is not about depth stays.
 memcpy(gameMatrix,atRight,64);aimEye(right90);memcpy(camera,straight,sizeof(straight));aimEye(right90);eyeMatrix(gameMatrix,sentMatrix);
 float fog[16]={0,0,0,0, 0,0,0,0, .02f,0,0,0, -.1f,1,0,0},notFog[16]={1,0,0,0, 0,1,0,0, 0,0,0,0, 3,0,0,0};
 fogDepth(fog);assert(near0(fog[12],-.02f)&&near0(fog[0],.02f)&&near0(fog[8],0)&&fog[13]==1);fogDepth(notFog);assert(notFog[0]==1&&notFog[5]==1&&notFog[12]==3);
 // The scene made for a head 1 m to the right that looks right: a point 5 m to the right of the game's camera is 4 m ahead there, and 5 m ahead of an eye turned at that camera's own place.
 {const float moved[16]={0,0,1,0, 0,1,0,0, 1,0,0,0, 0,0,-1,1},four[16]={2,0,0,0, 0,3,0,0, 0,0,1,1, 0,0,4,4};float was[16];memcpy(was,camera,64);ownCamera=cameraOf(straight);headCamera=true;memcpy(camera,moved,64);aimEye(right90);eyeMatrix(four,out);assert(near0(out[12],0)&&near0(out[15],5));headCamera=false;memcpy(camera,was,64);}
 // Culling: gets the head's direction for the time of the call only, and only for the scene.
 static float cam[0x240/4];float* dir=cam+0x1C0/4;cam[0x1A0/4]=1;cam[0x1B4/4]=1;dir[2]=-1;cam[0x1E0/4]=.5f;
 origFrustum=seeFrustum;static float blur[2]={1,1};blurs[0]=blur;blurs[1]=blur+1;
 eyePose[0]=right90;stereoOn=true;makeFrustum((BYTE*)cam);
 assert(near0(seen[0],1)&&near0(seen[2],0)&&angle>.785f&&cam[0xD0/4]==angle&&dir[2]==-1&&dir[0]==0&&cam[4]==0&&ownCamera.right[0]==1&&headCamera&&cam[0x1E0/4]==angle&&near0(cam[0x1E8/4]*tanf(cam[0x1E4/4]),tanf(angle))&&near0(ownWide,tanf(.5f)));for(BYTE* read:angleReads)assert(near0(((float(*)())read)(),.5f)); // the camera itself is as wide as the head's now // the view matrix and the width stay the head's, the game's own are remembered
 // Glows and smoke are seen from the head's place, what is seen by another view is not; the pull towards the viewer is half as long 1 m away, and whole from 2 m on.
 assert(!blur[0]&&!blur[1]);{BYTE *v=(BYTE*)cam-0x180,*got;float x=7;headPlace[1]=1.6f;headPlace[2]=9;got=readPlace(v,x);assert(x==headPlace[0]&&got!=v+0x180&&*(float*)(got+0x194)==1.6f&&*(float*)(got+0x198)==9);
  BYTE seenBy[0x94];*(BYTE**)(seenBy+0x90)=v;float m[16]={};
  for(int away=1;away<4;away+=2){for(int i=0;i<3;i++){m[i*5]=1;m[12+i]=headPlace[i]+(i==2?away:0);}pullLess(seenBy,m);assert(m[0]==1&&m[5]==1&&near0(m[10],away==1?.5f:1));}
  // A star in the corner of the game's own picture goes to that corner of the panel, whichever way the head looks; other sparks stay where they are.
  {static float* went;BYTE type[0x24]={},of[0x88]={};*(DWORD*)(type+0x20)=0x80000;*(BYTE**)(of+0x84)=type;auto was=sparks;const Camera own=ownCamera;ownCamera={{1,0,0},{0,0,-1},{5,1,2}};
   sparks=[](BYTE*,BYTE*,float** p,DWORD,BYTE*,DWORD){went=p[1];};alignas(16) float star[16]={1,0,0,0, 0,1,0,0, 0,0,1,0, 5+2.2f,1-1.3f,2-3.91f,1};float* two[2]={star,star};
   const float side[3][3]={{0,0,1},{0,1,0},{1,0,0}};memcpy(headAxes,side,36);const float k=panelHalf/ownWide;sparksInView(seenBy,nullptr,two,2,of,0);
   assert(went!=star&&near0(went[12],headPlace[0]+3.91f)&&near0(went[13],headPlace[1]-1.3f*k)&&near0(went[14],headPlace[2]+2.2f*k)&&star[12]==7.2f);
    alignas(16) float other[16];memcpy(other,star,64);other[12]=5-1.8f;two[1]=other;sparksInView(seenBy,nullptr,two,2,of,0);assert(went!=other&&near0(went[14],headPlace[2]-1.8f*k));two[1]=star;
   *(DWORD*)(type+0x20)=0;sparksInView(seenBy,nullptr,two,2,of,0);assert(went==star);*(DWORD*)(type+0x20)=0x80000;star[14]=-6;sparksInView(seenBy,nullptr,two,2,of,0);assert(went==star);sparks=was;ownCamera=own;}
  cam[0x22C/4]=1;x=7;got=readPlace(v,x);assert(got==v+0x180&&x==7);m[14]=headPlace[2];pullLess(seenBy,m);assert(near0(m[10],1));}
 // The rooms to draw are looked for from the head, only in the player's view, and the game's own place is put back.
 {static BYTE v[3*0x3C0];static float at[2];*(DWORD*)(v+8)=2;v[0x3C0]=v[0x780]=1;*(DWORD*)(v+0x3BC)=1;*(float*)(v+0x320)=5;*(float*)(v+0x6E0)=6;
  rooms=[](void*,int,BYTE* w,void*){at[0]=*(float*)(w+0x320);at[1]=*(float*)(w+0x6E0);return 0;};roomsFromHead(nullptr,0,v,nullptr);assert(at[0]==5&&at[1]==headPlace[0]&&headPlace[0]!=6&&*(float*)(v+0x6E0)==6);
  headCamera=false;roomsFromHead(nullptr,0,v,nullptr);assert(at[1]==6);headCamera=true;}
 // The glow is made from the whole picture, and code that is not the expected one stays as it is.
 assert(copyShape[0]==0xF3&&*(const float**)(copyShape+4)==wideShape&&!copyWhole(copyShape));
 cam[0x1E0/4]=.5f;makeFrustum((BYTE*)cam);assert(seen[2]==-1&&angle==.5f);stereoOn=false;
 // Someone else overwrites our Reset hook: the log must name them.
 void** slot=*(void***)dev+16;DWORD old;assert(VirtualProtect(slot,4,PAGE_EXECUTE_READWRITE,&old));*slot=(void*)origReset;
 dev->Present(nullptr,nullptr,nullptr,nullptr);
 sprintf_s(want,"frame 4: Reset slot now points to %s+0x",dll);assert(fileHas(L"HP6VR.log",want));
 dev->Release();d3d->Release();

 __try{*(volatile int*)16=1;}__except(EXCEPTION_EXECUTE_HANDLER){}
 assert(fileHas(L"HP6VR-crash.txt","exception 0xC0000005 at hooktest.exe+0x")&&fileHas(L"HP6VR-crash.txt","(address 0x10) frame 5"));
 puts("hooktest: ok");return 0;
}
