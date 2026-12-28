"""Pack extracted PC meshes and logos. Run from the private 3DS tree.
Usage: py -3.12 -B badges46.py build-marks46/raw1 ../fix41/fs33/shop
The renderer uses only data whose coverage and geometry match the 41 donor.
"""
import sys
import numpy as np
from pathlib import Path
import struct
class Reader:
 def __init__(self,path):self.raw=path.read_bytes();self.pos=0
 def read(self,n):
  p=self.pos;self.pos+=n
  if self.pos>len(self.raw):raise ValueError((self.pos,len(self.raw)))
  return self.raw[p:self.pos]
 def at(self,n):return struct.unpack('<'+'I'*n,self.read(4*n))
 def tex(self):
  w,h,test,blend=self.at(4)
  return w,h,test,blend,self.read(w*h*4)
 def pts(self):return self.read(self.at(1)[0]*32)
 def done(self):return self.pos==len(self.raw)
def panels(path):
 f=Reader(path)
 brands={}
 for i in range(f.at(1)[0]):
  k=f.at(1)[0]
  brands[k]=[(f.at(1)[0],f.tex()) for _ in range(2)]
 shapes=[]
 while not f.done():
  s,l=f.at(2);shapes.append((s,l,f.pts()))
 return brands,shapes
def brakes(path):
 f=Reader(path)
 while not f.done():
  stage,w,mat=f.at(3)
  skin=f.at(1)[0]
  yield stage,w,mat,None if skin else f.tex(),f.pts()

def tile(tex):
 w,h,test,blend,c=tex
 c=np.frombuffer(c,'u1').reshape(h,w,4)
 cap=128
 while max(h,w)>cap:
  a,b=(2 if h>8 else 1),(2 if w>8 else 1)
  c=c.reshape(h//a,a,w//b,b,4).mean((1,3)).astype('u1')
  h,w=c.shape[:2]
 if min(w,h)<8:
  c=np.repeat(np.repeat(c,max(1,8//w),axis=1),max(1,8//h),axis=0);h,w=c.shape[:2]
 assert w>=8 and h>=8 and not(w&(w-1) or h&(h-1))
 r,g,b,a=c.astype('u2').transpose(2,0,1)
 color=((r>>3)<<11)|((g>>3)<<6)|((b>>3)<<1)|(a>=78)
 if blend:color=((r>>4)<<12)|((g>>4)<<8)|((b>>4)<<4)|(a>>4)
 def morton(v):return (v&1)|((v&2)<<1)|((v&4)<<2)
 y,x=np.indices((h,w))
 idx=((y//8)*(w//8)+x//8)*64+2*morton(y)+morton(x)
 out=np.empty(h*w,dtype='<u2')
 out[idx]=color
 return struct.pack('<III',w,h,int(bool(blend)))+out.tobytes()

def packed(pts,uv,rgb,alpha,shine=None):
 a=np.zeros(len(pts),dtype='4i2,4i2,4u1')
 assert np.all(np.abs(pts)<14)
 a['f0'][:,:3]=np.rint(pts*2048)
 a['f0'][:,3]=1
 uv=uv.reshape(-1,3,2)
 uv=uv-np.floor(uv.mean(1,keepdims=True))
 if shine is not None:a['f1'][:,2:]=np.rint(shine*1024)
 a['f1'][:,:2]=np.rint(uv.reshape(-1,2)*1024).clip(-32767,32767)
 a['f2'][:,:3]=np.clip(rgb,0,255)
 a['f2'][:,3]=np.clip(alpha,0,255)
 return a

def sources(folder):
 data=Reader(folder/'cars.bin')
 magic,n=data.at(2);assert magic==0x3144464e
 textures=[]
 for i in range(n):
  w,h,b=data.at(3)
  textures.append(struct.pack('<III',w,h,b)+data.read(w*h*2))
 v,i,d=data.at(3);data.read(48)
 draws=[data.at(4) for _ in range(d)]
 return textures,v,i,draws
def stickers(items):
 g={}
 for s,l,p in items:
  x=np.frombuffer(p,'<f4').reshape(-1,8)
  pos=x[:,:3]+x[:,5:8]*.002
  body=packed(pos,x[:,3:5],240,255).tobytes()
  assert g.setdefault((s,l),body)==body
 return g
def oldbadges(folder):
 f=Reader(folder/'badges.bin')
 magic,n,size=f.at(3);assert magic==0x36434544
 table=[f.at(6) for j in range(n)]
 buf=f.read(size);assert f.done()
 for s,l,k,n,p,t in table:
  w,h,b=struct.unpack_from('<3I',buf,t)
  yield s,l,k,buf[p:p+n*20],buf[t:t+12+w*h*2]

def brake_level(stage,rows,stock,images,rotors):
 blocks=[];draws=[];cursor=0
 for level,w,mat,t,raw in rows:
  if stage!=level:continue
  if mat==0xa3186e2b:
   assert t is None # the runtime GLOBAL_SKIN1 alias
   kind=0
  elif mat==0x1fbd2378:
   assert t and t[3]==1 and tile(t)==stock[w+5] # retained rotor overlay in the base car
   kind=2
  else:
   assert mat in (0xf0a43b67,0xb1aae6bb) and t and t[2:4]==(1,0)
   image=tile(t)
   assert image[:12]==struct.pack('<III',128,128,0)
   if stage not in rotors:
    rotors[stage]=(len(images),image)
    images.extend(struct.pack('<I',stage)+image)
   assert image==rotors[stage][1]
   kind=1
  x=np.frombuffer(raw,'<f4').reshape(-1,8)
  nx,ny,nz=x[:,5:].T
  rgb=np.clip(.67+.27*nz+.095*nx-.08*ny,.34,1)[:,None]*[245,248,255]
  blocks.append(packed(x[:,:3],x[:,3:5],rgb,255))
  draws.append((cursor,len(x),kind,w+5))
  cursor+=len(x)
 assert sorted((k,w) for _,_,k,w in draws)==[(k,w) for k in range(3) for w in range(5,9)]
 raw=np.concatenate(blocks)
 vv,ix=np.unique(raw.view('V20'),return_inverse=True)
 assert len(vv)<=300 and cursor<=500 and vv[ix].tobytes()==raw.tobytes()
 return (struct.pack('<III',stage,len(vv),cursor)+np.asarray(draws,'<u4').tobytes()+
         vv.tobytes()+ix.astype('<u2').tobytes())

def generate(rawdir,donor):
 # Component offsets are absolute within their respective files.
 images=bytearray(struct.pack('<III',0x36474d49,0,100))
 marks={};sponsors=None;logos={};rotors={};total=0
 paths=sorted(rawdir.glob('*.raw'))
 assert len(paths)==20
 for path in paths:
  car=path.stem
  assert car.isascii() and car.isalnum()
  a,b=panels(path)
  if sponsors is None:
   sponsors=a
   assert len(a)==100
   for key,variants in sorted(a.items()):
    for wide,(hash_id,t) in enumerate(variants):
     pixels=tile(t)
     assert hash_id and t[3]==1 and pixels[8:12]==struct.pack('<I',1)
     logos[key,wide]=(len(images),pixels)
     images.extend(struct.pack('<I',key)+pixels)
  assert a==sponsors
  shapes=stickers(b)
  assert len(shapes)==32
  names=['HOOD_RECT','FRONT_WINDOW_WIDE','REAR_WINDOW_WIDE','LEFT_DOOR_RECT','RIGHT_DOOR_RECT','LEFT_QUARTER_RECT','RIGHT_QUARTER_RECT']
  expected=set()
  def tag(s):
   h=0xffffffff
   for x in s.encode('ascii'):h=(h*33+x)&0xffffffff
   return h
  bound=0
  for panel,name in enumerate(names):
   layouts={0:(8,4),5:(2,1),6:(2,1)}.get(panel,(0,1 if panel in (1,2) else 6))
   sizes=[]
   for suffix,count in zip(['_SMALL','_MEDIUM'],layouts):
    layout=tag(car+'_DECAL_'+name+suffix)
    keys=[(59+8*panel+i,layout) for i in range(count)]
    expected.update(keys)
    sizes.append(sum(len(shapes[k])//20 for k in keys))
   bound+=max(sizes)
  assert set(shapes)==expected and bound<=900
  # All originally supported placements and colors must remain byte exact.
  original=0
  for slot,layout,key,body,image in oldbadges(donor/car):
   assert shapes[slot,layout]==body and logos[key,int(slot in (67,75))][1]==image
   original+=1
  assert original==440
  total+=original
  textures,v,i,draws=sources(donor/car)
  assert v+3300+1200<=65535 and len(textures)+30<=1024
  stock={bank%16:textures[tex%1024] for _,_,tex,bank in draws if bank>>16==39}
  assert sorted(stock)==[5,6,7,8]
  output=bytearray(struct.pack('<III',0x364b524d,tag(car),0))
  table=[]
  for (s,l),body in sorted(shapes.items()):
   assert len(body)>0 and len(body)%60==0
   table.append((s,l,len(body)//20,len(output)))
   output.extend(body)
  offsets=[]
  rows=list(brakes(path.with_suffix('.brake')))
  for stage in range(1,4):
   offsets.append(len(output))
   output.extend(brake_level(stage,rows,stock,images,rotors))
  struct.pack_into('<I',output,8,len(output))
  marks[car]=(tag(car),offsets,table,output)
 struct.pack_into('<I',images,4,len(images))
 def values(nums):return '{'+','.join(str(n)+'u' for n in nums)+'}'
 lines=['// Generated by badges46.py from the authenticated PC car set.',
        'inline constexpr unsigned imageBytes='+str(len(images))+'u;',
        'inline constexpr unsigned discs[3]='+values([rotors[i][0] for i in range(1,4)])+';',
        'inline constexpr Logo logos[]={']
 for key in sorted(sponsors):
  lines.append(' '+values([key,logos[key,0][0],logos[key,1][0]])+',')
 lines+=['};','inline constexpr Car cars[]={']
 for car,(ident,offsets,rows,body) in marks.items():
  lines.append(' {"'+car+'",'+str(ident)+'u,'+str(len(body))+'u,'+values(offsets)+',{')
  for row in rows:lines.append('  '+values(row)+',')
  lines.append(' }},')
 lines+=['};','']
 directory=Path('extras46/marks')
 directory.mkdir(parents=True,exist_ok=False)
 (directory/'images.bin').write_bytes(images)
 for car,(_,_,_,body) in marks.items():(directory/(car+'.bin')).write_bytes(body)
 Path('marks46.inc').write_bytes('\n'.join(lines).encode('ascii'))
 print('PASS',len(marks),'cars',total,'donor rows equal',len(logos),'images',len(rotors),'disc maps')

if __name__=='__main__':
 if not __debug__:raise SystemExit('Validation requires assertions')
 generate(Path(sys.argv[1]),Path(sys.argv[2]))
