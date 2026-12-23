// Test builds only: writes what the game draws in one frame to HP6VR-trace.txt. Ask for it with input->trace=1.
// Draws in a row with the same target, view and kind are one line, with the code addresses that led to the first of them.
struct Trace{bool on;FILE* f;IDirect3DSurface9* target;char line[700];int count;char key[200];};
static Trace trace;
static void traceStack(char* out,size_t sz){ // return addresses into hp6.exe: a value that follows a call instruction
 DWORD here;DWORD* sp=&here;*out=0;int found=0;
 for(int i=0;i<900&&found<12;i++){
  DWORD v;__try{v=sp[i];}__except(EXCEPTION_EXECUTE_HANDLER){break;}
  if(!(v>0x401000&&v<0x713000)&&!(v>0xFD4000&&v<0x1014000))continue;
  BYTE* c=(BYTE*)v;if(c[-5]!=0xE8&&!(c[-2]==0xFF&&(c[-1]>>3)==0x1A)&&!(c[-3]==0xFF&&(c[-2]&0x38)==0x10)&&!(c[-6]==0xFF&&(c[-5]&0x38)==0x10))continue;
  char a[12];sprintf_s(a," %lX",v);strcat_s(out,sz,a);found++;
 }
}
static void traceFlush(){if(trace.count)fprintf(trace.f,"%4d x %s\n",trace.count,trace.line);trace.count=0;*trace.key=0;}
static void traceEvent(const char* what){
 if(!trace.on)return;
 D3DSURFACE_DESC d={};if(trace.target)trace.target->GetDesc(&d);
 DWORD view=*(DWORD*)0xCF1914;const char* name=view<64?(const char*)0xEA23D0+view*0xA0+0x5C:"?";
 char key[200];sprintf_s(key,"%-22s target %p %ux%u view %lu '%.24s'",what,trace.target,d.Width,d.Height,view,name);
 if(strcmp(key,trace.key)){traceFlush();strcpy_s(trace.key,key);char s[200];traceStack(s,sizeof(s));sprintf_s(trace.line,"%s |%s",key,s);}
 trace.count++;
}
// Graphics state of every draw of the first eye, kept to compare the same draw of the second eye with it: both must match, except for the matrix.
struct GpuState{float vs[256][4],ps[224][4];DWORD render[256],sampler[16][16];void* object[24];}; // object: 16 textures, 4 streams, indices, both shaders
static GpuState drawState,*firstEye;static unsigned drawNo[2];static int stateLines;
static void compareState(){
 if(eyeNow<0)return;int eye=eyeNow;unsigned n=drawNo[eye]++;if(n>=1000||!firstEye)return;
 if(!eye){firstEye[n]=drawState;return;}
 const GpuState &a=firstEye[n],&b=drawState;char out[600]="";
 auto add=[&](const char* f,int i,int j){char t[40];sprintf_s(t,f,i,j);if(strlen(out)+45<sizeof(out))strcat_s(out,t);};
 auto differ=[](const float* x,const float* y){for(int i=0;i<4;i++)if(fabsf(x[i]-y[i])>1e-3f*(1+fabsf(x[i])))return true;return false;};
 for(int i=0;i<256;i++)if(differ(a.vs[i],b.vs[i]))add(" c%d",i,0);
 for(int i=0;i<224;i++)if(differ(a.ps[i],b.ps[i]))add(" pixel-c%d",i,0);
 for(int i=0;i<256;i++)if(a.render[i]!=b.render[i])add(" render%d",i,0);
 for(int i=0;i<256;i++)if(a.sampler[i/16][i%16]!=b.sampler[i/16][i%16])add(" sampler%d.%d",i/16,i%16);
 for(int i=0;i<24;i++)if(a.object[i]!=b.object[i])add(" object%d",i,0);
 if(*out&&stateLines++<60){char s[200];traceStack(s,sizeof(s));fprintf(trace.f,"     draw %u differs from the first eye:%s | vertex shader %p |%s\n",n,out,b.object[21],s);}
}
static int drawInEye;static void traceDraw(const char* what){
 if(!trace.on)return;compareState();
 char t[40];sprintf_s(t,"%s %s",what,isFlat(lastClip)?"flat":"perspective");traceEvent(t);
 if(eyeNow==0&&drawInEye==input->skipFrom){ // details of one draw
  fprintf(trace.f,"     this one:");for(float f:lastClip)fprintf(trace.f," %g",f);
  fprintf(trace.f," | blend %lu %lu-%lu z write %lu func %lu cull %lu, textures %p %p %p, vertex shader %p, stream %p\n",drawState.render[27],drawState.render[19],drawState.render[20],drawState.render[14],drawState.render[23],drawState.render[22],drawState.object[0],drawState.object[1],drawState.object[2],drawState.object[21],drawState.object[16]);
  for(int i=4;i<48;i++)fprintf(trace.f,"     c%d: %g %g %g %g\n",i,drawState.vs[i][0],drawState.vs[i][1],drawState.vs[i][2],drawState.vs[i][3]);
  for(int i=0;i<16;i++)fprintf(trace.f,"     pixel-c%d: %g %g %g %g\n",i,drawState.ps[i][0],drawState.ps[i][1],drawState.ps[i][2],drawState.ps[i][3]);
  auto dump=[](auto* shader,const wchar_t* name){static BYTE code[65536];UINT size=sizeof(code);wchar_t p[MAX_PATH+32];swprintf_s(p,L"%s%s",folder,name);FILE* f;
   if(shader&&SUCCEEDED(shader->GetFunction(code,&size))&&!_wfopen_s(&f,p,L"wb")){fwrite(code,1,size,f);fclose(f);}};
  dump((IDirect3DVertexShader9*)drawState.object[21],L"HP6VR-trace-vs.bin");dump((IDirect3DPixelShader9*)drawState.object[22],L"HP6VR-trace-ps.bin");
 }
}
#define TRACED(slot,name,params,args,before) typedef HRESULT(WINAPI* name##Fn)params;static name##Fn orig##name;static HRESULT WINAPI trace##name params{before;return orig##name args;}
TRACED(34,StretchRect,(IDirect3DDevice9* d,IDirect3DSurface9* a,const RECT* b,IDirect3DSurface9* c,const RECT* e,D3DTEXTUREFILTERTYPE f),(d,a,b,c,e,f),{char t[60];sprintf_s(t,"StretchRect %p>%p",a,c);traceEvent(t);})
TRACED(37,SetRenderTarget,(IDirect3DDevice9* d,DWORD i,IDirect3DSurface9* s),(d,i,s),if(!i)trace.target=s;else if(s)traceEvent("second target"))
TRACED(41,BeginScene,(IDirect3DDevice9* d),(d),traceEvent("BeginScene"))
TRACED(42,EndScene,(IDirect3DDevice9* d),(d),traceEvent("EndScene"))
TRACED(43,Clear,(IDirect3DDevice9* d,DWORD n,const D3DRECT* r,DWORD f,D3DCOLOR c,float z,DWORD s),(d,n,r,f,c,z,s),{char t[40];sprintf_s(t,"Clear %lX",f);traceEvent(t);})
TRACED(81,DrawPrimitive,(IDirect3DDevice9* d,D3DPRIMITIVETYPE t,UINT s,UINT n),(d,t,s,n),traceDraw("Draw"))
static bool skipDraw(){int n=drawInEye++;return eyeNow==1&&n>=input->skipFrom&&n<input->skipTo;} // leaves out draws of the right eye, to find out what one of them is: with the eyes in one place the left one shows the rest
static bool listing;static bool listNear(){return listing;} // input->trace=2: lists what is drawn near Harry in the next frame, in HP6VR.log
// The same frame: every part bent by bones goes to HP6VR-parts.bin, with its vertices, indices, layout and bones. A layout ends with stream 255.
static UINT streamStride,streamOffset;static IDirect3DVertexBuffer9* streamNow;static IDirect3DVertexDeclaration9* layoutNow;
static void dumpPart(IDirect3DDevice9* d,D3DPRIMITIVETYPE t,INT base,UINT first,UINT vertices,UINT start,UINT n){
 if(!listing||eyeNow||*currentView||!bonesCount||!streamNow||!layoutNow)return;
 D3DVERTEXELEMENT9 e[65];UINT count=65;if(FAILED(layoutNow->GetDeclaration(e,&count)))return;
 auto indices=(IDirect3DIndexBuffer9*)drawState.object[20];void *v=nullptr,*i=nullptr;UINT indexCount=t==D3DPT_TRIANGLESTRIP?n+2:n*3;
 D3DINDEXBUFFER_DESC id={};indices->GetDesc(&id);UINT size=id.Format==D3DFMT_INDEX32?4:2;
 HRESULT a=streamNow->Lock(streamOffset+(base+first)*streamStride,vertices*streamStride,&v,D3DLOCK_READONLY),b=indices->Lock(start*size,indexCount*size,&i,D3DLOCK_READONLY);
 wchar_t p[MAX_PATH+32];swprintf_s(p,L"%sHP6VR-parts.bin",folder);FILE* f;if(SUCCEEDED(a)&&SUCCEEDED(b)&&!_wfopen_s(&f,p,L"ab")){
  DWORD head[16]={0x54524150,(DWORD)meshNow,(DWORD)blockNow,(DWORD)t,first,vertices,indexCount,size,streamStride,count,bonesCount,(DWORD)drawState.object[0],(DWORD)drawState.object[21],(DWORD)streamNow,start,0};
  fwrite(head,4,16,f);fwrite(e,8,count,f);fwrite(bonesNow,16,bonesCount,f);fwrite(v,streamStride,vertices,f);fwrite(i,size,indexCount,f);fclose(f);}
 else note("part not written: %08lX %08lX",a,b);
 if(SUCCEEDED(a))streamNow->Unlock();if(SUCCEEDED(b))indices->Unlock();
}
TRACED(82,DrawIndexed,(IDirect3DDevice9* d,D3DPRIMITIVETYPE t,INT b,UINT m,UINT v,UINT s,UINT n),(d,t,b,m,v,s,n),dumpPart(d,t,b,m,v,s,n);traceDraw("DrawIndexed");if(skipDraw())return D3D_OK)
TRACED(87,Layout,(IDirect3DDevice9* d,IDirect3DVertexDeclaration9* l),(d,l),layoutNow=l)
static void traceEye(){drawInEye=0;}
// input->trace=3: notes for a second which code writes to the address in skipFrom, with the calls that led there; 4: reads as well.
static struct{DWORD at,from[8];int n;}writers[40];static HANDLE watched;static DWORD watchedPlace,watchedHow;
static LONG CALLBACK sawWrite(EXCEPTION_POINTERS* e){
 CONTEXT& c=*e->ContextRecord;if(e->ExceptionRecord->ExceptionCode!=EXCEPTION_SINGLE_STEP||!(c.Dr6&1))return EXCEPTION_CONTINUE_SEARCH;
 c.Dr6=0;for(auto& w:writers){if(w.at&&w.at!=c.Eip)continue;if(w.at){w.n++;break;}
  w.at=c.Eip;w.n=1;DWORD* sp=(DWORD*)c.Esp;for(int i=0,k=0;i<600&&k<8;i++){DWORD v=0;__try{v=sp[i];if(((v>0x401005&&v<0x713000)||(v>0xFD4005&&v<0x1014000))&&(((BYTE*)v)[-5]==0xE8||(((BYTE*)v)[-2]==0xFF&&(((BYTE*)v)[-1]>>3)==0x1A)||((BYTE*)v)[-3]==0xFF))w.from[k++]=v;}__except(EXCEPTION_EXECUTE_HANDLER){break;}}break;}
 return EXCEPTION_CONTINUE_EXECUTION;
}
static DWORD WINAPI watchThread(void*){
 auto set=[](DWORD place,DWORD how){CONTEXT c={};c.ContextFlags=CONTEXT_DEBUG_REGISTERS;SuspendThread(watched);GetThreadContext(watched,&c);c.Dr0=place;c.Dr6=0;c.Dr7=how;SetThreadContext(watched,&c);ResumeThread(watched);};
 memset(writers,0,sizeof(writers));void* h=AddVectoredExceptionHandler(1,sawWrite);set(watchedPlace,watchedHow);Sleep(1000);set(0,0);Sleep(50);RemoveVectoredExceptionHandler(h);
 for(auto& w:writers)if(w.at)note("write to %08lX before %08lX, %d times, from %lX %lX %lX %lX %lX %lX %lX %lX",watchedPlace,w.at,w.n,w.from[0],w.from[1],w.from[2],w.from[3],w.from[4],w.from[5],w.from[6],w.from[7]);
 note("watch done");CloseHandle(watched);return 0;
}
static void watchWrites(DWORD place,bool reads){watchedPlace=place;watchedHow=reads?0xF0001:0xD0001;watched=OpenThread(THREAD_GET_CONTEXT|THREAD_SET_CONTEXT|THREAD_SUSPEND_RESUME,FALSE,GetCurrentThreadId());CloseHandle(CreateThread(nullptr,0,watchThread,nullptr,0,nullptr));}
TRACED(83,DrawUP,(IDirect3DDevice9* d,D3DPRIMITIVETYPE t,UINT n,const void* p,UINT s),(d,t,n,p,s),traceDraw("DrawUP"))
TRACED(84,DrawIndexedUP,(IDirect3DDevice9* d,D3DPRIMITIVETYPE t,UINT m,UINT v,UINT n,const void* i,D3DFORMAT f,const void* p,UINT s),(d,t,m,v,n,i,f,p,s),traceDraw("DrawIndexedUP"))
TRACED(57,RenderState,(IDirect3DDevice9* d,D3DRENDERSTATETYPE s,DWORD v),(d,s,v),if(s<256)drawState.render[s]=v)
TRACED(65,Texture,(IDirect3DDevice9* d,DWORD i,IDirect3DBaseTexture9* t),(d,i,t),if(i<16)drawState.object[i]=t)
TRACED(69,Sampler,(IDirect3DDevice9* d,DWORD i,D3DSAMPLERSTATETYPE s,DWORD v),(d,i,s,v),if(i<16&&s<16)drawState.sampler[i][s]=v)
TRACED(92,VertexShader,(IDirect3DDevice9* d,IDirect3DVertexShader9* s),(d,s),drawState.object[21]=s)
TRACED(94,VertexConstant,(IDirect3DDevice9* d,UINT r,const float* p,UINT n),(d,r,p,n),if(r+n<=256)memcpy(drawState.vs[r],p,n*16))
TRACED(100,Stream,(IDirect3DDevice9* d,UINT i,IDirect3DVertexBuffer9* b,UINT o,UINT s),(d,i,b,o,s),if(i<4)drawState.object[16+i]=(BYTE*)b+o;if(!i){streamNow=b;streamOffset=o;streamStride=s;})
TRACED(104,Indices,(IDirect3DDevice9* d,IDirect3DIndexBuffer9* b),(d,b),drawState.object[20]=b)
TRACED(107,PixelShader,(IDirect3DDevice9* d,IDirect3DPixelShader9* s),(d,s),drawState.object[22]=s)
TRACED(109,PixelConstant,(IDirect3DDevice9* d,UINT r,const float* p,UINT n),(d,r,p,n),if(r+n<=224)memcpy(drawState.ps[r],p,n*16))
static bool traceHooks(IDirect3DDevice9* d){
 return patch(d,34,traceStretchRect,&origStretchRect)&&patch(d,37,traceSetRenderTarget,&origSetRenderTarget)&&patch(d,41,traceBeginScene,&origBeginScene)&&patch(d,42,traceEndScene,&origEndScene)
  &&patch(d,43,traceClear,&origClear)&&patch(d,81,traceDrawPrimitive,&origDrawPrimitive)&&patch(d,82,traceDrawIndexed,&origDrawIndexed)&&patch(d,83,traceDrawUP,&origDrawUP)
  &&patch(d,84,traceDrawIndexedUP,&origDrawIndexedUP)&&patch(d,87,traceLayout,&origLayout)
  &&patch(d,57,traceRenderState,&origRenderState)&&patch(d,65,traceTexture,&origTexture)&&patch(d,69,traceSampler,&origSampler)&&patch(d,92,traceVertexShader,&origVertexShader)&&patch(d,94,traceVertexConstant,&origVertexConstant)
  &&patch(d,100,traceStream,&origStream)&&patch(d,104,traceIndices,&origIndices)&&patch(d,107,tracePixelShader,&origPixelShader)&&patch(d,109,tracePixelConstant,&origPixelConstant);
}
static void traceFrameEnd(volatile LONG* wanted){
 if(trace.on){traceEvent("Present");traceFlush();fclose(trace.f);trace.on=false;note("frame %u written to HP6VR-trace.txt",frameNo);}
 else if(InterlockedExchange(wanted,0)){wchar_t p[MAX_PATH+32];swprintf_s(p,L"%sHP6VR-trace.txt",folder);if(!firstEye)firstEye=(GpuState*)malloc(1000*sizeof(GpuState));drawNo[0]=drawNo[1]=0;stateLines=0;if(!_wfopen_s(&trace.f,p,L"w"))trace.on=true;}
}
