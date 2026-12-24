// SteamVR. Each eye's finished picture goes to SteamVR as the Vulkan image DXVK keeps it in. Without a headset, SteamVR or DXVK
// the game stays on the flat screen.
// Credit: that DXVK's public interop interfaces are the way, and that WaitGetPoses has to run under DXVK's queue lock, comes from
// the documents of OBVR (github.com/Naragorn/OBVR). No code taken. The 2D screen works as in HP2VR.
#include "openvr.h"
struct VkImageInfo{DWORD type=14;void* next=nullptr;DWORD flags=0,imageType=0,format=0,width=0,height=0,depth=0,mips=0,layers=0,samples=0,tiling=0,usage=0,sharing=0,families=0;const DWORD* family=nullptr;DWORD layout=0;};
struct VkRange{DWORD aspect=1,mip=0,mips=1,layer=0,layers=1;};
MIDL_INTERFACE("d56344f5-8d35-46fd-806d-94c351b472c1") DxvkTexture:public IUnknown{public:virtual HRESULT STDMETHODCALLTYPE GetVulkanImageInfo(UINT64* image,DWORD* layout,VkImageInfo* info)=0;};
MIDL_INTERFACE("2eaa4b89-0107-4bdb-87f7-0f541c493ce0") DxvkDevice:public IUnknown{public:
 virtual void STDMETHODCALLTYPE GetVulkanHandles(VkInstance_T**,VkPhysicalDevice_T**,VkDevice_T**)=0;
 virtual void STDMETHODCALLTYPE GetSubmissionQueue(VkQueue_T**,uint32_t* index,uint32_t* family)=0;
 virtual void STDMETHODCALLTYPE TransitionTextureLayout(DxvkTexture*,const VkRange*,DWORD from,DWORD to)=0;
 virtual void STDMETHODCALLTYPE FlushRenderingCommands()=0;
 virtual void STDMETHODCALLTYPE LockSubmissionQueue()=0;
 virtual void STDMETHODCALLTYPE ReleaseSubmissionQueue()=0;
};
static vr::IVRCompositor* compositor;static vr::IVROverlay* overlays; // all set, or all null: flat screen
static DxvkDevice* dxvk;static vr::VROverlayHandle_t screen,controls,skipSign,potionSign,vignette,dot3d;static IDirect3DTexture9* black;
static vr::HmdMatrix34_t headNow;static Pose centre;static bool centred; // centre: where the head was, level, when the player last centred the view
static vr::VRTextureBounds_t eyeBounds[2];
static vr::VRTextureBounds_t eyePart(const float* r){return{.5f+r[0]/(2*eyeTanX),.5f-(r[3]-eyeRise)/(2*eyeTanY),.5f+r[1]/(2*eyeTanX),.5f-(r[2]-eyeRise)/(2*eyeTanY)};} // r: how far the eye sees left, right, down, up; left and down negative
static const float screenAway=2,screenWide=2.3f; // the 2D screen, metres, as in HP2VR
// The game steps its logic 25 times a second and draws in between, half as often as the monitor refreshes. Nothing waits between
// two pictures: three come at once, then a gap. The headset does wait, so the game gets the headset's time per picture, a little
// less: the game catches up by itself, too long a time would leave the headset without a picture now and then.
static __int64* drawTime=(__int64*)0xD64570;     // ms per picture, 16 bits after the point
static float headsetHz,spacing=.8f;
static float headsetWait;        // ms the last frame waited for the headset
// Menus, cutscenes, loading and videos: the whole picture goes on a screen in the room. The camera in use tells them apart.
static BYTE** cameraManager=(BYTE**)0xFCADD4;    // +610h: the camera in use
// shortcut: a loading screen with something in perspective would count as the world; none was seen.
static const DWORD cutsceneCamera=0xCF7CE0,menuCamera=0x838DEC; // an object of its own, and the table every menu camera starts with
// Camera kinds. The last four are HybridSplineCamera, HybridStaticCamera, HybridQuidditchCamera and HybridPotionsCameraCoordinator in the game.
static const DWORD sceneCamera=0x82726C,railCamera=0x835C6C,staticCamera=0x838EBC,broomCamera=0x835B88,potionCamera=0x832FCC; // scene played in the level (before the first flight); shot on a rail; before and after a duel, and the Reparo lesson; flight; cauldron
static const DWORD* duelPhase=(DWORD*)0xD610D4; // 0: no duel. 1 and 2 before a round, 3 fighting, 4 and 5 one side is down, 0Bh over
static bool broom;
// A video in the middle of play leaves the walking camera in use. Most videos cannot be skipped; with this byte set the confirm button ends any of them.
static const DWORD* video=(DWORD*)0xFCAED4;static BYTE* videoSkips=(BYTE*)0x86E40C;static bool canSkip,talking,acting; // video: its player, null when none runs
// The video behind which a chapter loads has a player of its own. All players share one decoder: +4 is not null while it runs. The byte is a developers' switch
// that does more than allow the confirm button here, so it is on only while that button is down.
// Until the chapter is loaded the game ignores the button, so nothing is offered.
static BYTE** decoder=(BYTE**)0xFCADE0;static BYTE* chapterSkips=(BYTE*)0xCEF63D;static const BYTE* chapterLoaded=(BYTE*)0xCEF53F;static bool chapterFilm;
// Most talks cannot be skipped either. The one that has the camera: +74h is 3 while a line is spoken, and function 3 of its table ends that line as if it were
// over. Done to every line until the last, it leaves the level where the whole talk would have.
static BYTE** talk=(BYTE**)0xCF6348;static void** talkTable=(void**)0x827168;
// Scenes played in the level know no end to jump to. They are run through quickly: the game believes that a step of its logic more has passed since the last
// picture, it draws once per step, and only every eighth picture is shown: about nine times as fast. Everything happens as it would, on time for the level's script.
static __int64* clockSeen=(__int64*)0xFCD320;static const __int64 logicStep=40<<16; // when the game last looked at the clock: ms, 16 bits after the point
static bool rushing;
// A scene's speech is one recording that plays at its own pace, and as long as it plays the game begins no talk: it gives up after 15 s and marks the talk as
// done. After the Quidditch tryouts that talk is what brings Harry out from behind the portcullis. So the recording is stopped when its scene is skipped.
static BYTE** sceneSound=(BYTE**)0xD51BBC;static void** soundTable=(void**)0x842818;static BYTE** scenePlayer=(BYTE**)0xFCADDC; // +2Ch: what plays, 0 nothing; function 9 stops it. +20h: 4 waits for its recording, 5 plays
static DWORD cameraKind(){BYTE* m=*cameraManager;const DWORD* c=m?*(DWORD**)(m+0x610):nullptr;return c?*c:0;}
static bool rush(){ // true: this picture need not be shown
 if(rushing&&cameraKind()!=sceneCamera&&cameraKind()!=railCamera)rushing=false;if(!rushing)return false;
 if(BYTE* s=*sceneSound)if(*(void***)s==soundTable&&*(DWORD*)(s+0x2C)&&*(DWORD*)(*scenePlayer+0x20)==5)((void(__thiscall*)(void*))soundTable[9])(s);
 *clockSeen-=logicStep;return frameNo%8!=0;
}
static void skipScene(bool held){ // a button still down from before, when A may have started the talk, does not count
 *chapterSkips=chapterFilm&&held;
 static bool skipping,before;skipping=(talking||acting)&&(skipping||(held&&!before));before=held;
 if(skipping&&talking)if(BYTE* t=*talk)if(*(void***)t==talkTable&&*(int*)(t+0x74)==3)((void(__thiscall*)(void*))talkTable[3])(t);
 rushing=skipping&&acting;
}
// "Save and Quit" saves and goes back to the main menu, which is a level like the others. In the headset quitting is meant to end the
// game, so it is closed as soon as the played level is gone; the save was written long before. True once. A club that was entered from the
// main menu goes back there as well, but without that command.
static const DWORD *level=(DWORD*)0xD472DC,mainMenu=8;
static bool playerQuit(DWORD level,bool loading){
 if(!quitAsked||level!=mainMenu||!loading)return false;
 quitAsked=false;return true;
}
static void closeGame(IDirect3DDevice9* dev,const char* why){
 D3DDEVICE_CREATION_PARAMETERS p;note("frame %u: %s, the game closes",frameNo,why);if(SUCCEEDED(dev->GetCreationParameters(&p)))PostMessageW(p.hFocusWindow,WM_CLOSE,0,0);
}
static bool onScreen(){
 BYTE* m=*cameraManager;const DWORD* c=m?*(DWORD**)(m+0x610):nullptr;chapterFilm=!*video&&*decoder&&*(DWORD*)(*decoder+4);const bool film=*video||chapterFilm;if(film)*videoSkips=1;talking=!film&&(DWORD)c==cutsceneCamera;acting=!film&&scenes&&c&&(*c==sceneCamera||*c==railCamera);canSkip=*video||(chapterFilm&&*chapterLoaded)||talking||acting;
 bool flat=film||canSkip||!scenes||!c||*c==menuCamera||*c==sceneCamera||*c==railCamera||(*c==staticCamera&&*duelPhase);fixedCamera=!flat&&*c==staticCamera; // Harry casts in front of it in the lesson
 broom=!flat&&*c==broomCamera;potions=!flat&&*c==potionCamera;firstPerson=!flat&&!broom&&!potions; // the player wants everything but these two through Harry's eyes
 if(firstPerson)newView-=newView>0;else if(!scenes||!c||*c!=menuCamera)newView=settling;
 static DWORD last=9;const DWORD kind=film?1:!scenes?2:!c?0:(DWORD)c==cutsceneCamera?cutsceneCamera:*c;scenes=0;if(kind+flat!=last){last=kind+flat;note("frame %u: camera %lX, %s",frameNo,kind,flat?"2D screen":"stereo");}
#ifdef HP6VR_TEST
 if(input->vrStereo)return input->vrStereo==2; // 1: always stereo, 2: always the screen
#endif
 return flat;
}

static Pose times(const Pose& a,const Pose& b){
 Pose o;for(int i=0;i<3;i++)for(int k=0;k<4;k++)o.m[i][k]=a.m[i][0]*b.m[0][k]+a.m[i][1]*b.m[1][k]+a.m[i][2]*b.m[2][k]+(k==3?a.m[i][3]:0);
 return o;
}
static Pose inverse(const Pose& a){
 Pose o;for(int i=0;i<3;i++){for(int k=0;k<3;k++)o.m[i][k]=a.m[k][i];o.m[i][3]=-(a.m[0][i]*a.m[0][3]+a.m[1][i]*a.m[1][3]+a.m[2][i]*a.m[2][3]);}
 return o;
}
static Pose levelled(const Pose& p){ // same place, turned the same way, but upright
 float n=hypotf(p.m[0][2],p.m[2][2]),s=n>.01f?p.m[0][2]/n:0,c=n>.01f?p.m[2][2]/n:1;
 return{{{c,0,s,p.m[0][3]},{0,1,0,p.m[1][3]},{-s,0,c,p.m[2][3]}}};
}
static void startHands(void*(*get)(const char*,vr::EVRInitError*));
static const char* steamPath(const wchar_t* name){ // SteamVR wants paths in UTF-8
 static char p[3*(MAX_PATH+32)];wchar_t w[MAX_PATH+32];swprintf_s(w,L"%s%s",folder,name);WideCharToMultiByte(CP_UTF8,0,w,-1,p,sizeof(p),nullptr,nullptr);return p;
}
// Has to run before Direct3D is created: DXVK asks a loaded openvr_api.dll which Vulkan extensions SteamVR needs.
static void startVr(){
 static bool tried;if(tried)return;tried=true;
 wchar_t path[MAX_PATH+32];swprintf_s(path,L"%sopenvr_api.dll",folder);HMODULE m=LoadLibraryW(path);
 if(!m){note("no openvr_api.dll (error %lu): flat screen",GetLastError());return;}
 auto present=(bool(*)())GetProcAddress(m,"VR_IsHmdPresent");
 auto init=(uint32_t(*)(vr::EVRInitError*,vr::EVRApplicationType,const char*))GetProcAddress(m,"VR_InitInternal2");
 auto get=(void*(*)(const char*,vr::EVRInitError*))GetProcAddress(m,"VR_GetGenericInterface");
 auto text=(const char*(*)(vr::EVRInitError))GetProcAddress(m,"VR_GetVRInitErrorAsEnglishDescription");
 if(!present||!init||!get||!text||!present()){note("no headset: flat screen");FreeLibrary(m);return;}
 vr::EVRInitError e;
 for(int i=0;i<10;i++){init(&e,vr::VRApplication_Scene,nullptr);if(!e)break;note("SteamVR: %s (error %d), trying again",text(e),e);Sleep(1000);} // refuses for a moment after a previous run (309)
 if(!e)headset=(vr::IVRSystem*)get(vr::IVRSystem_Version,&e);
 if(!e)compositor=(vr::IVRCompositor*)get(vr::IVRCompositor_Version,&e);
 if(!e)overlays=(vr::IVROverlay*)get(vr::IVROverlay_Version,&e);
 if(e){note("SteamVR: %s (error %d): flat screen",text(e),e);headset=nullptr;return;}
 startHands(get);
 float raw[2][4],up=0,down=0;eyeTanX=0;
#ifdef HP6VR_TEST
 char kind[64]="";headset->GetStringTrackedDeviceProperty(0,vr::Prop_TrackingSystemName_String,kind,sizeof(kind));const bool madeUp=!strcmp(kind,"null");if(madeUp)spacing=1; // SteamVR's made-up headset never waits
#endif
 for(int i=0;i<2;i++){float* r=raw[i];headset->GetProjectionRaw((vr::EVREye)i,r,r+1,r+2,r+3);
#ifdef HP6VR_TEST
  if(madeUp&&GetEnvironmentVariableW(L"HP6VR_QUEST2",nullptr,0)){r[i]=i?1.376f:-1.376f;r[!i]=i?-.966f:.966f;r[2]=-1.428f;r[3]=.966f;}
#endif
  eyeTanX=max(eyeTanX,max(-r[0],r[1]));up=max(up,r[3]);down=max(down,-r[2]);}
 eyeTanY=(up+down)/2;eyeRise=(up-down)/2; // a Quest 2 sees less upwards than downwards
 // Both eyes' pictures reach equally far to the left and right, SteamVR gets the part each of them shows.
 for(int i=0;i<2;i++)eyeBounds[i]=eyePart(raw[i]);
 uint32_t w,h;headset->GetRecommendedRenderTargetSize(&w,&h);pictureSize(w,h);headsetHz=headset->GetFloatTrackedDeviceProperty(0,vr::Prop_DisplayFrequency_Float);if(headsetHz<30||headsetHz>300)headsetHz=90;
 note("SteamVR ready: the view reaches %.3f across, %.3f up, %.3f down; it suggests %ux%u per eye, %.0f Hz",eyeTanX,up,down,w,h,headsetHz);
}
// One of our textures as SteamVR wants it.
struct VrPicture{DxvkTexture* source=nullptr;DWORD layout=0;vr::VRVulkanTextureData_t data={};};
static bool openPicture(IDirect3DTexture9* t,VrPicture& p){
 VkImageInfo info;if(!t||!dxvk||FAILED(t->QueryInterface(__uuidof(DxvkTexture),(void**)&p.source)))return false;
 if(FAILED(p.source->GetVulkanImageInfo(&p.data.m_nImage,&p.layout,&info))){p.source->Release();p.source=nullptr;return false;}
 uint32_t index;dxvk->GetVulkanHandles(&p.data.m_pInstance,&p.data.m_pPhysicalDevice,&p.data.m_pDevice);dxvk->GetSubmissionQueue(&p.data.m_pQueue,&index,&p.data.m_nQueueFamilyIndex);
 p.data.m_nWidth=info.width;p.data.m_nHeight=info.height;p.data.m_nFormat=info.format;p.data.m_nSampleCount=info.samples;return true;
}
// Hands pictures to SteamVR: they have to be drawn completely, readable for a copy, and nobody else may use the queue meanwhile.
template<class F> static void lendPictures(VrPicture* p,int n,F give){
 const DWORD copySource=6;VkRange all;
 for(int i=0;i<n;i++)if(p[i].source)dxvk->TransitionTextureLayout(p[i].source,&all,p[i].layout,copySource);
 dxvk->FlushRenderingCommands();dxvk->LockSubmissionQueue();give();dxvk->ReleaseSubmissionQueue();
 for(int i=0;i<n;i++)if(p[i].source){dxvk->TransitionTextureLayout(p[i].source,&all,copySource,p[i].layout);p[i].source->Release();}
}
static void noteVrError(const char* what,int e){static const char* last;static int lastError;if(e!=lastError||(e&&what!=last))note("frame %u: SteamVR %s %s (%d)",frameNo,what,e?"FAILED":"works again",e);last=what;lastError=e;}
static bool startDevice(IDirect3DDevice9* dev){
 if(dxvk)return true;
 if(FAILED(dev->QueryInterface(__uuidof(DxvkDevice),(void**)&dxvk))){note("SteamVR needs DXVK: flat screen");headset=nullptr;return false;}
 compositor->SetTrackingSpace(vr::TrackingUniverseStanding);
 if(int e=overlays->CreateOverlay("hp6vr.screen","HP6VR",&screen))note("2D screen FAILED (%d)",e);
 if(int e=overlays->CreateOverlay("hp6vr.controls","HP6VR controls",&controls))note("controls page FAILED (%d)",e);
 else{if(int r=overlays->SetOverlayFromFile(controls,steamPath(L"hp6vr_controls.png")))note("hp6vr_controls.png FAILED (%d)",r);overlays->SetOverlayWidthInMeters(controls,screenWide);overlays->SetOverlaySortOrder(controls,1);}
 if(int e=overlays->CreateOverlay("hp6vr.skip","HP6VR skip",&skipSign))note("skip sign FAILED (%d)",e);
 else{if(int r=overlays->SetOverlayFromFile(skipSign,steamPath(L"hp6vr_skip.png")))note("hp6vr_skip.png FAILED (%d)",r);overlays->SetOverlayWidthInMeters(skipSign,.24f);overlays->SetOverlaySortOrder(skipSign,1);}
 if(int e=overlays->CreateOverlay("hp6vr.skippotion","HP6VR skip potion",&potionSign))note("potion skip sign FAILED (%d)",e);
 else{if(int r=overlays->SetOverlayFromFile(potionSign,steamPath(L"hp6vr_skip_potion.png")))note("hp6vr_skip_potion.png FAILED (%d)",r);overlays->SetOverlayWidthInMeters(potionSign,.36f);}
 // Motion vignette, from HP2VR: a dark ring fixed to the head, 1 m away, that reaches 58 degrees to each side.
 if(int e=overlays->CreateOverlay("hp6vr.vignette","HP6VR vignette",&vignette))note("vignette FAILED (%d)",e);
 else{
  const int n=128;static BYTE ring[n*n*4];for(int y=0;y<n;y++)for(int x=0;x<n;x++){float u=(2.f*x/n-1)*1.6f/1.4f,v=(2.f*y/n-1)*1.6f/1.4f;ring[4*(y*n+x)+3]=(BYTE)(240*min(1.f,max(0.f,(u*u+v*v-.25f)*1.4f)));}
  vr::HmdMatrix34_t at={{{1,0,0,0},{0,1,0,0},{0,0,1,-1}}};overlays->SetOverlayRaw(vignette,ring,n,n,4);overlays->SetOverlayTransformTrackedDeviceRelative(vignette,vr::k_unTrackedDeviceIndex_Hmd,&at);overlays->SetOverlayWidthInMeters(vignette,3.2f);
 }
 if(int e=overlays->CreateOverlay("hp6vr.dot","HP6VR pointer",&dot3d))note("pointer FAILED (%d)",e);
 else{ // white in the middle, golden light around it, like the spark of the game's own pointer
  const int n=64;static BYTE light[n*n*4];for(int y=0;y<n;y++)for(int x=0;x<n;x++){float r=hypotf(2.f*x/n-1,2.f*y/n-1),core=max(0.f,min(1.f,(.4f-r)*8)),glow=max(0.f,1-r);BYTE* c=light+4*(y*n+x);c[0]=255;c[1]=(BYTE)(214+41*core);c[2]=(BYTE)(140+115*core);c[3]=(BYTE)(255*max(core,glow*glow));}
  overlays->SetOverlayRaw(dot3d,light,n,n,4);overlays->SetOverlayWidthInMeters(dot3d,.03f);
 }
 overlays->SetOverlayWidthInMeters(screen,screenWide);overlays->SetOverlayFlag(screen,vr::VROverlayFlags_IgnoreTextureAlpha,true);return true; // the game leaves odd alpha values behind
}
static void centreView();
static void showVignette(float dark){static bool shown;if(dark>.01f)overlays->SetOverlayAlpha(vignette,dark);if((dark>.01f)!=shown){shown=!shown;if(shown)overlays->ShowOverlay(vignette);else overlays->HideOverlay(vignette);}}
#include "potions.h"
#include "hands.h"
static Pose headSeen(){ // from the centre
 Pose p;memcpy(&p,&headNow,sizeof(p));p=times(inverse(centre),p);
#ifdef HP6VR_TEST
 if(input->hands.tracked&&input->head[5])memcpy(&p,input->head,sizeof(p)); // a made-up head
#endif
 return p;
}
static void centreView(){memcpy(&centre,&headNow,sizeof(centre));centre=levelled(centre);centred=true;
 Pose ahead=straightAhead;ahead.m[2][3]=-screenAway;
 for(auto o:{screen,controls,skipSign}){
  if(o==skipSign){ahead.m[0][3]=screenWide/2-.18f;ahead.m[1][3]=.1f-screenWide*9/32;} // the lower right corner
  Pose at=times(centre,ahead);vr::HmdMatrix34_t m;memcpy(&m,&at,sizeof(m));overlays->SetOverlayTransformAbsolute(o,vr::TrackingUniverseStanding,&m);
 }
 const Pose beside={{{.8192f,0,-.5736f,.7f},{0,1,0,-.5f},{.5736f,0,.8192f,-1}}},at=times(centre,beside);vr::HmdMatrix34_t m;memcpy(&m,&at,sizeof(m)); // to the right of the potion table, facing the player
 overlays->SetOverlayTransformAbsolute(potionSign,vr::TrackingUniverseStanding,&m);
}
// Potions: a point of light where the controller points, 3 cm wide, and the sign beside the table that says how to skip.
static void showDot(){
 static bool shown;if(brewing){
  float p[3];brewSpot(p);for(int i=0;i<3;i++)p[i]-=tableEye[i];
  Pose at=levelled(headSeen());at.m[0][3]=tableAhead[0]*p[2]-tableAhead[2]*p[0];at.m[1][3]=p[1];at.m[2][3]=-dot(p,tableAhead);at=times(centre,at);
  vr::HmdMatrix34_t m;memcpy(&m,&at,sizeof(m));overlays->SetOverlayTransformAbsolute(dot3d,vr::TrackingUniverseStanding,&m);
 }
 if(brewing!=shown){shown=!shown;for(auto o:{dot3d,potionSign})if(shown)overlays->ShowOverlay(o);else overlays->HideOverlay(o);}
}
// End of a frame: show it, wait for the headset's next one, and take the head's pose for everything the coming frame draws.
static void showInHeadset(IDirect3DDevice9* dev){
 if(!headset||!startDevice(dev))return;
 *drawTime=rushing?logicStep:(__int64)(.99*1000*65536/headsetHz);
 IDirect3DSurface9* s;
 // As large as the eyes' pictures: at the edge of a smaller one SteamVR mixes in what it was given before.
 if(!black&&SUCCEEDED(dev->CreateTexture(windowWidth,windowHeight,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&black,nullptr))&&SUCCEEDED(black->GetSurfaceLevel(0,&s))){dev->ColorFill(s,nullptr,0xFF000000);s->Release();}
 // DXVK can still swap the image behind a texture for another one while it works off what was drawn, so that comes first.
 dxvk->FlushRenderingCommands();
 static bool shown;VrPicture p[2];bool eyes=stereoOn&&openPicture(eyeTexture[0],p[0])&&openPicture(eyeTexture[1],p[1]);
 if(!eyes){if(p[0].source)p[0].source->Release();p[0]=p[1]=VrPicture();openPicture(black,p[0]);openPicture(eyeTexture[0],p[1]);}
 int e=0;
 lendPictures(p,2,[&]{
  for(int i=0;i<2;i++){
   vr::VRTextureWithPose_t t;t.handle=&p[eyes?i:0].data;t.eType=vr::TextureType_Vulkan;t.eColorSpace=vr::ColorSpace_Gamma;t.mDeviceToAbsoluteTracking=headNow;
   if(p[eyes?i:0].source)if(int r=compositor->Submit((vr::EVREye)i,&t,&eyeBounds[i],vr::Submit_TextureWithPose))e=r;
  }
  if(!eyes&&p[1].source){vr::Texture_t t={&p[1].data,vr::TextureType_Vulkan,vr::ColorSpace_Gamma};if(int r=overlays->SetOverlayTexture(screen,&t))e=1000+r;}
 });
 noteVrError("picture",e);
 auto show=[](vr::VROverlayHandle_t o,bool on,bool& was){if(on!=was){was=on;if(on)overlays->ShowOverlay(o);else overlays->HideOverlay(o);}};
 static bool read,offered;if(eyes)controlsPage=false;show(screen,!eyes,shown);show(controls,controlsPage,read);show(skipSign,!eyes&&canSkip,offered);
 vr::VREvent_t event;while(headset->PollNextEvent(&event,sizeof(event)))if(event.eventType==vr::VREvent_Quit){headset->AcknowledgeQuit_Exiting();closeGame(dev,"SteamVR closes");headset=nullptr;stereoOn=false;return;}
 static vr::TrackedDevicePose_t pose[vr::k_unMaxTrackedDeviceCount];
 LARGE_INTEGER from,to,freq;static LONGLONG last;QueryPerformanceFrequency(&freq);QueryPerformanceCounter(&from);
 // SteamVR does not always hold back pictures that come too fast; most of the time between two is waited for here then.
 while(to.QuadPart=from.QuadPart,to.QuadPart-last<spacing*freq.QuadPart/headsetHz){Sleep(to.QuadPart-last<(spacing-.2)*freq.QuadPart/headsetHz);QueryPerformanceCounter(&from);}
 dxvk->LockSubmissionQueue();e=compositor->WaitGetPoses(pose,vr::k_unMaxTrackedDeviceCount,nullptr,0);dxvk->ReleaseSubmissionQueue();
 QueryPerformanceCounter(&to);last=spacing<1||to.QuadPart-last>freq.QuadPart/10?to.QuadPart:last+(LONGLONG)(freq.QuadPart/headsetHz);headsetWait=(to.QuadPart-from.QuadPart)*1000.f/freq.QuadPart;
 noteVrError("pose",e);
 if(!e&&pose[0].bPoseIsValid){
  headNow=pose[0].mDeviceToAbsoluteTracking;if(!centred)centreView();
  // Where the headset was when the game started may be far from where the player leans back later, and then he sat behind the table without seeing into the cauldron.
  if(takeSeat){Pose p=headSeen();note("frame %u: seat taken, the head was %.2f right, %.2f up, %.2f back from the middle",frameNo,p.m[0][3],p.m[1][3],p.m[2][3]);takeSeat=false;centreView();}
  Pose head=headSeen();
  for(int i=0;i<2;i++){vr::HmdMatrix34_t eye=headset->GetEyeToHeadTransform((vr::EVREye)i);Pose toHead;memcpy(&toHead,&eye,sizeof(toHead));eyePose[i]=times(head,toHead);}
 }
 bool loading=!scenes,flat=onScreen();if(playerQuit(*level,loading))closeGame(dev,"back at the main menu");
 if(centred){
  Hands h=readHands(pose);
#ifdef HP6VR_TEST
  if(input->hands.tracked)memcpy(&h,&input->hands,sizeof(h)); // a made-up controller
#endif
  skipScene(h.held&Confirm);useHands(h,headSeen(),flat,pictureTime());showVignette(flat?0:vignetteNow);showDot();
  lift=(optHeight-gameHeight)/100.f+(optSitting?0:max(-.8f,min(.8f,centre.m[1][3]-eyeHeight))); // standing: the floor of the room is the floor of the game
  for(int i=0;i<2;i++){handSeen[i]=i?h.leftTracked:h.tracked;handPose[i]=times(inverse(centre),i?h.left:h.right);}
 }
 stereoOn=centred&&!flat;keepFlat=!stereoOn;
}
