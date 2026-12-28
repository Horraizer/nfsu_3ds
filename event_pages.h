// Inside Garage. The map and briefing share the event identity. Only
// the briefing changes difficulty. The player can read it on either screen.
static string eventFormat(unsigned n,bool& reverse){
 nfsu::SupportedRaceSelection s;
 if(!nfsu::supported_race_selection(n,campaign.profile.tournament.round,s))return mode(n);
 string info=mode(n);
 if(s.type==nfsu::RaceType::circuit||s.type==nfsu::RaceType::drift||s.type==nfsu::RaceType::lap_knockout)
  info+="   /   "+to_string(s.slot.laps)+(s.slot.laps==1?" lap":" laps");
 reverse=s.slot.direction!=0;
 return info;
}
void briefingDescription(const char* message){
 string rest=message;replace(rest.begin(),rest.end(),'^',' ');
 size_t pos=0;
 for(int row=0;row<5;row++){
  pos=rest.find_first_not_of(' ',pos);
  if(pos==string::npos)break;
  size_t end=pos,word=pos;float width=0;
  while(end<rest.size()){
   unsigned char c=rest[end];
   width+=c<128?atlas.lap_fonts[0][c].advance*.84f:0;
   if(width>235.f&&row<4&&word>pos){end=word;break;}
   if(c==' ')word=end;
   ++end;
  }
  text(151,86+row*17,rest.substr(pos,end-pos),white,.84f,237);
  pos=end;
 }
}
void eventPages(unsigned first){
 const unsigned event=selected(),difficulty=campaign.profile.difficulty;
 const bool selectLevel=briefing();
 const auto& options=campaign.available;
 const size_t activeRow=find(options.begin(),options.end(),event)-options.begin();
 const size_t start=activeRow>=5?activeRow-4:0;
 const size_t stop=min(start+5,options.size());
 const auto round=campaign.profile.tournament.round;
 auto& card=currentCard(event,round);
 auto media=campaign.catalog.media(event);
 auto prize=[&](unsigned i){return "$"+to_string(media->reward[i]);};
 const char* levels[]={"EASY","MEDIUM","HARD"};
 const u32 ink=rgb(6,23,36),line=rgb(39,87,113);
 bool reverse=false;
 auto info=eventFormat(event,reverse);
 const auto rounds=league::count(event);
 if(rounds>1)info=selectLevel?"Round "+to_string(round+1)+" / "+to_string(rounds)+(reverse?"":"   -   Forward"):to_string(rounds)+" races - "+mode(event);
 overlay.batch(overlay.gauge,first);first=overlay.used;
 // Lower display: the map lists only available events, in input order.
 // Keep the music strip independent so a title change never moves a row.
 bar(0,0,320,187,ink);
 bar(0,30,320,1,ice);bar(0,158,320,1,line);
 if(selectLevel){
  bar(10,68,300,53,rgb(16,52,75));
  bar(10,68,4,53,gold);bar(306,68,4,53,gold);
  bar(205,75,1,39,line);
 }else{
  int y=34;
  for(size_t row=start;row<stop;++row){
   auto n=options[row];
   if(n==event){
    bar(6,y,308,24,rgb(12,77,104));bar(6,y,5,24,gold);
   }
   y+=24;
  }
 }
 overlay.colors(first);first=overlay.used;
 text(11,3,selectLevel?(round?"TOURNAMENT":"DIFFICULTY"):"RACE MAP",ice,1.07f,177);
 text(190,5,"Bank   $"+to_string(campaign.profile.bank),gold,.89f,120);
 if(selectLevel){
  text(160,36,"#"+to_string(event)+"   "+mode(event)+"   /   "+card.route,white,1.02f,302,true);
  text(108,78,round?string(levels[difficulty]):string("<   ")+levels[difficulty]+"   >",gold,1.29f,166,true);
  text(258,70,"PRIZE",ice,.73f,87,true);
  text(258,89,prize(difficulty),white,1.04f,90,true);
  text(160,129,dropSeries?"Leave and lose the standings?":round?"Round "+to_string(round+1)+" / "+to_string(rounds)+"     -     "+to_string(campaign.profile.tournament.totals()[0])+" points":"Left / Right    Change difficulty",ice,.91f,298,true);
  if(!dropSeries)text(160,146,isDriftCard()?string(manualChoice?"Y Manual ZL-/ZR+":"Y Automatic")+(gcChoice?"   Down  GC":"   Down  Shared"):canSelectGearbox()?(manualChoice?"Y   Manual     ZL - / ZR +":"Y   Automatic"):"Drag     Up + / Down -",gold,.78f,300,true);
  text(160,162,dropSeries?"A   Leave series       B   Cancel":round?"A   Race       X   Auto       B   Leave series":"A   Start       X   Auto       B   Map",white,.94f,305,true);
 }else{
  int y=34;
  for(size_t row=start;row<stop;++row){
   auto n=options[row];
   bool active=n==event;
   text(16,y+2,"#"+to_string(n),active?gold:ice,.85f,31);
   text(49,y+2,mode(n),active?white:ice,.89f,111);
   text(166,y+2,currentCard(n,0).route,active?white:ice,.88f,142);
   y+=24;
  }
  text(160,162,"Left / Right    Event      A   Details      B   Back",white,.85f,303,true);
 }
 overlay.batch(overlay.gauge,first);
 overlay.begin(false);
 card.draw(selectLevel);
 first=overlay.used;
 bar(0,0,400,34,ink);bar(0,33,400,1,ice);
 bar(0,0,43,33,rgb(9,66,91));
 if(selectLevel){
  for(unsigned i=0;i<3;++i){
   const float x=6+i*130;
   bar(x,182,128,52,i==difficulty?gold:rgb(15,49,69));
   if(i!=difficulty)bar(x,182,128,1,line);
  }
 }else{
  bar(207,110,183,1,line);
  bar(207,196,183,1,line);
 }
 overlay.colors(first);first=overlay.used;
 text(21,4,"#"+to_string(event),gold,1.06f,36,true);
 text(52,4,card.title,white,1.10f,338);
 if(selectLevel){
  text(151,37,info,gold,1.04f,reverse?164:239);
  if(reverse)text(321,39,"Reverse",gold,.83f,72);
  text(151,61,card.route,ice,.93f,145);
  if(!media->sender.empty())text(292,62,"From "+media->sender,ice,.81f,100);
  string message=card.message;
  auto token=message.find("%s");
  if(token!=string::npos)message.replace(token,2,nfsu::format_race_ticks(int(media->deadlines[difficulty]*4000+.5f)));
  briefingDescription(message.c_str());
  for(unsigned i=0;i<3;++i){
   const bool chosen=i==difficulty;
   float cx=70+i*130;
   string level=levels[i];
   text(cx,185,chosen?">  "+level+"  <":level,chosen?ink:white,1.01f,119,true);
   text(cx,208,prize(i),chosen?ink:ice,1.03f,119,true);
  }
 }else{
  text(210,46,card.route,white,1.19f,181);
  text(210,76,info,gold,1.04f,181);
  text(210,118,"Route",ice,.86f,55);
  text(266,117,reverse?"Reverse":"Forward",white,.94f,124);
  text(210,146,"Prize",ice,.86f,55);
  text(266,145,prize(0)+" - "+prize(2),white,.91f,122);
  const auto& status=campaign.profile.status;
  unsigned won=0,total=0;
  for(auto& s:league::slots)if(s.event&&s.round==0){
   ++total;if(status[s.event]==nfsu::kEventStatusWon)++won;
  }
  text(210,169,"Progress",ice,.86f,91);
  text(301,168,to_string(won)+" / "+to_string(total),white,.91f,88);
  text(299,203,"A   Select difficulty",gold,.98f,181,true);
 }
 overlay.batch(overlay.gauge,first);
}
