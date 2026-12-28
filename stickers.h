// Shape and logo offsets are generated from the same PC scene bindings.
// Keep only selected rows in linear memory and retain unchanged textures.
static bool markImage46(ifstream& images,C3D_Tex& t,u32 offset,u32 key,bool logo){
 if(!marks46::open(images,nullptr)||!images.seekg(offset))return false;
 u32 desc[4];
 if(!images.read((char*)desc,sizeof desc)||desc[0]!=key||desc[3]!=unsigned(logo))return false;
 for(int j=1;j<=2;++j)if(desc[j]<8||desc[j]>128||(desc[j]&(desc[j]-1)))return false;
 if(!logo&&(desc[1]!=128||desc[2]!=128))return false;
 if(t.data&&(t.width!=desc[1]||t.height!=desc[2])){C3D_TexDelete(&t);t={};}
 if(!t.data&&!C3D_TexInit(&t,desc[1],desc[2],logo?GPU_RGBA4:GPU_RGBA5551))return false;
 if(!images.read((char*)t.data,desc[1]*desc[2]*2))return false;
 C3D_TexSetFilter(&t,GPU_LINEAR,GPU_LINEAR);
 C3D_TexSetWrap(&t,logo?GPU_CLAMP_TO_EDGE:GPU_REPEAT,logo?GPU_CLAMP_TO_EDGE:GPU_REPEAT);
 C3D_TexFlush(&t);
 return true;
}

static bool decals(MeshCar& m,bool openHood){
 auto selected=fe.dress;
 if(openHood)std::fill(selected.begin()+59,selected.begin()+67,0);
 if(equal(m.signs.begin()+19,m.signs.begin()+26,selected.begin()+19)&&
    equal(m.signs.begin()+59,m.signs.begin()+115,selected.begin()+59))return true;
 const auto* model=marks46::car(playerName);
 if(!model)return false;
 ifstream geometry,images;
 unsigned count=0,layer=0;
 auto v=m.vertices+(m.vertexCount+MeshCar::addV)*20;
 auto ix=m.indices+m.indexCount+MeshCar::addI;
 m.logos.clear();
 for(unsigned s=59;s<=114;++s)if(selected[s]){
  const auto layout=selected[19+(s-59)/8];
  if(marks46::dormant(*model,s,layout))continue;
  const auto* logo=marks46::logo(selected[s]);
  const auto& rows=model->panels;
  auto row=find_if(begin(rows),end(rows),[&](const auto& q){return q.slot==s&&q.layout==layout;});
  // Older profiles can carry an orphan logo without a panel. Do not
  // invent a placement or prevent the remaining parts from loading.
  if(!logo||row==end(rows))continue;
  if(!row->count||row->count%3||
     row->count>MeshCar::markCapacity-count||layer>=MeshCar::logoN)return false;
  auto slot=m.rimOffset+3+layer;
  const auto image=s==67||s==75?logo->wide:logo->rect;
  if(m.logoImages[layer]!=image){
   m.logoImages[layer]=0;
   if(!markImage46(images,paint[slot],image,selected[s],true))return false;
   m.logoImages[layer]=image;
  }
  if(!marks46::open(geometry,model)||!geometry.seekg(row->offset)||
     !geometry.read((char*)(v+20*count),row->count*20))return false;
  Batch b{};b.first=m.indexCount+MeshCar::addI+count;b.n=row->count;b.tex=2048+slot;
  m.logos.push_back(b);++layer;
  for(unsigned i=0;i<row->count;++i,++count)ix[count]=m.vertexCount+MeshCar::addV+count;
 }
 if(count&&(R_FAILED(GSPGPU_FlushDataCache(v,20*count))||R_FAILED(GSPGPU_FlushDataCache(ix,count*2))))return false;
 m.signs=selected;
 return true;
}

// Slot 16 uses four non-spinning wheel anchors. Replace only its draws.
// Kind 0 is GLOBAL_SKIN1, kind 1 the tier's rotor, kind 2 the existing
// left/right overlay. The packer compares all four overlays to the donor.
static bool brakes46(MeshCar& m,unsigned stage){
 if(stage==m.brakeStage)return true;
 if(stage>3)return false;
 m.brakes.clear();m.brakeStage=0;
 if(!stage)return true;
 const auto* model=marks46::car(playerName);
 ifstream f,images;
 if(!model||!marks46::open(f,model)||!f.seekg(model->brakes[stage-1]))return false;
 u32 h[3],rows[12][4];
 if(!f.read((char*)h,sizeof h)||h[0]!=stage||!h[1]||h[1]>MeshCar::brakeV||
    !h[2]||h[2]>MeshCar::brakeI||!f.read((char*)rows,sizeof rows))return false;
 const unsigned rotor=m.rimOffset+3+MeshCar::logoN;
 if(!markImage46(images,paint[rotor],marks46::discs[stage-1],stage,false))return false;
 unsigned overlays[4]={};
 for(const auto& b:m.all)if((b.bank>>16)==39&&b.bank%16>=5&&b.bank%16<=8)
  overlays[b.bank%16-5]=b.tex;
 unsigned cursor=0,seen=0;
 for(const auto& row:rows){
  const auto kind=row[2],wheel=row[3];
  if(row[0]!=cursor||!row[1]||row[1]%3||row[1]>h[2]-cursor||kind>2||wheel<5||wheel>8)return false;
  seen|=1u<<(4*kind+wheel-5);
  Batch b{};b.bank=wheel;b.n=row[1];b.first=m.indexCount+MeshCar::addI+MeshCar::markCapacity+cursor;
  if(kind==0){b.tex=m.skin;b.bank|=39u<<16;}
  if(kind==1)b.tex=1024+rotor;
  if(kind==2){b.tex=overlays[wheel-5];if(b.tex<2048)return false;}
  m.brakes.push_back(b);cursor+=b.n;
 }
 if(cursor!=h[2]||seen!=4095)return false;
 const auto base=m.vertexCount+MeshCar::addV+MeshCar::markCapacity;
 auto v=m.vertices+base*20;
 auto ix=m.indices+m.indexCount+MeshCar::addI+MeshCar::markCapacity;
 if(!f.read((char*)v,h[1]*20)||!f.read((char*)ix,h[2]*2))return false;
 for(unsigned i=0;i<h[2];++i){if(ix[i]>=h[1])return false;ix[i]+=base;}
 if(R_FAILED(GSPGPU_FlushDataCache(v,h[1]*20))||R_FAILED(GSPGPU_FlushDataCache(ix,h[2]*2)))return false;
 // Preserve the exporter's material order inside each pass.
 stable_sort(m.brakes.begin(),m.brakes.end(),[](const auto& a,const auto& b){return a.tex/1024<b.tex/1024;});
 m.brakeStage=stage;
 return true;
}

static void insertBrakes46(MeshCar& m){
 auto first=find_if(m.draws.begin(),m.draws.end(),[](const Batch& b){return ((b.bank>>4)&15)!=9&&b.tex>=2048;});
 m.draws.insert(first,m.brakes.begin(),m.brakes.end());
}
