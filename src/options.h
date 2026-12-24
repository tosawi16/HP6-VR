// VR Options: the settings of HP2VR, kept in HP6VR.ini, a page for them inside the game's own Options, and from there a picture of the controls.
static const int gameHeight=170; // cm: somebody whose eyes are as high as Harry's
static struct Setting{const wchar_t* key;int least,most,step,normal,now;}settings[]={ // the keys are HP2VR's
 {L"Turn",0,5,1,3,3},                               // snap 15, 30, 45 degrees; smooth 60, 100, 150 a second
 {L"Walk",0,4,1,2,2},                               // 40, 55, 70, 85, 100% of the speed Harry runs at
 {L"Vignette",0,3,1,2,2},{L"HeightCm",120,200,5,gameHeight,gameHeight},{L"Sitting",0,1,1,1,1}};
static const int &optTurn=settings[0].now,&optWalk=settings[1].now,&optVignette=settings[2].now,&optHeight=settings[3].now,&optSitting=settings[4].now;
static const wchar_t* iniPath(){static wchar_t p[MAX_PATH+32];if(!*p)swprintf_s(p,L"%sHP6VR.ini",folder);return p;}
static void readSettings(){for(auto& s:settings)s.now=max(s.least,min(s.most,(int)GetPrivateProfileIntW(L"HP6VR",s.key,s.normal,iniPath())));}
static void setSetting(Setting& s,int value){
 s.now=value;wchar_t v[8];swprintf_s(v,L"%d",value);
 if(!WritePrivateProfileStringW(L"HP6VR",s.key,v,iniPath()))note("HP6VR.ini cannot be written (error %lu): the setting lasts until the game ends",GetLastError());
}
static bool vrMenu(){
#ifdef HP6VR_TEST
 if(input->vrStereo)return true; // the page can be tried without a headset
#endif
 return headset!=nullptr;
}
// The page is the game's own Options page with other words: same font, frame, pointer and sounds, in the main menu and in the pause
// menu. "Controller configuration" makes room for it, because with a headset the game has to stay on keyboard and mouse. The game looks
// up the words by a hash of their key every time it draws them. Its first four rows show On or Off: the name of a state, which has a
// list of the two keys and says which of them is shown. While our page is open, the keys in these lists are called VR0_ON instead of GUI_ON.
static constexpr DWORD keyHash(const char* s,DWORD h=0x811C9DC5){return *s?keyHash(s+1,(h*0x1000193)^(DWORD)(*s>='A'&&*s<='Z'?*s+32:*s)):h;}
static const struct{const char* state;DWORD label;const wchar_t* ours;}rows[6]={
 {"SubtitleState",keyHash("GUI_SUBTITLES"),L"Turning"},{"InvertCameraControlsX",keyHash("GUI_INVERT_CAMERA_X"),L"Walk speed"},
 {"InvertCameraControlsY",keyHash("GUI_INVERT_CAMERA_Y"),L"Motion vignette"},{"InvertFlightControls",keyHash("GUI_INVERT_FLIGHT_CONTROLS"),L"Height"},
 {nullptr,keyHash("GUI_CONTROLLER_CONFIGURATION"),nullptr},{nullptr,keyHash("GUI_GRAPHICS_QUALITY"),L"Controls"}};
static const DWORD valueKeys[4][2]={{keyHash("VR0_ON"),keyHash("VR0_OFF")},{keyHash("VR1_ON"),keyHash("VR1_OFF")},{keyHash("VR2_ON"),keyHash("VR2_OFF")},{keyHash("VR3_ON"),keyHash("VR3_OFF")}};
static bool optionPage,controlsPage;static unsigned backSeen;static float valueMiddle=.684f;static wchar_t valueTexts[4][2][16]; // [row][its key ends with OFF]
// With a headset, the texts that name the mouse. shortcut: English only, when a translated game asks for more.
static bool vrTexts;static const struct{DWORD hash;const wchar_t* text;}mouseTexts[]={{0xD250D977,L"Wave your right hand to and fro to clear the smoke"},
 {0x79F271E6,L"Steer Harry through the stars with the right controller"},{0xA7E66593,L"Steer Harry through the stars with the right controller"},
 {0xB1F6978A,L"Hold the trigger and move the \\[SPELL_RESIST\\] quickly from left to right to break free!"},{0x3AC06F44,L"Hold the trigger and move the \\[SPELL_RESIST\\] quickly from left to right to recover faster!"},{0x3BB12E92,L"Dodge jinxes: squeeze the left or the right grip"}};
// Must not touch the SSE registers, the game keeps values in them across the call.
static const wchar_t* __cdecl ourText(DWORD hash){
 if(hash==keyHash("GUI_BACK_MENU")){backSeen=frameNo;if(optionPage)return L"\\[BUTTON_BACK\\] { Back      Defaults";} // hands.h takes the click
 if(vrTexts)for(auto& t:mouseTexts)if(hash==t.hash)return t.text;
 if(hash==rows[4].label&&vrMenu())return !optionPage?L"VR Options":optSitting?L"Play mode: Seated":L"Play mode: Standing";
 if(!optionPage)return nullptr;
 for(int i=0;i<6;i++){if(hash==rows[i].label)return rows[i].ours;if(i<4)for(int k=0;k<2;k++)if(hash==valueKeys[i][k])return valueTexts[i][k];}
 return nullptr;
}
static BYTE* findTextCode=(BYTE*)0x5E2AF0;static const BYTE findTextBytes[9]={0x56,0x8B,0xF0,0x57,0xBF,3,0,0,0};static void* findTextRest=(void*)0x5E2AF9;
static __declspec(naked) void findText(){ // eax: the texts, edx: the hash, which the callers use again; gives the text in eax
 __asm{
  push eax
  push edx
  push edx
  call ourText
  add esp,4
  pop edx
  test eax,eax
  jnz ours
  pop eax
  push esi
  mov esi,eax
  push edi
  mov edi,3
  jmp findTextRest
 ours:
  pop ecx
  ret
 }
}
static bool patchFindText(BYTE* code){
 DWORD old;if(memcmp(code,findTextBytes,9)||!VirtualProtect(code,9,PAGE_EXECUTE_READWRITE,&old))return false;
 BYTE jump[9]={0xE9,0,0,0,0,0x90,0x90,0x90,0x90};*(DWORD*)(jump+1)=(DWORD)findText-(DWORD)code-5;
 memcpy(code,jump,9);VirtualProtect(code,9,old,&old);FlushInstructionCache(GetCurrentProcess(),code,9);return true;
}
// All states are in one ring. +0Ch name, +1Ch to +20h its keys (16 bytes each, the text first), +2Ch the number of the one shown.
static BYTE** optionStates=(BYTE**)0xFCAE08;
static BYTE* stateOf(const char* name){
 BYTE* head=*optionStates;if(!head)return nullptr;head+=4;
 for(BYTE* n=*(BYTE**)head;n&&n!=head;n=*(BYTE**)n)if(*(char**)(n+0xC)&&!strcmp(*(char**)(n+0xC),name))return *(DWORD*)(n+0x20)-*(DWORD*)(n+0x1C)==32?n:nullptr;
 return nullptr;
}
static char* stateKey(BYTE* state,int i){return *(char**)(*(BYTE**)(state+0x1C)+16*i);}
static void showValue(int row){ // The other key gets the new text and is shown: the game fades from one to the other. Its font has no degree sign.
 static const wchar_t *turns[]={L"Snap 15",L"Snap 30",L"Snap 45",L"Smooth 60",L"Smooth 100",L"Smooth 150"},*shades[]={L"Off",L"Low",L"Medium",L"High"};
 BYTE* s=stateOf(rows[row].state);if(!s)return;
 DWORD& shown=*(DWORD*)(s+0x2C);shown=shown?0:1;wchar_t* t=valueTexts[row][!strcmp(stateKey(s,shown)+3,"_OFF")];int v=settings[row].now;
 if(row==0)wcscpy_s(t,16,turns[v]);else if(row==1)swprintf_s(t,16,L"%d%%",40+15*v);else if(row==2)wcscpy_s(t,16,shades[v]);else swprintf_s(t,16,L"%d cm",v);
}
typedef bool(__cdecl* CommandFn)(const char*); // what a button of the menu runs, with the rest of its text
static CommandFn origToggle[4],origOpen,origClose,origPrepare,origQuit;static bool quitAsked;
static void showPage(bool on){
 char name[4]="GUI";const char* from=on?"GUI":"VR";
 for(int i=0;i<4;i++){BYTE* s=stateOf(rows[i].state);if(!s||strncmp(stateKey(s,0),from,strlen(from))||strncmp(stateKey(s,1),from,strlen(from))){note("Options page not as expected (%s)",rows[i].state);if(on)return;}}
 optionPage=on;
 for(int i=0;i<4;i++)if(BYTE* s=stateOf(rows[i].state)){if(on)sprintf_s(name,"VR%d",i);memcpy(stateKey(s,0),name,3);memcpy(stateKey(s,1),name,3);if(on)showValue(i);}
 if(!on)origPrepare(""); // the game shows its own On and Off again
}
// The left half of a value goes one back, everything else in the row one on.
static void changeSetting(int i){
 float at=input->pointing?input->x/ *pointerWide:0;bool back=i<4&&at>valueMiddle-.09f&&at<valueMiddle;
 Setting& s=settings[i];int v=s.now+(back?-s.step:s.step);setSetting(s,v>s.most?s.least:v<s.least?s.most:v);if(i<4)showValue(i);
}
static void resetSettings(){for(int i=0;i<5;i++)if(settings[i].now!=settings[i].normal){setSetting(settings[i],settings[i].normal);if(i<4)showValue(i);}}
// The picture of the controls (vr.h) lies over our page: whatever the page is told to do then only closes the picture.
static bool closeControls(){const bool was=controlsPage;controlsPage=false;return was;}
template<int row> static bool __cdecl toggleRow(const char* rest){if(!optionPage)return origToggle[row](rest);if(!closeControls())changeSetting(row);return true;}
static bool __cdecl prepareRows(const char* rest){return optionPage||origPrepare(rest);}
static bool __cdecl openScreen(const char* name){
#ifdef HP6VR_TEST
 note("menu page %s",name);
#endif
 if(strstr(name,"Noticeboard"))quitAsked=false;
 bool fifth=strstr(name,".ScreenControllerConfig")!=nullptr;
 if(!optionPage){if(!fifth||!vrMenu())return origOpen(name);valueMiddle=strstr(name,"FrontEnd")?.684f:.608f;showPage(true);return true;}
 if(closeControls())return true;
 if(fifth)changeSetting(4);
 else if(strstr(name,".ScreenResolutionScreen"))controlsPage=true;
 else{showPage(false);if(strcmp(name,"ScreenMainMenu"))return origOpen(name);} // the main menu's Options go back this way: one page back is enough
 return true;
}
static bool __cdecl closeScreen(const char* rest){if(!optionPage)return origClose(rest);if(!closeControls())showPage(false);return true;}
static bool __cdecl quitGame(const char* rest){quitAsked=true;return origQuit(rest);} // Save and Quit; in a club: back to its notice board
// The game's table of commands: name, function. It is read when the game starts, so this has to run before that.
static void** commandTable=(void**)0x87B0CC;
static bool patchCommands(){
 struct{const char* name;CommandFn hook,*original;}ours[]={{"Presentation.ToggleSubtitles",toggleRow<0>,origToggle},{"Presentation.ToggleCameraControlsX",toggleRow<1>,origToggle+1},
  {"Presentation.ToggleCameraControlsY",toggleRow<2>,origToggle+2},{"Presentation.ToggleFlightControls",toggleRow<3>,origToggle+3},{"Presentation.PrepareOptionsFromSaveGame",prepareRows,&origPrepare},
  {"Presentation.Screens.ActivateScreenWithFocus",openScreen,&origOpen},{"Presentation.Screens.DeactivateScreenWithFocus",closeScreen,&origClose},{"Presentation.QuitGame",quitGame,&origQuit}};
 int found=0;for(int i=0;i<63;i++)for(auto& o:ours)if(!strcmp((char*)commandTable[i*2],o.name)&&patchSlot(commandTable+i*2+1,o.hook,o.original))found++;
 return found==8;
}
