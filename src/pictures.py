# Draws the VR controllers that take the place of the mouse and the keys in the game's lessons and hints, and packs them into pictures.bin,
# which build.cmd puts into d3d9.dll (pictures.h uses it). Run it again only after a change here: python pictures.py [sheet.png]. Needs Pillow and numpy.
# Everything is drawn here; only the names, the sizes and the places of the pictures are those the game asks for.
import math,os,struct,sys
import numpy as np
from PIL import Image,ImageChops,ImageDraw,ImageFilter,ImageFont

DARK,BODY,LIGHT,LINE,LIT,BRASS=(46,16,14),(93,35,31),(140,66,56),(231,216,168),(240,230,196),(176,146,78)
W,H=640,1040 # the master drawings, shown at a tenth of that

def shape(draw,fill,line=14,light=None):
    """One part of the controller: draw(d, colour, grow) puts its outline on a mask."""
    out=Image.new('RGBA',(W,H));big,small=Image.new('L',(W,H)),Image.new('L',(W,H))
    draw(ImageDraw.Draw(big),line);draw(ImageDraw.Draw(small),0)
    out.paste(LINE+(255,),(0,0),big);inside=Image.new('RGB',(W,H),fill)
    if light:
        # Brighter at the upper left, darker at the rim, as if it were round.
        soft=np.asarray(small.filter(ImageFilter.GaussianBlur(38)),float)/255;y,x=np.mgrid[0:H,0:W]
        k=np.clip((soft-.55)*2.2,0,1)*np.clip(1.15-(x*.5+y*.35)/520,0,1);a=np.asarray(fill,float)+(np.asarray(light,float)-np.asarray(fill,float))*k[...,None]
        a*=(.62+.38*np.clip(soft*1.6-.45,0,1))[...,None];inside=Image.fromarray(np.uint8(np.clip(a,0,255)))
    out.paste(inside,(0,0),small);return out

def oval(x,y,rx,ry):return lambda d,g:d.ellipse((x-rx-g,y-ry-g,x+rx+g,y+ry+g),fill=255)
def poly(points,r):
    def draw(d,g):
        d.polygon(points,fill=255)
        for a,b in zip(points,points[1:]+points[:1]):d.line((a,b),fill=255,width=2*(r+g))
        for x,y in points:d.ellipse((x-r-g,y-r-g,x+r+g,y+r+g),fill=255)
    return draw

def controller(lit=False,left=False,stick=False,grip=False):
    im=Image.new('RGBA',(W,H))
    def add(p):im.alpha_composite(p)
    ring=shape(oval(320,250,268,212),BODY,14,LIGHT);hole=Image.new('L',(W,H));oval(320,262,186,132)(ImageDraw.Draw(hole),0)
    rim=Image.new('L',(W,H));oval(320,262,186,132)(ImageDraw.Draw(rim),12);ring.paste(LINE+(255,),(0,0),rim);ring.putalpha(ImageChops.subtract(ring.getchannel('A'),hole))
    add(ring)
    add(shape(poly([(275,470),(405,470),(430,930),(330,955)],58),BODY,14,LIGHT))                 # the handle
    add(shape(poly([(232,640),(262,640),(286,800),(262,800)],20),LIT if grip else DARK,12))      # the grip
    add(shape(poly([(250,250),(390,250),(400,360),(240,360)],44),LIT if lit else DARK,14))       # the trigger
    add(shape(oval(320,450,216,168),BODY,14,LIGHT))                                              # the face with stick and buttons
    add(shape(oval(400,440,82,68),LIT if stick else BRASS,13));add(shape(oval(400,436,40,32),DARK,0))
    for x,y in((228,398),(218,500)):add(shape(oval(x,y,38,32),BRASS,10))
    return im.transpose(Image.FLIP_LEFT_RIGHT) if left else im

def arrow(size,angle,colour=(255,255,255)):
    s=size*8;im=Image.new('RGBA',(s,s));d=ImageDraw.Draw(im)
    for g,c in((s//14,DARK),(0,colour)):
        d.polygon([(s*.08-g*.4,s*.5),(s*.52+g,s*.14-g*1.2),(s*.52+g,s*.86+g*1.2)],fill=c);d.rectangle((s*.5,s*.36-g,s*.92+g,s*.64+g),fill=c)
    return im.rotate(angle,Image.BICUBIC).resize((size,size),Image.LANCZOS)

def small(im,w,h):
    """Shrunk without the colour of the empty part bleeding in."""
    a=np.asarray(im,float);p=a.copy();p[...,:3]*=a[...,3:]/255;p=np.stack([np.asarray(Image.fromarray(p[...,i].astype('f4')).resize((max(1,round(w)),max(1,round(h))),Image.LANCZOS)) for i in range(4)],-1)
    k=np.clip(p[...,3:],1e-3,255);p[...,:3]=p[...,:3]*255/k;return Image.fromarray(np.uint8(np.clip(p,0,255)),'RGBA')

def put(sheet,im,x,y,w,h):sheet.alpha_composite(small(im,w,h),(max(0,round(x-w/2)),max(0,round(y-h/2))))

def instead(sheet,box,im):
    """A controller where the game has a mouse. Some sheets are shown stretched: the mouse, 51 by 93 when it is not, tells how much."""
    x0,y0,x1,y1=box;h=(y1-y0)*1.12;put(sheet,im,(x0+x1)/2,(y0+y1)/2,h*W/H*((x1-x0)/(y1-y0))/(51/93),h)

def ring(sheet,x,y,rx,ry):
    k=6;im=Image.new('RGBA',(round(2*rx+8)*k,round(2*ry+8)*k),(255,255,255,0));ImageDraw.Draw(im).ellipse((3*k,3*k,im.width-3*k,im.height-3*k),outline=(255,255,255,255),width=int(2.2*k))
    put(sheet,im,x,y,im.width/k,im.height/k)

def stick(size,arrows='lrud',click=False):
    """The left stick from above, with the ways to push it, or a downward arrow for pressing it."""
    k=size*8;im=Image.new('RGBA',(k,k));d=ImageDraw.Draw(im);c=k/2;r=k*(.27 if arrows else .4)
    for q,colour in((r,LINE),(r*.88,DARK),(r*.74,LIT),(r*.5,(214,196,146)),(r*.42,LIT)):d.ellipse((c-q,c-q,c+q,c+q),fill=colour)
    for a,(dx,dy,turn) in{'l':(-1,0,0),'r':(1,0,180),'u':(0,-1,-90),'d':(0,1,90)}.items():
        s=int(k*.23);b=arrow(max(8,s),turn,(255,255,255) if a in arrows else (150,120,100))
        if arrows:im.alpha_composite(b,(int(c+dx*k*.385-s/2),int(c+dy*k*.385-s/2)))
    if click:s=int(r*1.2);im.alpha_composite(arrow(s,90,BODY),(int(c-s/2),int(c-s/2)))
    return im.resize((size,size),Image.LANCZOS)

def letter(size,text):
    """A round button with its letter, as the game draws numbered buttons."""
    k=size*8;im=Image.new('RGBA',(k,k));d=ImageDraw.Draw(im);d.ellipse((0,0,k-1,k-1),fill=DARK);d.ellipse((k*.035,k*.035,k*.965,k*.965),fill=LINE);d.ellipse((k*.1,k*.1,k*.9,k*.9),fill=BODY)
    d.text((k/2,k*.49),text,font=ImageFont.truetype('georgiab.ttf',int(k*(.62 if len(text)==1 else .42))),fill=LIT,anchor='mm');return im.resize((size,size),Image.LANCZOS)

def turning(sheet,x,y,r):
    """Two bent arrows over the controller: turn the wrist, either way."""
    k=8;s=int(2*r*k*1.3);im=Image.new('RGBA',(s,s));d=ImageDraw.Draw(im);c=s/2;q=r*k
    for g,colour in((k*1.2,DARK),(0,(255,255,255))):
        for a0,a1,end,way in((198,250,198,-1),(290,342,342,1)):
            d.arc((c-q-g,c-q-g,c+q+g,c+q+g),a0-g/3,a1+g/3,fill=colour,width=int(k*3.4+2*g))
            t=math.radians(end);px,py=c+(q-k*1.7)*math.cos(t),c+(q-k*1.7)*math.sin(t);tx,ty=-math.sin(t)*way,math.cos(t)*way;nx,ny=math.cos(t),math.sin(t);n=k*5+g*1.4;l=k*8+g*1.6
            d.polygon([(px+tx*l,py+ty*l),(px+nx*n-tx*g,py+ny*n-ty*g),(px-nx*n-tx*g,py-ny*n-ty*g)],fill=colour)
    put(sheet,im,x,y,s/k,s/k)

off,on,left,shield,walk=controller(),controller(lit=True),controller(left=True),controller(lit=True,left=True),controller(left=True,stick=True)
pictures=[]
def picture(name,w,h,draw):im=Image.new('RGBA',(w,h));draw(im);pictures.append((name,im))
def frames(name,w,h,*parts,rings=()):
    def draw(im):
        for r in rings:ring(im,*r)
        for box,what in parts:instead(im,box,what)
    picture(name,w,h,draw)
def whole(name,w,h,make):picture(name,w,h,lambda im:im.alpha_composite(make,((w-make.width)//2,(h-make.height)//2)))

# The spells and the potions. Every movement counts only while the trigger is held (in the game's own pictures some need no button).
frames('KB_PT_PC_CON_CHARGE',256,512,((97,9,158,119),off),((97,137,158,247),on),((97,265,158,375),on),((97,393,158,503),off))
frames('KB_PT_PC_CON_EXPEL',256,512,((110,3,150,71),on),((153,157,193,225),on),((109,311,149,379),on),((67,413,107,481),on),rings=[(129,66+128*i,39,37) for i in range(4)])
frames('KB_PT_PC_CON_HEAT',256,512,((117,24,153,157),on),((117,360,153,493),on))
frames('KB_PT_PC_CON_INCENDIO',512,512,((235,25,306,155),on),((235,362,306,492),on))
frames('KB_PT_PC_CON_LEVI',256,512,((66,18,117,112),on),((143,146,195,240),on),((66,274,117,368),on),((143,402,195,496),on))
frames('KB_PT_PC_CON_PETRIF',256,512,((113,5,150,73),on),((113,172,150,240),on),((113,261,150,329),on),((113,427,150,495),on))
frames('KB_PT_PC_CON_Protego',256,256,((102,17,154,110),left),((102,145,154,238),shield))
frames('KB_PT_PC_CON_REPARO',512,512,((224,4,299,69),on),((313,163,388,228),on),((224,313,299,378),on),((133,416,208,481),on),rings=[(259,66+128*i,78,37) for i in range(4)])
frames('KB_PT_PC_CON_SHAKE',512,512,((124,29,227,215),on),((295,285,398,471),on))
frames('KB_PT_PC_CON_STIR',512,512,((221,3,299,71),on),((151,158,229,228),on),((226,310,305,378),on),((292,414,370,483),on),rings=[(259,66+128*i,78,37) for i in range(4)])
frames('KB_PT_PC_CON_Stupefy',256,256,((102,17,153,110),off),((102,145,153,238),on))
frames('KB_PT_PC_CON_WING',1024,512,((90,66,165,202),off),((346,66,421,202),on),((559,66,634,202),on),((907,66,982,202),on),((46,322,121,458),on),((348,322,423,458),off),((602,322,677,458),off))
frames('KB_PT_PC_CON_WING_THROW',256,512,((111,48,153,123),on),((111,157,153,232),on),((111,258,153,333),on),((111,386,153,461),off))
# Two pictures, 128 high each, shown in turns; the game leaves the second one empty and so lets the keys blink.
def pour(im):
    put(im,on,131,74,58,94);turning(im,131,76,50);side=Image.new('RGBA',(H,H));side.alpha_composite(on,((H-W)//2,0));put(im,side.rotate(75,Image.BICUBIC),131,192,94,94)
picture('KB_PT_PC_CON_POUR',256,256,pour)
def move(im):
    for y,ways in((0,'lr'),(128,'ud')):put(im,walk,97,y+66,58,94);im.alpha_composite(stick(74,ways),(130,y+26))
picture('KB_PT_PC_CON_WING_MOVE',256,256,move)
# The first lesson at the Burrow.
def one(im,what):put(im,what,128,260,250,406)
picture('pc_mouse',256,512,lambda im:one(im,off));picture('mouseLMB',256,512,lambda im:one(im,on));picture('mouseRMB',256,512,lambda im:one(im,shield))
for n in('pc_WASD_keys','pc_QASD_keys','pc_arrow_keys'):whole(n,512,256,stick(250))
picture('pc_key_highlight',128,128,lambda im:None)
whole('tf_key_shift',128,128,stick(104,'',True))
# Small ones beside texts.
for n,t in(('tf_key_return','A'),('tf_key_back','B'),('tf_key_esc','B'),('tf_key_e','X'),('tf_key_q','LG'),('tf_key_n','Y')):whole(n,32,32,letter(32,t))
whole('tf_key_shift',32,32,stick(32,'',True))
for n,a in(('tf_keys_wsad','lrud'),('tf_keys_wsad_left','l'),('tf_keys_wsad_right','r')):whole(n,64,64,stick(62,a))
picture('tf_mouse',64,64,lambda im:put(im,off,32,32,39,63));picture('tf_mouse_LMB_simple',64,64,lambda im:put(im,on,32,32,39,63))

def controls():
    """The page VR Options > Controls: 1600 by 900, over the game's menu, whose colours it takes."""
    k=2;im=Image.new('RGBA',(1600*k,900*k),(13,34,35,255));d=ImageDraw.Draw(im);soft=(206,204,176)
    font=lambda size,bold=False:ImageFont.truetype('ROCKB.TTF' if bold else 'ROCK.TTF',size*k)
    def text(x,y,s,size,colour=LIT,bold=False,anchor='ls'):d.text((x*k,y*k),s,font=font(size,bold),fill=colour,anchor=anchor)
    def rule(x,y,w): # the game's line with a diamond
        d.line((x*k,y*k,(x+w)*k,y*k),fill=LINE,width=k);c=(x+w/2)*k;d.polygon([(c-9*k,y*k),(c,(y-5)*k),(c+9*k,y*k),(c,(y+5)*k)],fill=LINE)
    d.rectangle((28*k,28*k,1572*k,872*k),outline=(92,104,88),width=k)
    for x,sx in((28,1),(1572,-1)):
        for y,sy in((28,1),(872,-1)):d.line([((x+sx*70)*k,y*k),(x*k,y*k),(x*k,(y+sy*70)*k)],fill=LINE,width=3*k)
    top,h=70,430;w=h*W/H
    for c,left in((415,True),(1185,False)):
        put(im,controller(left=left),c*k,(top+h/2)*k,w*k,h*k)
        side=-1 if left else 1;at=lambda x,y:((c+side*(x-W/2)*h/H),top+y*h/H)
        # Where it is on the right controller, where the label goes (outside or towards the middle), its name, what it does.
        for (x,y),out,ly,name,lines in(((300,235),1,130,'Trigger',('Interact',) if left else ('Cast a spell','Click in menus')),((436,440),1,284,'Stick',('Walk','Press to run') if left else ('Turn','Press to centre','the view')),
         ((228,398),0,160,'Y' if left else 'B',('Nearly Headless','Nick') if left else ('Menu, back',)),((218,500),0,284,'X' if left else 'A',('Next target','or page') if left else ('Confirm, skip',)),((250,720),0,408,'Grip',('Previous target','or page') if left else ('Hold a bottle',))):
            px,py=at(x,y);way=side if out else -side;lx=c+way*(w/2+(14 if out else 22));d.line([(px*k,py*k),((lx-way*26)*k,(ly-9)*k),(lx*k,(ly-9)*k)],fill=LINE,width=2*k);d.ellipse(((px-5)*k,(py-5)*k,(px+5)*k,(py+5)*k),fill=LIT,outline=DARK,width=k)
            a='rs' if way<0 else 'ls';tx=lx+way*10;text(tx,ly,name,30,LIT,True,a)
            for i,s in enumerate(lines):text(tx,ly+37+34*i,s,30,soft,False,a)
    for x,name,lines in((66,'Spells',('Hold the right trigger and draw the','spell with your arm.','Leviosa: point and reach to steer,','swing and let go to throw.')),
     (566,'Potions',('Hold a bottle with trigger or grip:','left stick moves it, the wrist pours.','Stir in circles, fan the fire, wave','smoke away. Hold A to skip.')),
     (1066,'Duels',('Tap the right trigger to cast, hold','it still to charge. Hold it and draw','a circle: Expelliarmus. Tap the left','to shield, squeeze a grip to leap.','Caught: hold the trigger and swing.'))):
        text(x,592,name,36,LIT,True);rule(x,612,468)
        for i,s in enumerate(lines):text(x,656+40*i,s,29,soft)
    im.alpha_composite(letter(34*k,'B'),(740*k,812*k));text(786,839,'Back',30)
    return im.resize((1600,900),Image.LANCZOS)

def skip(before='Skip',button='A',after=''):
    """The sign that says how to skip, readable over bright pictures too: at the lower right of the 2D screen, and beside the potion table."""
    k=4;f=ImageFont.truetype('ROCKB.TTF',42*k);x=24+round(f.getlength(before)/k)+12 if after else 160;w=(x+92+round(f.getlength(after)/k)+3)//4*4 if after else 240
    im=Image.new('RGBA',(w*k,88*k));d=ImageDraw.Draw(im);d.rounded_rectangle((0,0,w*k-1,88*k-1),16*k,fill=(13,34,35,190))
    d.text((24*k,58*k),before,font=f,fill=LIT,anchor='ls');im.alpha_composite(letter(56*k,button),(x*k,16*k));d.text(((x+68)*k,58*k),after,font=f,fill=LIT,anchor='ls')
    return im.resize((w,88),Image.LANCZOS)

def dxt5(im):
    """4 by 4 pixels in 16 bytes: two ends and 8 steps of alpha, two ends and 4 steps of colour."""
    a=np.asarray(im,float);h,w=a.shape[:2];b=a.reshape(h//4,4,w//4,4,4).swapaxes(1,2).reshape(-1,16,4);A=b[...,3];out=np.zeros((len(b),16),np.uint8)
    hi,lo=A.max(1),A.min(1);out[:,0],out[:,1]=hi,lo;step=np.stack([hi,lo]+[((7-i)*hi+i*lo)/7 for i in range(1,7)],1);step=np.where((hi>lo)[:,None],step,hi[:,None])
    n=np.abs(A[:,:,None]-step[:,None]).argmin(2).astype(np.uint64);bits=sum(n[:,i]<<np.uint64(3*i) for i in range(16))
    for i in range(6):out[:,2+i]=(bits>>np.uint64(8*i))&np.uint64(255)
    c=b[...,:3];weight=A+1e-3;mean=(c*weight[...,None]).sum(1)/weight.sum(1)[:,None];d=(c-mean[:,None])*np.sqrt(weight)[...,None];axis=np.linalg.eigh(np.einsum('nij,nik->njk',d,d))[1][...,-1]
    t=np.einsum('nij,nj->ni',c-mean[:,None],axis);seen=A>8;t0,t1=np.where(seen,t,-1e9).max(1),np.where(seen,t,1e9).min(1);none=~seen.any(1);t0[none]=t1[none]=0
    def pack(p):p=np.clip(p,0,255);return (np.round(p[:,0]*31/255).astype(int)<<11)|(np.round(p[:,1]*63/255).astype(int)<<5)|np.round(p[:,2]*31/255).astype(int)
    def back(v):return np.stack([(v>>11)*255/31,((v>>5)&63)*255/63,(v&31)*255/31],1)
    v0,v1=pack(mean+axis*t0[:,None]),pack(mean+axis*t1[:,None]);e0,e1=back(v0),back(v1);way=np.stack([e0,e1,(2*e0+e1)/3,(e0+2*e1)/3],1)
    n=((c[:,:,None]-way[:,None])**2).sum(3).argmin(2);bits=sum(n[:,i]<<(2*i) for i in range(16));out[:,8],out[:,9],out[:,10],out[:,11]=v0&255,v0>>8,v1&255,v1>>8
    for i in range(4):out[:,12+i]=(bits>>(8*i))&255
    return out,A.max(1)==0

if __name__=='__main__':
    out=b''
    for name,im in pictures: # name, width, height, bytes that follow; then in turns: empty blocks to skip, blocks that follow
        blocks,empty=dxt5(im);packed=b'';i=0
        while i<len(blocks):
            j=i
            while j<len(blocks) and empty[j]:j+=1
            k=j
            while k<len(blocks) and not empty[k]:k+=1
            packed+=struct.pack('<HH',j-i,k-j)+blocks[j:k].tobytes();i=k
        out+=struct.pack('<24sHHI',name.encode(),*im.size,len(packed))+packed
    open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'pictures.bin'),'wb').write(out+bytes(32));print(len(pictures),'pictures,',len(out),'bytes')
    controls().save(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','hp6vr_controls.png'));skip().save(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','hp6vr_skip.png'));skip('Hold','A','to Skip').save(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','hp6vr_skip_potion.png'))
    if len(sys.argv)>1:
        sheet=Image.new('RGBA',(1360,1120),(88,108,88,255));x=y=line=0
        for name,im in pictures:
            im=im.copy();im.thumbnail((220,220))
            if x+im.width>1350:x,y,line=0,y+line+4,0
            sheet.alpha_composite(im,(x,y));x+=im.width+8;line=max(line,im.height)
        sheet.save(sys.argv[1])
