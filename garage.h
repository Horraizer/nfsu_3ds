#pragma once
#include "songs.h"
#include "career_hub.h"
#include "route44.h"
#include "nfsu/race_pause.h"
static const u32 ice=0xffffd269,white=0xfffaf7ed,gold=0xff50d4ff;
#include "eventcard.h"
struct Garage {
 enum Screen {ready,racing,result};
 Screen screen=ready;
 static constexpr float homeAngle=-2.35f;
 float orbit=homeAngle;bool closeup=false;
 nfsu::FrontendBrowserCamera browser;
 unsigned focused=~0u;
 float zoom=1.f;
 bool metric=true,visible=true;
 nfsu::RaceOverPhase finishPhase;
 bool finishing=false;
 std::vector<nfsu::RaceResultRow> rows;
 nfsu::RacePauseMenu pause{true};
 unsigned choice=0;
 bool confirming=false;
 bool choosing()const{return campaign.profile.page==Campaign::Page::choose_car;}
 bool onMap()const{return campaign.profile.page==Campaign::Page::map;}
 const auto& candidate()const{return campaign.catalog.starters().at(choice);}
 string previewCar()const{
  if(choosing())return candidate().name;
  if(auto* cover=snapshot())return cover->ng_m3?"M3GTR":cover->car;
  if(showParts()&&parts.page()==nfsu::GaragePage::trade_in&&parts.trade_review()!=1){
   auto viewed=parts.preview(campaign.profile);
   if(supported)return viewed.using_m3()?"M3GTR":viewed.car;
  }
  if(campaign.profile.using_m3())return "M3GTR";
  return campaign.profile.car.empty()?"INTEGRA":campaign.profile.car;
 }
 #include "race_flow.h"
 string shownCar()const{return (showcase?playerName=="M3GTR":engine.m3)?"BMW M3 GTR":playerName;}
 string partTitle(const nfsu::GarageEntry& e)const{
  if(parts.page()==nfsu::GaragePage::colors){
   const auto split=e.name.find("_L");
   if(split!=string::npos)return e.name.substr(0,split)+"   "+to_string(e.value+1);
  }
  return e.name.empty()?e.detail:e.name;
 }
 void text(float x,float y,const string& s,u32 tint,float size=.82f,float space=300,bool center=false){
  int sum=0;for(unsigned char c:s)if(c<128)sum+=atlas.lap_fonts[0][c].advance;
  size=min(size,space/max(1,sum));if(center)x-=size*sum*.5f;
  for(unsigned char c:s){
   if(c>=128)continue;
   auto& g=atlas.lap_fonts[0][c];
   if(g.width&&g.height)for(int i:{0,1,2,0,2,3}){
    float tx=i==1||i==2?g.width:0,ty=i>=2?g.height:0;
    overlay.vertex(x+(g.bearing_x+tx)*size,y+(g.bearing_y+ty)*size,(g.x+1+tx)/1024.f,(g.y+1+ty)/float(atlas.height),(u8*)&tint);
   }
   x+=size*g.advance;
  }
 }

 #include "event_pages.h"
 void display(float shownProgress,bool autoDrive){
  overlay.begin(true);unsigned first=overlay.used;
  if(finishing)return;
  const bool eventPage=screen==ready&&(onMap()||briefing());
  if((!race()||paused)&&!eventPage){
   overlay.rect(0,0,320,187,rgb(8,17,30),rgb(10,42,60),rgb(8,27,46),rgb(4,10,21));
   bar(15,41,290,1,ice);bar(15,138,290,1,rgb(39,89,115));
   if(screen!=result&&!showParts())bar(15,54,3,66,gold);
  }
  bar(0,187,320,53,rgb(4,11,24,248));bar(0,187,320,1,rgb(43,106,145));
  overlay.solid(15,211,ice);overlay.solid(26,204,ice);overlay.solid(26,218,ice);
  overlay.solid(305,211,ice);overlay.solid(294,204,ice);overlay.solid(294,218,ice);
  if(race()){
   const auto& route=engine.course.route;
   const auto& pr=engine.session->progress();
   const float pct=routeBar44(pr.coordinate.fraction,route.boundaries[route.start].percent*.01f,
     route.boundaries[route.finish].percent*.01f,route.point_to_point,pr.lap,pr.finished);
   bar(13,233,294,2,rgb(32,65,93));bar(13,233,294*clamp(pct,0.f,1.f),2,ice);
  }
  (void)shownProgress;
  overlay.colors(first);first=overlay.used;
  int i=music.playing.load();
  if(i>=0&&i<26){text(160,190,songs[i][1],white,1,250,true);text(160,210,songs[i][0],ice,.84f,246,true);}
  if(eventPage){eventPages(first);return;}
  if(stats&&rate){char s[16];snprintf(s,16,"%02d FPS",rate);text(250,9,s,white,.85f);}
  if(stats&&rate&&race()&&!paused){
   char perf[48];
   snprintf(perf,sizeof perf,"%s  %d.%d ms",cost.parallel?"CPU2":"CPU",cost.sim/10,cost.sim%10);
   text(207,29,perf,ice,.78f,108);
   snprintf(perf,sizeof perf,"GPU %d.%d ms",cost.gpu/10,cost.gpu%10);
   text(207,48,perf,gold,.78f,108);
   snprintf(perf,sizeof perf,"DRAW %d",cost.objects);
   text(207,67,perf,white,.78f,108);
   snprintf(perf,sizeof perf,"CMD %d.%d ms",cost.render/10,cost.render%10);
   text(207,86,perf,ice,.78f,108);
   text(207,105,music.systemAudio?"MUSIC 1":"MUSIC APP",white,.78f,108);
   text(207,124,glints.enabled?"WET ON":"WET OFF",ice,.78f,108);
  }
  if(!race()||paused){
   bool shop=screen==ready&&choosing(),hub=screen==ready&&careerMenu();
   if(showParts()){
    string title=parts.title();
    text(14,9,title.empty()?"CUSTOMIZE":title,ice,1.13f,200);
    text(223,10,"$"+to_string(campaign.profile.bank),gold,1.f,83);
    auto& entries=parts.entries();
    if(!entries.empty()){
     unsigned ix=min<unsigned>(entries.size()-1,parts.selected());
     auto& e=entries[ix];
     using P=nfsu::GaragePage;using D=nfsu::GarageDialog;
     const bool modal=parts.confirming()||parts.dialog()!=D::none||parts.trade_review();
     string state=!e.available?"LOCKED":!supported?(noSurface?"NO PAINT":"NO MODEL"):e.installed?"INSTALLED":e.owned?"OWNED":
       parts.page()==P::trade_in?"Trade $"+to_string(e.trade_cost):
       e.price?"$"+to_string(e.price):"";
     bool no=parts.dialog_selected()||cancelChoice;
     string prompt;
     switch(parts.dialog()){
      case D::already_installed:prompt="Already installed";break;
      case D::stock_hood:prompt="Return to stock hood?";break;
      case D::remove_vinyls:prompt="Clear all vinyls?";break;
      case D::remove_unique:prompt="Remove unique vinyl?";break;
      case D::vinyl_layer:prompt="Vinyl layer";break;
      default:prompt=uniqueReward()?(parts.unique_intro()?"Choose one free upgrade":parts.confirming()?"Install this upgrade?":""):parts.confirming()?"Confirm purchase":parts.trade_review()?"Review trade":"";break;
     }
     if(!supported&&e.available)prompt=noSurface?"No paint surface - no charge":"Not in this pack - no charge";
     overlay.batch(overlay.gauge,first);first=overlay.used;
     const u32 dim=rgb(15,51,75),dark=rgb(5,24,40);
     const bool palette=!modal&&notice.empty()&&prompt.empty()&&swatches.size()==entries.size();
     if(!palette){
      overlay.rect(17,44,289,44,rgb(16,82,131),rgb(9,42,72),rgb(6,54,91),rgb(8,27,43));
      bar(18,44,3,44,ice);
     }
     if(modal&&parts.dialog()!=D::already_installed&&notice.empty()&&supported&&(!parts.trade_review()||parts.confirming())){
      bar(179,96,60,28,no?dim:gold);bar(241,96,65,28,no?gold:dim);
     }else if(!modal&&notice.empty()&&prompt.empty()){
      if(swatches.size()==entries.size()){
       const int topRow=max(0,int(e.value/10)-5);
       for(unsigned q=0;q<entries.size();q++){
        const auto& item=entries[q];
        int row=int(item.value/10)-topRow;if(row<0||row>=6)continue;
        int x=22+19*(item.value%10),y=45+15*row;
        bar(x,y,18,14,q==ix?gold:dark);
        bar(x+2,y+2,14,10,item.available&&swatches[q]?swatches[q]:rgb(37,60,76));
        if(item.installed)bar(x+6,y+9,6,3,white);
        else if(!item.available)bar(x+7,y+6,4,2,rgb(76,100,118));
       }
       bar(221,45,84,90,dim);
       bar(225,49,76,35,swatches[ix]?swatches[ix]:dark);
      }else{bar(24,97,135,26,dark);bar(163,97,142,26,dark);}
     }
     overlay.colors(first);first=overlay.used;
     if(palette){
      text(263,87,partTitle(e),white,.84f,76,true);
      text(263,107,state,e.available?gold:ice,.82f,78,true);
     }else{
     text(28,45,partTitle(e),white,1.02f,207);
     text(242,47,to_string(ix+1)+"/"+to_string(entries.size()),ice,.77f,60);
     string detail=e.detail;
     if(parts.page()==P::decals_brands)detail=parts.white_decal()?"White":"Black";
     else if(!swatches.empty())detail="Row "+to_string(e.value/10+1)+"   Color "+to_string(e.value%10+1);
     else if(e.rim_diameter)detail=to_string(e.rim_diameter)+" inch";
     text(28,67,detail,ice,.77f,167);
     text(201,67,state,e.available&&supported?gold:rgb(255,142,99),.79f,100);
     if(!notice.empty())text(25,99,notice,gold,.89f,276);
     else if(!prompt.empty()){
      text(24,100,prompt,gold,.87f,supported?150:280);
      if(supported&&modal&&parts.dialog()!=D::already_installed&&(!parts.trade_review()||parts.confirming())){
       text(209,100,parts.dialog()==D::vinyl_layer?"Edit":"Yes",no?white:dark,.9f,54,true);
       text(273,100,parts.dialog()==D::vinyl_layer?"Remove":"No",no?dark:white,.89f,58,true);
      }
     }else if(swatches.empty()){
      if(ix)text(28,101,"< "+entries[ix-1].name,ice,.76f,126);else text(28,101,shownCar(),white,.76f,126);
      if(ix+1<entries.size())text(169,101,entries[ix+1].name+" >",ice,.76f,131);else text(169,101,"Style  "+to_string(campaign.profile.style_points),white,.76f,128);
     }
     }
    }else text(28,68,"No parts available",gold);
    text(16,143,parts.confirming()?"Left / Right   Choose     A   OK     B   Cancel":"D-pad   Browse      A   Select     B   Back",white,.86f,286);
    string hint=parts.page()==nfsu::GaragePage::colors?(parts.slot()>=42&&parts.slot()<=57?"A  Color "+to_string(parts.color_channel()+1)+"/"+to_string(parts.color_channels()):"X   Finish"):parts.page()==nfsu::GaragePage::decals_brands?"X   Black / White":
       parts.page()==nfsu::GaragePage::vinyl_layers?"X Colors   ZL/ZR Swap":"";
    text(16,163,"L/R   Rotate       Y   Zoom       "+hint,ice,.79f,286);
    overlay.batch(overlay.gauge,first);
    overlay.begin(false);first=overlay.used;
    // Original category strip. The lower screen keeps purchase details.
    auto panel=[](int x,int y,int w,int h,int skew,u32 a,u32 b){
     overlay.solid(x,y,a);overlay.solid(x+w,y,a);overlay.solid(x+skew,y+h,b);
     overlay.solid(x+skew,y+h,b);overlay.solid(x+w,y,a);overlay.solid(x+w+skew,y+h,b);
    };
    bar(0,0,400,20,rgb(2,17,32,185));
    panel(-5,0,264,19,-24,rgb(12,91,150,243),rgb(5,112,173,188));
    panel(-7,19,429,15,-21,rgb(10,104,171,211),rgb(8,64,116,163));
    panel(150,0,105,42,-14,rgb(9,104,177,201),rgb(21,117,168,143));
    panel(101,34,204,15,-16,rgb(9,29,50,199),rgb(9,48,74,121));
    panel(-5,202,421,38,-13,rgb(12,46,63,95),rgb(0,27,49,223));
    for(int j=0;j<3;++j){
     auto w=[](float x){return clamp(x,0.f,1.f)*111;};
     int x=12+j*131;bar(x,223,111,6,rgb(41,87,117));
     bar(x,223,w(before[j]),6,after[j]<before[j]?rgb(224,68,43):ice);
     bar(x,223,w(after[j]),6,after[j]>before[j]?gold:ice);
     bar(x+w(before[j]),221,1,10,white);
    }
    overlay.colors(first);first=overlay.used;
    string caption=shownCar();
    if(!entries.empty()){
     int selected=min<unsigned>(entries.size()-1,parts.selected());
     auto& item=entries[selected];
     caption=partTitle(item);
     const bool trade=parts.page()==nfsu::GaragePage::trade_in;
     for(int ofs=-2;ofs<=2;++ofs){
      int idx=selected+ofs;
      if(idx<0||idx>=int(entries.size()))continue;
      auto& pick=entries[idx];
      u32 tint=!pick.available?rgb(168,177,192,155):ofs?rgb(202,238,255,165):white;
      tunnel.icon(pick.icon,200+ofs*76,ofs?26:17,ofs?34:67,tint,trade);
     }
     if(overlay.used>first){overlay.batch(trade?tunnel.manufacturers:tunnel.atlas,first);first=overlay.used;}
     else text(200,8,shownCar(),white,.86f,85,true);
    }
    text(8,1,title.empty()?"CUSTOMIZE":title,white,.95f,130);
    text(395-105,1,"Bank  "+to_string(campaign.profile.bank),white,.86f,101);
    text(200,33,caption,ice,.92f,188,true);
    for(int j=0;j<3;++j)text(12+j*131,205,j==0?"Acceleration":j==1?"Top speed":"Handling",white,.78f,113);
    overlay.batch(overlay.gauge,first);return;
   }
   if(magazines()){
    text(17,10,press.album()?"MAGAZINES":"HOT OFF THE PRESS!",ice,1.10f,264);
    if(press.active()){
     auto index=press.magazine_index();
     bool earned=press.earned(press.selected());
     text(15,38,pressText.titles.at(index),gold,1.04f,291);
     string description=pressText.tasks.at(index);
     for(int i=0;i<3&&!description.empty();++i){
      auto n=description.size()>37?description.rfind(' ',37):string::npos;
      if(!i&&n==0)n=37;
      text(15,62+18*i,description.substr(0,n),white,.78f,290);
      if(n==string::npos)break;
      description.erase(0,n+1);
     }
     string state=!earned?"Locked":press.notice()?"New cover":press.viewing()?"Cover car":"Collected";
     text(15,123,state+"    "+to_string(press.selected()+1)+" / "+to_string(press.count()),ice,.88f,290);
     text(15,149,press.notice()?"A   View awards":press.viewing()?"A   Continue":"D-pad   Browse      A   View",white,.79f,290);
    }
    text(15,169,"B   Back",ice,.76f,260);
    overlay.batch(overlay.gauge,first);return;
   }
   if(hub){drawHub40();overlay.batch(overlay.gauge,first);return;}
   text(15,screen==result?2:10,paused?"PAUSED":shop?"CHOOSE A CAR":hub?"UNDERGROUND":screen==result?(standings?"STANDINGS":"RACE RESULTS"):"PROLOGUE",ice,1.22f,209);
   if(shop||hub)text(226,11,"$"+to_string(campaign.profile.bank),gold,1.01f,80,false);
   if(screen==result){
    if(prize)text(221,4,"+$"+to_string(prize),gold,.93f,84);
    if(standings){
     auto points=series.totals();auto rank=series.order();
     text(15,27,"DRIVER",ice,.68f);text(160,27,"ROUND "+to_string(series.round),ice,.68f);text(250,27,"TOTAL",ice,.68f);
     for(unsigned j=0;j<4;++j){
      unsigned id=rank[j];int y=46+j*22;auto color=id?white:gold;
      text(15,y,to_string(j+1),color,.91f);
      text(39,y,id?(engine.drift()?engine.session->drift_competition().standings()[configToActor[id]].name:engine.session->rival_name(configToActor[id]-1)):"YOU",color,.91f,115);
      text(172,y,"+"+to_string(series.points_for_place(places[id])),color,.94f);
      text(255,y,to_string(points[id]),color,.94f);
     }
    }else if(engine.drift()){
     text(15,27,"DRIVER",ice,.68f);text(222,27,"POINTS",ice,.68f);
     unsigned pos=0;
     for(auto& rank:engine.session->drift_competition().standings()){
      int y=46+22*pos;u32 color=rank.actor?white:gold;
      text(15,y,to_string(++pos),color,.94f);
      text(39,y,rank.actor?rank.name:"YOU",color,.94f,165);
      text(222,y,to_string(int(rank.score)),color,.94f,85);
     }
    }else{
    text(15,27,"DRIVER",ice,.68f);text(154,27,"TIME",ice,.68f);text(235,27,"BEST LAP",ice,.68f);
    for(auto& row:rows){
     if(row.position<1||row.position>4)continue;
     int y=46+22*(row.position-1);
     u32 color=row.racer?white:gold;
     text(15,y,to_string(row.position),color,.94f);
     text(39,y,row.racer?engine.session->rival_name(row.racer-1):"YOU",color,.94f,101);
     auto timeText=[&](int x,int ticks,bool good){
      char s[24];int cs=good?ticks/40:0;
      snprintf(s,sizeof s,"%d:%02d.%02d",cs/6000,cs/100%60,cs%100);
      text(x,y,good?s:"--:--.--",color,.88f,79);
     };
     if(nfsu::post_race_has_time(row))timeText(144,row.total_ticks,true);
     else{
      auto label=nfsu::post_race_status_text(row.status);
      text(144,y,label,color,.88f,79);
#ifdef SCRIPT
      if(!row.racer&&row.status!=nfsu::RacerStatus::normal_completion)careerTrace("result caption %s",label);
#endif
     }
     timeText(230,row.best_lap_ticks,row.best_lap_ticks!=nfsu::kRaceNoTime);
    }
    }
   }else if(shop){
    auto& car=candidate();
    text(29,49,car.brand,ice,.91f,225);
    text(29,70,car.name=="PEUGOT"?"206":car.name,white,1.29f,240);
    text(29,101,(confirming?"Buy for $":"Price   $")+to_string(car.cost),gold,.98f,256);
    text(253,50,to_string(choice+1)+" / "+to_string(campaign.catalog.starters().size()),ice,.76f,54);
   }else{
    text(29,49,raceNumber?currentCard(raceNumber,roundNumber).route:"Olympic Square",white,1.23f,269);
    text(29,80,raceNumber?shownCar():"ACURA INTEGRA",gold,1.02f,264);
    string detail=raceNumber?mode(raceNumber):"Circuit";
    if(!engine.course.route.point_to_point&&engine.course.route.laps>1)detail+="    /    "+to_string(engine.course.route.laps)+" laps";
    text(29,102,detail,ice,.92f,263);
   }
   {
    string action=paused?"A   Resume      Y   Restart":screen==result?(raceNumber?(series.event&&!standings?"A   Standings       X   Retry":"A   Continue       X   Retry"):"A   Retry       B   Exit"):
     shop?(buyPending?"Buying...":confirming?"A   Buy      B   Cancel":"Left / Right     A   Select"):
     hub?(!campaign.profile.magazine_covers.empty()?"A Select   X Customize   Y Magazines":"A   Select      X   Customize"):"A   Drive       X   Auto";
    if(confirmLeave||confirmSeries){
     text(16,145,confirmLeave?"Quit tournament and lose points?":"Restart entire tournament?",gold,.88f,289);
     text(16,164,"A   Yes      B   Cancel",white,.82f,289);
     overlay.batch(overlay.gauge,first);return;
    }
    if(screen==result&&series.event)text(16,164,"Y   Restart tournament",ice,.79f,290);
    text(16,145,action,white,.96f,289);
    if(screen!=result)text(16,164,paused?"B   Leave race":hub&&!campaign.profile.magazine_covers.empty()?"B   Main menu     L/R   Rotate":"START   Exit     L/R   Rotate     Y   Zoom",ice,.79f,290);
   }
  }else{
   text(9,148,"C Up  Reset   Down  Rear",ice,.70f,138);
   text(9,165,engine.drift()?"Y   Handbrake":"Y   NOS",gold,.78f);
   if(raceNumber>1){
    text(9,9,"#"+to_string(raceNumber)+" "+mode(raceNumber),ice,.72f,105);
    if(engine.drag()){
     text(9,24,"Up / Down   Shift",white,.74f,135);
     text(9,38,"Left / Right   Lane",white,.74f,135);
     text(13,88,to_string(overlay.rpm)+" RPM",ice,1.05f,145);
     text(13,110,"Gear   "+(overlay.gear==1?string("N"):overlay.gear==0?string("R"):to_string(overlay.gear-1)),white,1.05f);
    }
    if(engine.drift())text(9,24,to_string(driftScore)+" pts",gold,.82f);
   }else{text(9,9,"OLYMPIC",ice,.72f);text(9,23,"SQUARE",white,.72f);}
   if(autoDrive)text(9,engine.drag()?57:44,"AUTO",gold);
  }
  overlay.batch(overlay.gauge,first);
  if(!race()||paused){
   overlay.begin(false);first=overlay.used;
   if(screen==ready&&choosing()){
    bar(0,0,400,32,rgb(5,31,61,185));
    overlay.rect(0,0,245,24,rgb(5,91,146,243),rgb(8,113,179,219),rgb(9,88,151,201),rgb(2,100,172,164));
    bar(0,31,400,1,ice);
    bar(0,202,400,38,rgb(0,29,46,183));
    const auto& starters=campaign.catalog.starters();
    for(int j=0;j<3;j++){
     int x=12+j*131;bar(x,225,111,5,rgb(30,74,105));
     bar(x,225,clamp(candidate().performance[j],0.f,1.f)*111,5,ice);
    }
    overlay.colors(first);first=overlay.used;
    for(int i=-1;i<=1;i++){
     int idx=int(choice)+i;if(idx<0||idx>=int(starters.size()))continue;
     u32 h=~0u;for(auto c:"CARSELECT_MANUFACTURER_"+starters[idx].brand)h=h*33+u8(c);
     tunnel.icon(h,200+i*62,16,i?39:63,i?rgb(162,220,255,175):white);
    }
    if(overlay.used>first){overlay.batch(tunnel.atlas,first);first=overlay.used;}
    text(8,3,"CHOOSE A CAR",white,.97f,112);
    text(289,5,"Bank  "+to_string(campaign.profile.bank),white,.88f,106);
    for(int j=0;j<3;++j)text(12+j*131,205,j==0?"Acceleration":j==1?"Top speed":"Handling",white,.78f,113);
    overlay.batch(overlay.gauge,first);return;
   }
   bar(0,0,400,32,rgb(6,16,28,217));bar(0,31,400,1,ice);
   bar(0,209,400,31,rgb(5,12,23,227));bar(0,209,400,1,rgb(41,96,129));
   overlay.colors(first);first=overlay.used;
   bool preview=screen==ready;
   text(13,5,preview?"UNDERGROUND":raceNumber?currentCard(raceNumber,roundNumber).route:"OLYMPIC SQUARE",white,1.11f,255);
   text(290,6,preview?"GARAGE":mode(raceNumber),ice,1,97);
   string tail=paused?"PAUSED":screen==result&&series.event?(string("Round ")+to_string(series.round)+" / "+to_string(league::count(series.event))+"  -  "+to_string(series.totals()[0])+" pts"):screen==result?(engine.session->player_won()?"YOU WIN":"RACE RESULTS"):
    preview?(playerName=="PEUGOT"?"PEUGEOT 206":shownCar()):"BRIAN    /    LOLA    /    BRETT";
   text(200,215,tail,gold,.97f,375,true);
   overlay.batch(overlay.gauge,first);
  }
 }
};
static Garage fe;
