// The VR controllers that take the place of the mouse and the keys in the game's lessons and hints; pictures.py draws them. The game reads its
// pictures from its files into memory and makes textures of them there. Right before that, ours go over those of the same name and size.
static BYTE* readPictureCall=(BYTE*)0x63ECAD;static bool(__stdcall* readPicture)(void*,BYTE*,DWORD);
static const BYTE* ourPictures;static DWORD ourPicturesSize;extern "C" IMAGE_DOS_HEADER __ImageBase;
static bool loadPictures(){
 HMODULE self=(HMODULE)&__ImageBase;HRSRC r=FindResourceW(self,MAKEINTRESOURCEW(1),(LPCWSTR)RT_RCDATA);if(!r)return false;
 ourPictures=(const BYTE*)LockResource(LoadResource(self,r));ourPicturesSize=SizeofResource(self,r);return ourPictures!=nullptr;
}
// The game's file: "SHPI", at +14h where the picture is. There: kind (62h: DXT5) and how far on its name follows, width, height, at +10h the blocks.
static bool __stdcall readOurPicture(void* out,BYTE* file,DWORD size){
 BYTE *p=nullptr,*name=nullptr;
 if(size>0x40&&!memcmp(file,"SHPI",4)&&*(DWORD*)(file+0x14)<size-0x20){
  p=file+*(DWORD*)(file+0x14);DWORD kind=*(DWORD*)p,left=(DWORD)(file+size-p);
  if((kind&0xFF)==0x62&&(kind>>8)+8<left&&*(DWORD*)(p+(kind>>8))==0x70)name=p+(kind>>8)+4;
 }
 // Ours: name, width, height, bytes that follow; then in turns how many empty blocks, how many that follow.
 if(name)for(const BYTE *o=ourPictures,*next;o+32<=ourPictures+ourPicturesSize&&*o;o=next){
  next=o+32+*(DWORD*)(o+28);if(strncmp((char*)o,(char*)name,24)||*(DWORD*)(o+24)!=*(DWORD*)(p+4))continue;
  static const BYTE empty[16]={0,0,0,0,0,0,0,0,0xB4,0xE6,0xB4,0xE6}; // the colour of the outlines, so nothing dark bleeds in
  BYTE *to=p+16,*end=to+*(WORD*)(p+4)**(WORD*)(p+6);if(end>file+size)break;
  for(o+=32;o<next;){WORD skip=*(WORD*)o,n=*(WORD*)(o+2);o+=4;for(;skip&&to<end;skip--,to+=16)memcpy(to,empty,16);n=(WORD)min((int)n,(int)(end-to)/16);memcpy(to,o,n*16);to+=n*16;o+=n*16;}
  static bool told;if(!told){told=true;note("frame %u: first controller picture: %s",frameNo,name);}
  break;
 }
 return readPicture(out,file,size);
}