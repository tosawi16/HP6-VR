// HP6VR: stand-in d3d9.dll for Harry Potter and the Half-Blood Prince (PC, 2009). Goes into the game's pc\ folder.
// The game loads it by itself, it loads the real d3d9.dll and hands the calls on. Writes HP6VR.log and HP6VR-crash.txt
// next to itself. Only touches the game when hp6.exe is the one build these addresses were read from.
// Build: build.cmd (x86, Visual Studio 2022)
#ifndef HP6VR_VERSION // release.cmd sets it
#define HP6VR_VERSION "own build"
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d9.h>
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
#include <bcrypt.h>
#include <psapi.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>
#pragma comment(lib,"bcrypt.lib")
#pragma comment(lib,"dxguid.lib")
#pragma comment(linker,"/EXPORT:Direct3DCreate9=_Direct3DCreate9@4")

static const char* expectedHash="41CBB7AD4B08F6EDEB5C2A06AEA037D1C0634E9B71DF093CC9A26B2287916E10";
// Game globals (hp6.exe 1.0.0.1, always loaded at 0x400000).
static volatile BYTE* transposeFlag=(BYTE*)0x8663D5;  // 0: matrices are uploaded as they are, 1: transposed first
static volatile BYTE* fullscreenFlag=(BYTE*)0x866E2A; // 1: fullscreen, and the game waits while it has no focus
static volatile DWORD* pauseCount=(DWORD*)0xCEF55C;   // above 0: the game is paused
static const DWORD gameStamp=0x496F4981;              // PE time stamp, checked before the hash can be
static LPCSTR gameWindowClass=(LPCSTR)0x764574;
// Import table entries of hp6.exe.
static void** const slotRegOpenKeyExA=(void**)0x713014;
static void** const slotCreateWindowExA=(void**)0x7133EC;
static void** const slotDirectInput8Create=(void**)0x71301C;
static void** const slotSHGetFolderPathA=(void**)0x713394; // called once, for the folder that holds the saves
// Where the game stores the new vertical position of its mouse pointer: movss [edi+3C4h],xmm2 (horizontal is at +3C0h, both in back buffer pixels).
static BYTE* pointerMoveCode=(BYTE*)0x42D89B;
static const BYTE pointerMoveBytes[8]={0xF3,0x0F,0x11,0x97,0xC4,0x03,0x00,0x00};
static const int *pointerWide=(int*)0xEA2410,*pointerHigh=(int*)0xEA2414; // size of the space the menu pointer moves in
static int windowWidth=1280,windowHeight=720;
// With a headset each eye gets a picture of this size, spread over about 110 degrees: as many pixels as SteamVR asks for, so its resolution setting counts,
// within what is sharp enough and what a graphics card for laptops still draws in time. 16:9 keeps the menus as they are.
static void pictureSize(unsigned w,unsigned h){const int k=max(160,min(200,(int)sqrtf(w*(float)h/144)&~7));windowWidth=16*k;windowHeight=9*k;} // 200: 120 fps with 77% of an RTX 3060 for laptops; 240 took all of its power
static int* graphicsLevel=(int*)0x8663B8; // the game's own setting: 0 low, 1 medium, 2 high (sharper shadows). Read from the registry before the window is made

static wchar_t folder[MAX_PATH]; // ends with a backslash
static unsigned frameNo;static DWORD drawThread;

static HANDLE openAppend(const wchar_t* name){
 wchar_t path[MAX_PATH+32];swprintf_s(path,L"%s%s",folder,name);
 return CreateFileW(path,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,0,nullptr);
}
static void note(const char* fmt,...){
 char line[600];SYSTEMTIME t;GetLocalTime(&t);
 int n=sprintf_s(line,"%02d:%02d:%02d.%03d ",t.wHour,t.wMinute,t.wSecond,t.wMilliseconds);
 va_list a;va_start(a,fmt);_vsnprintf_s(line+n,sizeof(line)-n-2,_TRUNCATE,fmt,a);va_end(a);
 strcat_s(line,"\r\n");
 HANDLE f=openAppend(L"HP6VR.log");if(f==INVALID_HANDLE_VALUE)return;
 DWORD w;WriteFile(f,line,(DWORD)strlen(line),&w,nullptr);CloseHandle(f);
}

// Crash note, as in HP2VR: where it happened plus the code addresses found on the stack (module+offset).
// shortcut: first-chance, so an exception the game would have handled is written too; only the first three are kept.
static bool where(DWORD a,char* out,size_t sz){
 HMODULE m=nullptr;char name[MAX_PATH]="";
 if(!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCSTR)a,&m)||!m)return false;
 GetModuleFileNameA(m,name,MAX_PATH);const char* b=strrchr(name,'\\');
 sprintf_s(out,sz,"%s+0x%lx",b?b+1:name,a-(DWORD)m);return true;
}
static LONG WINAPI crashNote(EXCEPTION_POINTERS* x){
 static volatile LONG notes;const EXCEPTION_RECORD* r=x->ExceptionRecord;DWORD code=r->ExceptionCode;
 if(code!=EXCEPTION_ACCESS_VIOLATION&&code!=EXCEPTION_ILLEGAL_INSTRUCTION&&code!=EXCEPTION_STACK_OVERFLOW&&code!=EXCEPTION_INT_DIVIDE_BY_ZERO)
  return EXCEPTION_CONTINUE_SEARCH;
 if(InterlockedIncrement(&notes)>3)return EXCEPTION_CONTINUE_SEARCH;
 HANDLE f=openAppend(L"HP6VR-crash.txt");if(f==INVALID_HANDLE_VALUE)return EXCEPTION_CONTINUE_SEARCH;
 char line[400],at[300]="?";DWORD w;SYSTEMTIME t;GetLocalTime(&t);
 where((DWORD)r->ExceptionAddress,at,sizeof(at));
 int len=sprintf_s(line,"%04d-%02d-%02d %02d:%02d:%02d exception 0x%08lX at %s (address 0x%lx) frame %u thread %lu%s\r\n",
  t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,code,at,r->NumberParameters>1?(DWORD)r->ExceptionInformation[1]:0ul,frameNo,GetCurrentThreadId(),GetCurrentThreadId()==drawThread?" (draws)":"");
 WriteFile(f,line,len,&w,nullptr);
 DWORD* sp=(DWORD*)x->ContextRecord->Esp;int found=0;
 for(int i=0;i<8192&&found<160;i++){
  DWORD v;__try{v=sp[i];}__except(EXCEPTION_EXECUTE_HANDLER){break;}
  if(v>0x10000&&where(v,at,sizeof(at))){len=sprintf_s(line,"  stack+%d %s\r\n",i*4,at);WriteFile(f,line,len,&w,nullptr);found++;}
 }
 CloseHandle(f);
 return EXCEPTION_CONTINUE_SEARCH;
}

static bool hashFile(const wchar_t* path,char hex[65]){
 bool ok=false;HANDLE f=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
 if(f==INVALID_HANDLE_VALUE)return false;
 DWORD size=GetFileSize(f,nullptr);HANDLE m=CreateFileMappingW(f,nullptr,PAGE_READONLY,0,0,nullptr);
 if(m){
  if(void* p=MapViewOfFile(m,FILE_MAP_READ,0,0,0)){
   BYTE h[32];ok=BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,(PUCHAR)p,size,h,sizeof(h))>=0;
   if(ok)for(int i=0;i<32;i++)sprintf_s(hex+i*2,65-i*2,"%02X",h[i]);
   UnmapViewOfFile(p);
  }
  CloseHandle(m);
 }
 CloseHandle(f);return ok;
}

static char exeHash[65];
static bool knownGame(){
 if(!*exeHash){
  wchar_t exe[MAX_PATH];GetModuleFileNameW(nullptr,exe,MAX_PATH);
  if(!hashFile(exe,exeHash))strcpy_s(exeHash,"unreadable");
 }
 return !strcmp(exeHash,expectedHash);
}

template<class F> static bool patchSlot(void** p,F hook,F* original){
 if(*p==(void*)hook)return true;
 DWORD old;if(!VirtualProtect(p,sizeof(void*),PAGE_EXECUTE_READWRITE,&old))return false;
 *original=(F)*p;*p=(void*)hook;VirtualProtect(p,sizeof(void*),old,&old);return true;
}
template<class F> static bool patch(void* object,int slot,F hook,F* original){return patchSlot(*(void***)object+slot,hook,original);}

// Window mode. WinMain opens its registry key once per option before it looks at the fullscreen flag, and may set the
// flag again after reading Width, so it is cleared at every one of those calls.
namespace vr{class IVRSystem;}static vr::IVRSystem* headset;static void startVr(); // vr.h
typedef LSTATUS(WINAPI* RegOpenFn)(HKEY,LPCSTR,DWORD,REGSAM,PHKEY);
typedef HWND(WINAPI* CreateWindowFn)(DWORD,LPCSTR,LPCSTR,DWORD,int,int,int,int,HWND,HMENU,HINSTANCE,LPVOID);
static RegOpenFn origRegOpen;static CreateWindowFn origCreateWindow;
static LSTATUS WINAPI hookRegOpen(HKEY root,LPCSTR key,DWORD options,REGSAM access,PHKEY out){
 if(knownGame())*fullscreenFlag=0;
 return origRegOpen(root,key,options,access,out);
}
// The game renders at the size of its client area. Its own size comes from the registry key it shares with the original
// installation, so ours is given here instead.
static HWND WINAPI hookCreateWindow(DWORD ex,LPCSTR cls,LPCSTR title,DWORD style,int x,int y,int w,int h,HWND parent,HMENU menu,HINSTANCE inst,LPVOID param){
 if(cls==gameWindowClass&&knownGame()){
#ifdef HP6VR_TEST
  ex|=WS_EX_NOACTIVATE;
#endif
  // Without a frame Windows allows a window larger than the monitor.
  startVr();if(headset){*graphicsLevel=2;style=WS_POPUP|(style&~(WS_OVERLAPPEDWINDOW));x=y=0;}
  RECT r={0,0,windowWidth,windowHeight};AdjustWindowRectEx(&r,style,FALSE,ex);w=r.right-r.left;h=r.bottom-r.top;
  note("game window: client area %dx%d, fullscreen flag %d",windowWidth,windowHeight,*fullscreenFlag);
 }
 return origCreateWindow(ex,cls,title,style,x,y,w,h,parent,menu,inst,param);
}

// Virtual mouse and keyboard. The game reads both through DirectInput; what is in here is added to the real devices.
// dx and dy are mouse counts since the last read, keys are DirectInput scan codes, x and y place the menu pointer while pointing is set.
struct Input{volatile LONG dx,dy;float x,y;BYTE pointing,buttons,keys[256];LONG trace,sideBySide;float eyeDistance,head[12],tanX,tanY;LONG skipFrom,skipTo,vrStereo;struct{float lx,ly,rx,trigger;DWORD held,tracked;float right[12];DWORD leftTracked;float left[12];}hands;char command[128];}; // from trace on: test builds only
static Input ownInput;static Input* input=&ownInput;
typedef HRESULT(WINAPI* DirectInputCreateFn)(HINSTANCE,DWORD,REFIID,LPVOID*,LPUNKNOWN);
typedef HRESULT(WINAPI* CreateInputDeviceFn)(IDirectInput8A*,REFGUID,IDirectInputDevice8A**,LPUNKNOWN);
typedef HRESULT(WINAPI* DeviceStateFn)(IDirectInputDevice8A*,DWORD,LPVOID);
static DirectInputCreateFn origDirectInputCreate;static CreateInputDeviceFn origCreateInputDevice;static DeviceStateFn origDeviceState;
// The game makes two sets of devices. These are the ones it plays with; what the other set is for is not known.
static IDirectInputDevice8A **keyboard=(IDirectInputDevice8A**)0xFC8488,**mouse=(IDirectInputDevice8A**)0xFC8F30;

// The game divides mouse movement by the time since the last reading. Two readings in the same millisecond divide by zero,
// which it takes for full speed left and up: the camera drifts by itself. One millisecond more in between avoids that.
static volatile DWORD *gameTime=(DWORD*)0xD644F8,*mouseTime=(DWORD*)0xFC8F44;
static HRESULT WINAPI hookDeviceState(IDirectInputDevice8A* dev,DWORD size,LPVOID data){
 bool isKeys=dev==*keyboard&&size==256,isMouse=dev==*mouse&&size==sizeof(DIMOUSESTATE2);
 if(!isKeys&&!isMouse)return origDeviceState(dev,size,data);
#ifdef HP6VR_TEST
 // Test builds leave the real mouse and keyboard to the person at the PC, who would otherwise steer the game too.
 dev->Unacquire();memset(data,0,size);
#else
 // Without focus the real device gives nothing. The game would take it back itself, but it never sees the failure, so it is done here.
 if(FAILED(origDeviceState(dev,size,data))){dev->Acquire();memset(data,0,size);}
#endif
 if(isKeys)for(int i=0;i<256;i++)((BYTE*)data)[i]|=input->keys[i];
 else{
  if(*mouseTime==*gameTime)--*mouseTime;
  auto m=(DIMOUSESTATE2*)data;m->lX+=InterlockedExchange(&input->dx,0);m->lY+=InterlockedExchange(&input->dy,0);
  for(int i=0;i<8;i++)if(input->buttons>>i&1)m->rgbButtons[i]|=0x80;
 }
 return DI_OK;
}
static HRESULT WINAPI hookCreateInputDevice(IDirectInput8A* di,REFGUID id,IDirectInputDevice8A** out,LPUNKNOWN outer){
 HRESULT hr=origCreateInputDevice(di,id,out,outer);
 bool isKeys=!!IsEqualGUID(id,GUID_SysKeyboard);
 if(SUCCEEDED(hr)&&(isKeys||IsEqualGUID(id,GUID_SysMouse))){
  // All DirectInput devices share one table; a second one would need its own original function.
  DeviceStateFn first=origDeviceState;bool ok=patch(*out,9,hookDeviceState,&origDeviceState)&&(!first||first==origDeviceState);
  note("%s hook %s",isKeys?"keyboard":"mouse",ok?"installed":"FAILED");
 }
 return hr;
}
static HRESULT WINAPI hookDirectInputCreate(HINSTANCE inst,DWORD version,REFIID iid,LPVOID* out,LPUNKNOWN outer){
 HRESULT hr=origDirectInputCreate(inst,version,iid,out,outer);
 if(SUCCEEDED(hr)&&knownGame()){
#ifdef HP6VR_TEST
  // Test builds only: another program can play the game through this shared memory.
  static HANDLE map=CreateFileMappingA(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Input),"HP6VR-test");
  if(map)if(void* p=MapViewOfFile(map,FILE_MAP_ALL_ACCESS,0,0,sizeof(Input))){input=(Input*)p;note("test input open");}
#endif
  if(!patch(*out,3,hookCreateInputDevice,&origCreateInputDevice))note("DirectInput hook FAILED");
 }
 return hr;
}
#ifdef HP6VR_TEST
// Test builds keep their saves in the game copy: the normal folder is shared with the original installation. HP6VR_SAVES=name takes another one than the player's.
static HRESULT WINAPI hookFolderPath(HWND,int,HANDLE,DWORD,LPSTR out){
 char name[40]="test-data";GetEnvironmentVariableA("HP6VR_SAVES",name,sizeof(name));sprintf_s(out,MAX_PATH,"%ls%s",folder,name);CreateDirectoryA(out,nullptr);note("saves go to %s",out);return S_OK;
}
#endif
// Stands in for the instruction at pointerMoveCode. Only eax and the flags are free there.
static __declspec(naked) void placePointer(){
 __asm{
  movss dword ptr [edi+3C4h],xmm2
  mov eax,input
  cmp byte ptr [eax]Input.pointing,0
  je done
  push dword ptr [eax]Input.x
  pop dword ptr [edi+3C0h]
  push dword ptr [eax]Input.y
  pop dword ptr [edi+3C4h]
 done:
  ret
 }
}
// The game's file reader counts a new piece of a video as ready and only then writes down where it is. The main thread looks at both without
// a lock: in between it takes the old place, now overwritten, and in the end searches for ever. Same work here, the place first, then the count.
static BYTE* pieceReadyCode=(BYTE*)0x6DB665;
static const BYTE pieceReadyOld[24]={0x8B,0x45,0xF4,0x8B,0x4E,0x30,0xC1,0xE0,0x04,0x8D,0x44,0x08,0xF0,0x01,0x78,0x08,0x39,0x78,0x08,0x75,0x03,0x89,0x58,0x0C},
 pieceReadyNew[24]={0x92,          // xchg eax,edx: eax is 0 here
  0x8B,0x45,0xF4,0x8B,0x4E,0x30,0xC1,0xE0,0x04, // unchanged: eax+ecx-10h is the reader's record, count at +8, place at +0Ch
  0x39,0x54,0x08,0xF8,0x75,0x04,   // cmp [count],0; jne over the next one
  0x89,0x5C,0x08,0xFC,             // mov [place],ebx
  0x01,0x7C,0x08,0xF8};            // add [count],edi
static bool patchPieceReady(BYTE* code){
 DWORD old;if(memcmp(code,pieceReadyOld,24)||!VirtualProtect(code,24,PAGE_EXECUTE_READWRITE,&old))return false;
 memcpy(code,pieceReadyNew,24);VirtualProtect(code,24,old,&old);FlushInstructionCache(GetCurrentProcess(),code,24);return true;
}
static bool patchPointerMove(BYTE* code){
 DWORD old;if(memcmp(code,pointerMoveBytes,8)||!VirtualProtect(code,8,PAGE_EXECUTE_READWRITE,&old))return false;
 BYTE call[8]={0xE8,0,0,0,0,0x90,0x90,0x90};*(DWORD*)(call+1)=(DWORD)placePointer-(DWORD)code-5;
 memcpy(code,call,8);VirtualProtect(code,8,old,&old);FlushInstructionCache(GetCurrentProcess(),code,8);return true;
}

typedef HRESULT(WINAPI* CreateDeviceFn)(IDirect3D9*,UINT,D3DDEVTYPE,HWND,DWORD,D3DPRESENT_PARAMETERS*,IDirect3DDevice9**);
typedef HRESULT(WINAPI* ResetFn)(IDirect3DDevice9*,D3DPRESENT_PARAMETERS*);
typedef HRESULT(WINAPI* PresentFn)(IDirect3DDevice9*,const RECT*,const RECT*,HWND,const RGNDATA*);
static CreateDeviceFn origCreateDevice;static ResetFn origReset;static PresentFn origPresent;

#include "options.h"
#include "stereo.h"
#include "vr.h"
#include "pictures.h"
#ifdef HP6VR_TEST
// Both eyes next to each other in the window, each squeezed to half its width: shows stereo without a headset.
static void showSideBySide(IDirect3DDevice9* dev){
 IDirect3DSurface9* back=nullptr;if(!eyeTexture[0]||!eyeTexture[1]||FAILED(dev->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back)))return;
 D3DSURFACE_DESC d;back->GetDesc(&d);
 for(int eye=0;eye<2;eye++){
  IDirect3DSurface9* s;if(FAILED(eyeTexture[eye]->GetSurfaceLevel(0,&s)))continue;
  LONG half=d.Width/2;RECT r={eye*half,0,(eye+1)*half,(LONG)d.Height};dev->StretchRect(s,nullptr,back,&r,D3DTEXF_LINEAR);s->Release();
 }
 back->Release();
}
// A made-up headset from the shared memory: where the head is (all zero: looking straight ahead) and how wide it sees.
static void testEyes(){
 Pose head;memcpy(&head,input->head,sizeof(head));if(!head.m[1][1])head=straightAhead;
 for(int eye=0;eye<2;eye++){eyePose[eye]=head;for(int i=0;i<3;i++)eyePose[eye].m[i][3]+=head.m[i][0]*(eye?.5f:-.5f)*input->eyeDistance;}
 if(headset)return;
 eyeTanX=input->tanX;eyeTanY=input->tanY;stereoOn=input->eyeDistance>0;
 if(!stereoOn||!input->hands.tracked||(rushing&&frameNo%8))return; // made-up controllers without SteamVR: first person, potions and skipping as in the headset
 Hands h;memcpy(&h,&input->hands,sizeof(h));centre=straightAhead;static const __int64 usual=*drawTime;*drawTime=rushing?logicStep:usual;const bool flat=onScreen();skipScene(h.held&Confirm);useHands(h,head,flat,pictureTime());
 for(int i=0;i<2;i++){handSeen[i]=i?h.leftTracked:h.tracked;handPose[i]=i?h.left:h.right;}
}
#include "trace.h"
// How long the game's logic step and its drawing take: both are called through a small table.
static float stepMs[2];static int steps;typedef void(__stdcall* StepFn)(void*);static StepFn origStep[2];
template<int which> static void __stdcall timeStep(void* time){
 LARGE_INTEGER a,b,f;QueryPerformanceFrequency(&f);QueryPerformanceCounter(&a);origStep[which](time);QueryPerformanceCounter(&b);
 stepMs[which]+=(b.QuadPart-a.QuadPart)*1000.f/f.QuadPart;if(!which)steps++;
}
static void measureSteps(){static bool done;void*** game=*(void****)0x89EB0C;if(done||!knownGame()||*(DWORD*)0x89EB0C<0x10000)return;done=true;
 if(patchSlot(*game,timeStep<0>,&origStep[0]))patchSlot(*game+1,timeStep<1>,&origStep[1]);}
#endif
static void noteParams(const char* what,HRESULT hr,const D3DPRESENT_PARAMETERS* p){
 note("%s: result 0x%08lX, %ux%u format %d, %s, interval 0x%X, refresh %u, msaa %d, back buffers %u",what,hr,p->BackBufferWidth,p->BackBufferHeight,
  p->BackBufferFormat,p->Windowed?"windowed":"fullscreen",p->PresentationInterval,p->FullScreen_RefreshRateInHz,p->MultiSampleType,p->BackBufferCount);
}
static HRESULT WINAPI hookReset(IDirect3DDevice9* dev,D3DPRESENT_PARAMETERS* p){
 releaseEyes();if(black){black->Release();black=nullptr;}HRESULT hr=origReset(dev,p);noteParams("Reset",hr,p);return hr;
}
static HRESULT WINAPI hookPresent(IDirect3DDevice9* dev,const RECT* src,const RECT* dst,HWND wnd,const RGNDATA* dirty){
 static LARGE_INTEGER freq,since,last;static unsigned sinceFrame;static double longest;
 LARGE_INTEGER now;QueryPerformanceCounter(&now);
 // Something else may write into the same table after us: say who and when.
 static void* seen[2]={(void*)hookReset,(void*)hookPresent};
 for(int i=0;i<2;i++){
  void* at=(*(void***)dev)[16+i];
  if(at!=seen[i]){char who[300]="unknown code";where((DWORD)at,who,sizeof(who));note("frame %u: %s slot now points to %s",frameNo,i?"Present":"Reset",who);seen[i]=at;}
 }
 static int focus=-1;DWORD owner=0;GetWindowThreadProcessId(GetForegroundWindow(),&owner);
 int focusNow=owner==GetCurrentProcessId();if(focusNow!=focus){focus=focusNow;note("frame %u: focus %s, pause count %lu",frameNo,focus?"gained":"lost",*pauseCount);}
 if(!frameNo){
  drawThread=GetCurrentThreadId();QueryPerformanceFrequency(&freq);since=now;
  note("first frame: transpose flag %d, fullscreen flag %d",*transposeFlag,*fullscreenFlag);
 }else{
  double ms=(now.QuadPart-last.QuadPart)*1000.0/freq.QuadPart;if(ms>longest)longest=ms;
  double secs=(now.QuadPart-since.QuadPart)/(double)freq.QuadPart;
  if(secs>=10){
   PROCESS_MEMORY_COUNTERS mem={sizeof(mem)};K32GetProcessMemoryInfo(GetCurrentProcess(),&mem,sizeof(mem));
   MEMORYSTATUSEX space={sizeof(space)};GlobalMemoryStatusEx(&space);
   note("frame %u: %.1f fps, longest %.1f ms, memory %u MB, free address space %u MB, focus %s, pause count %lu",frameNo,(frameNo-sinceFrame)/secs,longest,
    (unsigned)(mem.PagefileUsage>>20),(unsigned)(space.ullAvailVirtual>>20),focus?"yes":"no",*pauseCount);
   since=now;sinceFrame=frameNo;longest=0;
  }
 }
#ifdef HP6VR_TEST
 // The last 1000 frames, in ms: from one Present to the next, and the part of it spent waiting for the headset.
 static float took[1000][5];measureSteps();took[frameNo%1000][2]=stepMs[0];took[frameNo%1000][3]=stepMs[1];took[frameNo%1000][4]=(float)steps;stepMs[0]=stepMs[1]=0;steps=0;took[frameNo%1000][0]=(float)((now.QuadPart-last.QuadPart)*1000.0/freq.QuadPart);took[frameNo%1000][1]=headsetWait;
 listing=input->trace==2;if(listing)input->trace=0;if(input->trace==3||input->trace==4){bool reads=input->trace==4;input->trace=0;watchWrites(input->skipFrom,reads);}
 if(input->trace){wchar_t p[MAX_PATH+32];swprintf_s(p,L"%sHP6VR-frames.txt",folder);FILE* f;if(!_wfopen_s(&f,p,L"w")){for(unsigned i=1;i<=1000;i++){float* t=took[(frameNo+i)%1000];fprintf(f,"%.2f %.2f %.2f %.2f %.0f\n",t[0],t[1],t[2],t[3],t[4]);}fclose(f);}}
 traceFrameEnd(&input->trace);
 if(stereoOn&&input->sideBySide)showSideBySide(dev);
 testEyes();
 // One of the game's own menu commands, such as "PlayMinigame noticeboard GUI_POTIONS_CLUB".
 // "event 116 1" sets a part of the story, numbers in hexadecimal: 0 off, 1 running, 2 failed, 3 done.
 if(input->command[0]){char c[128];strcpy_s(c,input->command);input->command[0]=0;note("command %s",c);DWORD run=0x48AB90,set=0x4D3650,part,state;if(sscanf_s(c,"event %lx %lx",&part,&state)==2)__asm{push edi
  mov edi,0D2E990h
  mov eax,part
  push state
  push 0
  call set
  pop edi}else __asm{push esi
  lea esi,c
  call run
  pop esi}}
#endif
 last=now;frameNo++;
 if(rush())return D3D_OK;
 // With a headset the window on the monitor is not updated: showing it takes turns with the monitor, which held the game at 82 fps.
 bool toWindow=!headset;
#ifdef HP6VR_TEST
 toWindow|=input->sideBySide!=0;
#endif
 HRESULT hr=toWindow?origPresent(dev,src,dst,wnd,dirty):D3D_OK;showInHeadset(dev);return hr;
}
static HRESULT WINAPI hookCreateDevice(IDirect3D9* d3d,UINT adapter,D3DDEVTYPE type,HWND wnd,DWORD flags,D3DPRESENT_PARAMETERS* p,IDirect3DDevice9** out){
 HRESULT hr=origCreateDevice(d3d,adapter,type,wnd,flags,p,out);
 D3DADAPTER_IDENTIFIER9 id={};d3d->GetAdapterIdentifier(adapter,0,&id);
 note("CreateDevice on adapter %u (%s), flags 0x%lX",adapter,id.Description,flags);noteParams("CreateDevice",hr,p);
 if(SUCCEEDED(hr)){
  D3DCAPS9 caps={};(*out)->GetDeviceCaps(&caps);
  bool ok=patch(*out,16,hookReset,&origReset)&&patch(*out,17,hookPresent,&origPresent)&&patch(*out,94,hookConstant,&origConstant);
#ifdef HP6VR_TEST
  if(!traceHooks(*out))note("trace hooks FAILED");
#endif
  D3DDISPLAYMODE mode={};(*out)->GetDisplayMode(0,&mode);
  note("vertex shader %lu.%lu, display %ux%u at %u Hz, device hooks %s",(caps.VertexShaderVersion>>8)&255,caps.VertexShaderVersion&255,
   mode.Width,mode.Height,mode.RefreshRate,ok?"installed":"FAILED");
 }
 return hr;
}

static IDirect3D9* createFrom(const wchar_t* path,UINT sdk){
 typedef IDirect3D9*(WINAPI* CreateFn)(UINT);
 HMODULE m=LoadLibraryW(path);DWORD error=GetLastError();auto create=m?(CreateFn)GetProcAddress(m,"Direct3DCreate9"):nullptr;
 IDirect3D9* d3d=create?create(sdk):nullptr;
 if(d3d)note("Direct3D 9 from %ls",path);
 else if(m)note("%ls gave no Direct3D 9 object",path);
 else note("could not load %ls (error %lu)",path,error);
 return d3d;
}
static int(WINAPI* showMessage)(HWND,LPCWSTR,LPCWSTR,UINT)=MessageBoxW;
extern "C" IDirect3D9* WINAPI Direct3DCreate9(UINT sdk){
 wchar_t path[MAX_PATH+32];
 if(!knownGame()){
  note("unknown game exe (SHA-256 %s): HP6VR stays off",exeHash);
  static bool told;if(!told){told=true;showMessage(nullptr,L"HP6VR does not know this version of hp6.exe and stays off. The game runs without VR.\n\nPlease report the line \"unknown game exe\" from HP6VR.log at github.com/tosawi16/HP6-VR/issues.",L"HP6VR",MB_ICONINFORMATION|MB_SETFOREGROUND);}
  GetSystemDirectoryW(path,MAX_PATH);wcscat_s(path,L"\\d3d9.dll");return createFrom(path,sdk);
 }
 note("game exe recognised");
 static bool pointerPatched=patchPointerMove(pointerMoveCode);note("menu pointer hook %s",pointerPatched?"installed":"FAILED");
 static bool piecePatched=patchPieceReady(pieceReadyCode);note("video reader fix %s",piecePatched?"installed":"FAILED");
 static bool eyesPatched=patchCall(drawItemCalls[0],drawItemAgain,&drawItem)&&patchCall(drawItemCalls[1],drawItemAgain,&drawItem)&&patchCall(drawQueueCall,drawEyes,&drawQueue)
  &&patchCall(frustumCalls[0],makeFrustum,&origFrustum)&&patchCall(frustumCalls[1],makeFrustum,&origFrustum)&&*(DWORD*)roomsSlot==0x627A60&&patchSlot(roomsSlot,roomsFromHead,&rooms)&&copyWhole(copyShape)&&patchCall(copyCalls[0],copyAndNote,&makeCopies)&&patchCall(copyCalls[1],copyAndNote,&makeCopies);note("stereo hooks %s",eyesPatched?"installed":"FAILED");
 static bool walkPatched=patchCall(stepCalls[0],(void*)stepSlowly,&stepWorld)&&patchCall(stepCalls[1],(void*)stepSlowly,&stepWorld)&&patchCall(stepSoundCall,(void*)ownSteps,&stepSound)&&patchCall(stepFloorCall,(void*)ownFloor,&stepFloor)&&patchCall(throughCalls[0],(void*)throughDoor,&moveCamera)&&patchCall(throughCalls[1],(void*)throughDoor,&moveCamera),textPatched=patchFindText(findTextCode),wandPatched=callInstead(ownerCode,ownerOld,(void*)nextOwner)&&callInstead(placeWandCode,placeWandOld,placeWand)&&callInstead(viewPlaceCode[0],viewPlaceOld,placeOfView)&&callInstead(viewPlaceCode[1],viewPlaceOld,placeOfView)&&patchCall(faceViewCall,(void*)faceHead,&faceView)&&patchCall(sparksCall,sparksInView,&sparks)&&readOwnAngle(angleReads[0],0x1E0)&&readOwnAngle(angleReads[1],0x370);note("walking speed hook %s, VR Options %s, wand %s",walkPatched?"installed":"FAILED",textPatched?"installed":"FAILED",wandPatched?"installed":"FAILED");readSettings();
 static bool brewPatched=patchCall(potionStepCall,(void*)brewFirst,&potionStep)&&patchCall(potionRayCode,(void*)brewRay,&potionRay);note("potion hooks %s",brewPatched?"installed":"FAILED");
 startVr();
 vrTexts=headset!=nullptr;if(headset)note("controller pictures %s",loadPictures()&&patchCall(readPictureCall,readOurPicture,&readPicture)?"installed":"FAILED");
 // DXVK draws through Vulkan, which SteamVR accepts. Without it, or without a Vulkan driver, the game stays playable on the flat screen.
 // The game has no setting for it, and without it the ground a few metres ahead is a blur in a headset.
 if(!GetEnvironmentVariableW(L"DXVK_CONFIG",nullptr,0))SetEnvironmentVariableW(L"DXVK_CONFIG",L"d3d9.samplerAnisotropy = 16");
 swprintf_s(path,L"%sdxvk_d3d9.dll",folder);IDirect3D9* d3d=createFrom(path,sdk);
 if(!d3d){GetSystemDirectoryW(path,MAX_PATH);wcscat_s(path,L"\\d3d9.dll");d3d=createFrom(path,sdk);}
 if(!d3d)return nullptr;
 for(UINT i=0;i<d3d->GetAdapterCount();i++){D3DADAPTER_IDENTIFIER9 id={};d3d->GetAdapterIdentifier(i,0,&id);note("adapter %u: %s on %s",i,id.Description,id.DeviceName);}
 if(!patch(d3d,16,hookCreateDevice,&origCreateDevice))note("CreateDevice hook FAILED");
 return d3d;
}

BOOL WINAPI DllMain(HINSTANCE self,DWORD reason,void*){
 if(reason==DLL_PROCESS_ATTACH){
  DisableThreadLibraryCalls(self);
  GetModuleFileNameW(self,folder,MAX_PATH);if(wchar_t* s=wcsrchr(folder,L'\\'))s[1]=0;
  SYSTEMTIME t;GetLocalTime(&t);note("---- HP6VR loaded, " HP6VR_VERSION ", %04d-%02d-%02d, built %s %s",t.wYear,t.wMonth,t.wDay,__DATE__,__TIME__);
  AddVectoredExceptionHandler(1,crashNote);
  // Hashing here could deadlock (loader lock): the time stamp makes the fixed addresses safe to use, the hooks check the hash.
  char* exe=(char*)GetModuleHandleW(nullptr);auto nt=(IMAGE_NT_HEADERS*)(exe+((IMAGE_DOS_HEADER*)exe)->e_lfanew);
  if(exe==(char*)0x400000&&nt->FileHeader.TimeDateStamp==gameStamp&&
   !(patchSlot(slotRegOpenKeyExA,hookRegOpen,&origRegOpen)&&patchSlot(slotCreateWindowExA,hookCreateWindow,&origCreateWindow)
   &&patchSlot(slotDirectInput8Create,hookDirectInputCreate,&origDirectInputCreate)))
   note("window mode or input hooks FAILED");
  if(origDirectInputCreate&&!patchCommands())note("VR Options: menu commands FAILED");
#ifdef HP6VR_TEST
  static void* folderPath;if(origDirectInputCreate&&!patchSlot(slotSHGetFolderPathA,(void*)hookFolderPath,&folderPath))note("test save folder FAILED");
#endif
 }
 return TRUE;
}
