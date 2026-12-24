// Controllers. Buttons and sticks come from SteamVR Input (hp6vr_actions.json), so they can be changed in SteamVR's own settings.
// The game gets them as the mouse and keyboard it was made for. Action set, trigger hysteresis and the 2D screen's pointer as in HP2VR.
enum{Trigger=1,Confirm=2,Menu=4,Target=8,Nick=16,Shield=32,Sprint=64,Centre=128,Grab=256,Previous=512};
struct Hands{float lx,ly,rx,trigger;DWORD held;DWORD tracked;Pose right;DWORD leftTracked;Pose left;}; // sticks -1 to 1; right, left: where the controllers are
static vr::IVRInput* vrInput;static vr::VRActionSetHandle_t actionSet;
static const struct{const char* name;DWORD bit;}buttonActions[]={{"confirm",Confirm},{"menu",Menu},{"target",Target},{"nick",Nick},{"shield",Shield},{"sprint",Sprint},{"centre",Centre},{"grab",Grab},{"previous",Previous}};
static vr::VRActionHandle_t moveAction,turnAction,castAction,buttonAction[9];
static void startHands(void*(*get)(const char*,vr::EVRInitError*)){
 vr::EVRInitError e;vrInput=(vr::IVRInput*)get(vr::IVRInput_Version,&e);
 char name[64];
 bool ok=vrInput&&!vrInput->SetActionManifestPath(steamPath(L"hp6vr_actions.json"))&&!vrInput->GetActionSetHandle("/actions/main",&actionSet)
  &&!vrInput->GetActionHandle("/actions/main/in/move",&moveAction)&&!vrInput->GetActionHandle("/actions/main/in/turn",&turnAction)&&!vrInput->GetActionHandle("/actions/main/in/cast",&castAction);
 for(int i=0;i<9&&ok;i++){sprintf_s(name,"/actions/main/in/%s",buttonActions[i].name);ok=!vrInput->GetActionHandle(name,&buttonAction[i]);}
 note("controllers %s",ok?"ready":"FAILED: hp6vr_actions.json missing or refused");if(!ok)vrInput=nullptr;
}
static Hands readHands(const vr::TrackedDevicePose_t* poses){
 Hands h={};if(!vrInput||(overlays->IsDashboardVisible()&&headset->IsSteamVRDrawingControllers()))return h; // SteamVR has the controllers while its laser is on
 vr::VRActiveActionSet_t set={};set.ulActionSet=actionSet;if(vrInput->UpdateActionState(&set,sizeof(set),1))return h;
 auto analog=[](vr::VRActionHandle_t a){vr::InputAnalogActionData_t d;return !vrInput->GetAnalogActionData(a,&d,sizeof(d),vr::k_ulInvalidInputValueHandle)&&d.bActive?d:vr::InputAnalogActionData_t();};
 auto m=analog(moveAction);h.lx=m.x;h.ly=m.y;h.rx=analog(turnAction).x;h.trigger=analog(castAction).x;
 for(int i=0;i<9;i++){vr::InputDigitalActionData_t d;if(!vrInput->GetDigitalActionData(buttonAction[i],&d,sizeof(d),vr::k_ulInvalidInputValueHandle)&&d.bActive&&d.bState)h.held|=buttonActions[i].bit;}
 auto place=[&](vr::ETrackedControllerRole role,Pose& p)->DWORD{DWORD id=headset->GetTrackedDeviceIndexForControllerRole(role);
  if(id>=vr::k_unMaxTrackedDeviceCount||!poses[id].bPoseIsValid)return 0;memcpy(&p,&poses[id].mDeviceToAbsoluteTracking,sizeof(p));return 1;};
 h.tracked=place(vr::TrackedControllerRole_RightHand,h.right);h.leftTracked=place(vr::TrackedControllerRole_LeftHand,h.left);
 return h;
}
// Where the controller points on the 2D screen, 0 to 1 from the left and from the top. False: past its edge.
static bool pointAt(const Pose& hand,float& x,float& y){
 Pose h=times(inverse(centre),hand);float dz=h.m[2][2];if(dz<.01f||h.m[2][3]<=-screenAway)return false;
 float t=(h.m[2][3]+screenAway)/dz;x=.5f+(h.m[0][3]-t*h.m[0][2])/screenWide;y=.5f-(h.m[1][3]-t*h.m[1][2])/(screenWide*windowHeight/windowWidth);
 return x>=0&&x<=1&&y>=0&&y<=1;
}
static float vignetteNow;                 // how dark the edges of the view are, 0 to 1
static const float countsPerMetre=1400;  // the lesson takes 200 to 400 counts per stroke: 15 to 28 cm
static const float degree=3.14159265f/180;
// The stick that turns, as in HP2VR: in steps, which need the stick back in the middle, or smoothly. Returns how far to the right, in radians.
static float turnBy(float stick,float seconds,bool play){
 static bool turned;float q=fabsf(stick);if(!play){turned=true;return 0;}if(q<.3f)turned=false;
 if(optTurn>2)return q>.2f?copysignf((q-.2f)/.8f*(optTurn==3?60:optTurn==4?100:150)*degree*seconds,stick):0;
 if(q<.7f||turned)return 0;turned=true;return copysignf(15*(optTurn+1)*degree,stick);
}
static const float wandLength=.15f;      // the point that draws the gesture is in front of the hand, so the wrist counts as well
// The game ignores mouse movement of a few counts, so small amounts are saved up. Returns what to send now.
static LONG saveUp(float& saved,float more,float least){saved+=more;if(fabsf(saved)<least)return 0;LONG n=(LONG)saved;saved-=n;return n;}
// Broom: the mouse sets Harry's place in the picture, and he stays there. So he flies where the controller points, as if it were the handle.
static const float flightCounts=584;     // counts for 45 degrees, measured in the first flight
static const float flightWide=.45f,flightHigh=.35f; // tangents: the game lets him go about this far from the middle
// shortcut: takes him to be in the middle when the flight starts; read his real place from the game if he drifts away from the hand.
static void steerBroom(const Pose& hand,float seconds,bool start){
 static LONG at[2];if(start)at[0]=at[1]=0;
 Pose h=times(inverse(centre),hand);float z=h.m[2][2];if(z<.2f)return;
 float x=max(-flightWide,min(flightWide,-h.m[0][2]/z)),y=max(-flightHigh,min(flightHigh,-h.m[1][2]/z));
 LONG want[2]={(LONG)(x*flightCounts),(LONG)(-y*flightCounts)},most=max(6L,(LONG)(1500*seconds)); // steps under 6 counts are lost in the game
 for(int i=0;i<2;i++){LONG n=want[i]-at[i];if(abs(n)<6)continue;n=max(-most,min(most,n));at[i]+=n;InterlockedExchangeAdd(i?&input->dy:&input->dx,n);}
}
// What floats goes where the wand points, and 15 times as far out or in as the hand goes along the wand: an arm is too short for the way.
// The stick pushes it, too, and is taken from Harry, who stands still.
static void leadFloating(Hands& h,float seconds){
 static float away,angle,aside,was[3];const float* p=h.tracked?floatingBody():nullptr;if(!p){leading=false;return;}
 const Pose w=times(inverse(centre),h.right);const float hand[3]={w.m[0][3],w.m[1][3],w.m[2][3]};
 const float x=nowEyes[0]-seat[2]*hand[0]-seat[0]*hand[2],z=nowEyes[2]+seat[0]*hand[0]-seat[2]*hand[2]; // the hand in the world
 if(!leading){away=hypotf(p[0]-x,p[2]-z);aside=0;memcpy(was,hand,12);leading=true;}
 for(int i=0;i<3;i++){away-=(hand[i]-was[i])*w.m[i][2]*15;was[i]=hand[i];}
 if(fabsf(h.ly)>.4f)away+=3*h.ly*seconds;if(fabsf(h.lx)>.4f)aside+=h.lx*seconds;h.lx=h.ly=0;
 away=max(2.f,min(7.f,away));if(hypotf(w.m[0][2],w.m[2][2])>.3f)angle=atan2f(-w.m[0][2],w.m[2][2]); // straight up it points nowhere
 const float s=sinf(angle+aside),c=cosf(angle+aside);leadTo[0]=x+away*(seat[0]*c-seat[2]*s);leadTo[1]=z+away*(seat[2]*c+seat[0]*s);
}
// It is thrown as in other VR games: a swing, and the trigger let go in it. For the game any way up with the button down throws, however slowly, so it gets that way
// from here, and none from the hand. The arm still swings from the spell when the thing goes up, so for the first seconds letting go only lets it down.
static const float throwTime=.35f,throwAfter=2,swingSpeed=1;static float throwing; // seconds; seconds; metres a second; for how long the game still gets that way
static void watchSwing(bool up,bool pull,const Pose& tip,float seconds){
 static float floats,fast,speed[3],was[3];static bool pulled;
 for(int i=0;i<3;i++){speed[i]+=((tip.m[i][3]-was[i])/max(.001f,seconds)-speed[i])*min(1.f,seconds/.03f);was[i]=tip.m[i][3];}
 fast=max(sqrtf(dot(speed,speed)),fast*(1-seconds/.15f));throwing=up?throwing-seconds:0;floats=up?floats+seconds:0; // a hand is past its fastest when it lets go
 if(pulled&&!pull&&floats>throwAfter&&fast>swingSpeed)throwing=throwTime;pulled=pull;
}
// Has the hand drawn a circle, either way round? Counts by how much its way has turned, every 2 cm; a sharp turn back is another gesture, and so is a flat loop.
static bool circled(float right,float up,bool start){
 static float at[2],was[2],lo[2],hi[2],last,sum;if(start){at[0]=at[1]=was[0]=was[1]=sum=0;last=9;}
 at[0]+=right;at[1]+=up;const float x=at[0]-was[0],y=at[1]-was[1];if(hypotf(x,y)<.02f)return false;
 const float way=atan2f(y,x),by=last>4?0:atan2f(sinf(way-last),cosf(way-last));last=way;sum=fabsf(by)>2?0:sum+by;
 for(int i=0;i<2;i++){was[i]=at[i];lo[i]=sum?min(lo[i],at[i]):at[i];hi[i]=sum?max(hi[i],at[i]):at[i];}
 if(fabsf(sum)<5)return false;sum=0;const float wide=hi[0]-lo[0],high=hi[1]-lo[1];return min(wide,high)>.4f*max(wide,high);
}
// In a duel the game wants the gestures (a circle clockwise: Expelliarmus, to and fro, up and down) without the mouse button, which casts Stupefy when it
// is let go. The player holds the trigger for all of them, so the hand decides: the button goes down once it rests for .3 s, and not at all once it has
// drawn 40 cm. A trigger let go before that is a click. Gives back whether the button is down.
// The game takes a circle only when it is drawn in 1.25 s, too fast for an arm. So it gets one of its own when the hand has drawn one, after the Stupefy that was charged meanwhile.
// Outside duels the button stays with the trigger. Reparo wants circles on end, none slower than a second: the game gets them from the hand's first circle until it rests or lets go.
static const float circleTime=.8f;static float circleAt=circleTime,circleEnd=circleTime; // for how long the game has been getting them, and until when
static bool duelButton(bool pull,bool duel,const Pose& tip,const Pose& l,float seconds){
 static float way,rests,held,click,was[3];static bool pulled,charging;float d[3];for(int i=0;i<3;i++){d[i]=tip.m[i][3]-was[i];was[i]=tip.m[i][3];}
 click-=seconds;
 if(!pull){if(!duel)circleAt=circleEnd;if(pulled&&!charging&&(way<.4f||held<.3f))click=.1f;pulled=charging=false;return click>0;}
 if(!pulled){way=rests=held=0;pulled=true;circled(0,0,true);return click>0;}
 const float step=sqrtf(dot(d,d));way+=step;held+=seconds;rests=step<.12f*seconds?rests+seconds:0;charging|=way<.4f&&rests>=.3f;
 if(circled(d[0]*l.m[0][0]+d[2]*l.m[2][0],d[1],false)&&circleAt>=circleEnd){circleAt=charging&&duel?-1.f:0;circleEnd=circleTime;charging=false;way=1;}
 if(!duel&&rests<.3f&&circleAt<circleEnd&&circleEnd-circleAt<.2f)circleEnd+=circleTime;
 return charging||click>0;
}
static void useHands(Hands h,const Pose& head,bool flat,float seconds){
 static DWORD stale;static bool wasFlat,active,trigger;static float gx,gy,rx,ry;static Pose before;static bool drawing;
 bool any=h.tracked||h.held||h.trigger||h.lx||h.ly||h.rx;
 if(!any&&!active){walkPart=1;vignetteNow=0;brewing=false;return;}
 active=any;trigger=h.trigger>(trigger?.35f:.7f);DWORD held=h.held|(trigger?Trigger:0);
 // Held while the picture changes between screen and world: means nothing until it was let go. A skips only with a new press.
 if(flat!=wasFlat)stale=held;wasFlat=flat;stale&=held;held&=~stale;
 static DWORD last;if(held&~last&Centre)centreView();last=held;
 // First person: the right stick turns the player. The game's camera is led to where he looks, so Harry walks and casts that way;
 // while it lags behind, the stick is turned to fit it.
 bool me=firstPerson&&!flat;float lead=0,rise=0,cameraRight=0,turn=turnBy(h.rx,seconds,me);
 if(me){
  float across,up;if(turn)turnSeat(turn);
  Pose l=levelled(head);cameraIs(across,up);cameraRight=across;lead=atan2f(-l.m[0][2],l.m[2][2])-across;lead=atan2f(sinf(lead),cosf(lead));
  rise=max(-.5f,min(.1f,asinf(max(-1.f,min(1.f,-head.m[1][2])))-.15f))-up; // the game's own camera looks down a little
 }
 if(me)leadFloating(h,seconds);else leading=false;
 // Potions: the controller and the left stick go to potions.h. While the game takes no step of the potion, the trigger clicks as in a menu.
 bool brew=potions&&!flat&&h.tracked&&(tableAhead[0]||tableAhead[2])&&frameNo-brewStepAt<15;if(brew){brewHand(h.right,held&(Trigger|Grab),h.ly,seconds);h.lx=h.ly=0;}else brewing=false;
 if(potions){brewSkip=held&Confirm?brewSkip+(brew?seconds:0):0;if(brewSkip<0)held&=~Confirm;} // A held for a second skips the potion, and does nothing more until it is let go
 float s=sinf(lead),c=cosf(lead),right=h.lx*c+h.ly*s,ahead=h.ly*c-h.lx*s;const float push=.4f;
 bool walk=me&&hypotf(h.lx,h.ly)>push,duel=me&&inDuel();if(duel)shakeFree(held&Trigger);
 // With the wand out he faces where the player looks: a spell finds nothing behind his back, and after a step back or aside he stood that way. The game keeps
 // turning him back to where he went, or to his target: 35 degrees are left to it.
 if(walk&&!duel)turnHarry(lead+cameraRight+atan2f(h.lx,h.ly));else if(me&&!duel&&held&Trigger)turnHarry(lead+cameraRight,.82f);
 auto key=[&](int k,bool down){input->keys[k]=down?0x80:0;};
 key(DIK_W,ahead>push);key(DIK_S,ahead<-push);key(DIK_D,right>push);key(DIK_A,right<-push);
 // In a duel Q and E are a leap to the left and to the right: each grip leaps to its side. Shift is a shield there instead of running.
 key(DIK_SPACE,held&Confirm);key(DIK_ESCAPE,held&Menu);key(DIK_E,held&Target||(duel&&held&Grab));key(DIK_Q,held&Previous);key(DIK_N,held&Nick);
 static bool sprint;static DWORD lastSprint;if(held&~lastSprint&Sprint)sprint=!sprint;lastSprint=held;if(duel||hypotf(h.lx,h.ly)<push)sprint=false;key(DIK_LSHIFT,sprint);
 // Full speed when the stick was pressed. Once it is let go the game takes a second and a half to bring him to a stand; he keeps his pace until then, or he would dash and be heard running.
 static float stopping;stopping=walk?1.5f:stopping-seconds;if(walk)walkPart=min(1.f,hypotf(h.lx,h.ly))*(sprint||duel?1:.4f+.15f*optWalk);else if(stopping<=0)walkPart=1;
 // Dark edges while walking or turning (vr.h shows them), at once with a turn in steps.
 float dark=optVignette/3.f*(turn?1:walk?walkPart:0);vignetteNow+=(dark-vignetteNow)*min(1.f,seconds*(dark>vignetteNow?10:4));if(turn&&optTurn<3)vignetteNow=dark;
 const Pose l=levelled(times(centre,head));Pose tip=h.right;for(int i=0;i<3;i++)tip.m[i][3]-=tip.m[i][2]*wandLength;
 const bool up=me&&floating();watchSwing(up,held&Trigger,tip,seconds);const bool thrown=throwing>0;
 if(thrown){ // 420 counts. It flies the way he faces: on along the line from his eyes, over what the player held it in front of
  InterlockedExchangeAdd(&input->dy,-(LONG)(1200*seconds));
  if(const float* p=floatingBody()){const float x=p[0]-nowEyes[0],z=p[2]-nowEyes[2];turnHarry(atan2f(z*seat[0]-x*seat[2],x*seat[0]+z*seat[2]));}
 }
 bool press=held&Trigger&&!brew;const bool gestures=duel&&!heldBySpell(),chosen=duelButton(press&&(duel?gestures:me&&!up),duel,tip,l,seconds);if(gestures)press=chosen;
 if(circleAt<circleEnd){
  auto at=[](float t,int i){const float a=6.2832f/circleTime*max(0.f,min(circleEnd,t));return (LONG)(180*(i?1-cosf(a):sinf(a)));};
  if(gestures||!duel)for(int i=0;i<2;i++)InterlockedExchangeAdd(i?&input->dy:&input->dx,at(circleAt+seconds,i)-at(circleAt,i));
  circleAt+=seconds;gx=gy=0;
 }
 // In the game a floating thing stays up until the right button: here letting go of the trigger lets it down.
 input->buttons=(BYTE)((press||thrown?1:0)|(held&Shield||(up&&!(held&Trigger)&&!thrown)?2:0));
 float x,y;input->pointing=0;
 if(brew){input->x=input->y=-1000;input->pointing=1;} // the game's own pointer would hang on the HUD
 if(flat&&h.tracked&&pointAt(h.right,x,y)){input->x=x**pointerWide;input->y=y**pointerHigh;input->pointing=1;}
 // The game takes a click beside the rows for one on the chosen row. On "Back", which every page has in its lowest fifth (Clubs: 81% down, above it on Profiles "Delete Profile": 76%), it means back.
 // On our own page "Defaults" stands beside it.
 static bool pulled,back,reset;bool pull=flat&&held&Trigger;if(!pull)back=reset=false;
 else if(!pulled&&input->pointing&&y>.79f&&frameNo-backSeen<4){reset=optionPage&&!controlsPage&&x>valueMiddle-.155f;back=!reset;if(reset)resetSettings();}
 pulled=pull;if(back||reset)input->buttons&=~1;if(back)key(DIK_ESCAPE,true);
 // Spells: while the trigger is held, the arm moves the mouse. That turns the game's camera, too, but not the view.
 static bool wasBroom;bool fly=broom&&!flat&&h.tracked;if(!flat&&!broom)wasBroom=false; // a pause is no new flight
 bool cast=!flat&&!fly&&!potions&&h.tracked&&(held&Trigger);
 if(cast){
  if(!drawing){before=tip;gx=gy=0;}
  float d[3];for(int i=0;i<3;i++)d[i]=tip.m[i][3]-before.m[i][3];before=tip;
  if(circleAt<circleEnd||up)d[0]=d[1]=d[2]=0;
  const float counts=countsPerMetre*(duel?1.5f:1);
  if(LONG n=saveUp(gx,(d[0]*l.m[0][0]+d[2]*l.m[2][0])*counts,1))InterlockedExchangeAdd(&input->dx,n);
  if(LONG n=saveUp(gy,-d[1]*counts,1))InterlockedExchangeAdd(&input->dy,n);
 }else if(fly){steerBroom(h.right,seconds,!wasBroom);wasBroom=true;}
 if(me&&!fly&&!duel&&!fixedCamera&&(!cast||up)&&!thrown){ // in a duel that camera is fixed on the opponent
  const float near4=.07f; // 4 degrees: the smallest step the mouse can make
  if(LONG n=saveUp(rx,fabsf(lead)>near4&&!newView?lead*8:0,12))InterlockedExchangeAdd(&input->dx,n);
  if(LONG n=saveUp(ry,fabsf(rise)>near4&&!up?-rise*8:0,12))InterlockedExchangeAdd(&input->dy,n);
 }
 drawing=cast;
}