 unsigned hubRow=0;
 bool acknowledged40=false;
 nfsu::CareerInfoMenu info40;
 nfsu::CareerInfoValues stats40;
 string hubNotice;
 CareerHub careerHub()const{
  return {!campaign.available.empty(),campaign.profile.can_start_new_game_plus()};
 }
 bool finale40()const{
  return !acknowledged40&&!campaign.catalog.free_drive()&&campaign.profile.can_start_new_game_plus();
 }
 void refreshInfo(){
  stats40=campaign.catalog.info_values(campaign.profile,info40,metric);
  careerTrace("hub40 panel=%d tab=%u",int(info40.screen()),info40.category());
 }
 void drawHub40(){
  if(finale40()){
   text(15,10,"CONGRATULATIONS",gold,1.16f,290);
   string message=campaign.catalog.completion_message();
   for(char& c:message)if(c=='^'||c=='\n'||c=='\r')c=' ';
   vector<string> lines;
   while(!message.empty()){
    size_t n=message.size()>37?message.rfind(' ',37):string::npos;
    if(n==string::npos||!n)n=min<size_t>(37,message.size());
    lines.push_back(message.substr(0,n));message.erase(0,n);
    while(!message.empty()&&message[0]==' ')message.erase(0,1);
   }
   float step=min(19.f,86.f/max(1,int(lines.size())));
   for(unsigned i=0;i<lines.size();++i)text(24,47+i*step,lines[i],white,min(.86f,step/17),276);
   text(15,148,"A   Continue",ice,.94f,290);return;
  }
  if(info40.active()){
   bool ranks=info40.screen()==nfsu::CareerInfoScreen::rankings;
   text(15,3,ranks?"RANKINGS":"STATISTICS",ice,.99f,216);
   text(15,22,stats40.at("RaceMode_DATA"),gold,.9f,214);
   text(243,13,to_string(info40.category()+1)+" / "+to_string(info40.last()+1),white,.88f,58);
   for(int i=1;i<=(ranks?10:6);++i){
    string key=(i<10?"0":"")+to_string(i);
    if(ranks){
     text(i<=5?23:168,46+18*((i-1)%5),to_string(i)+"  "+stats40.at("PlayerName_DATA_"+key),white,.78f,134);
    }else{
     text(23,45+15*(i-1),stats40.at("StatsType_DATA_"+key),white,.73f,183);
     text(210,45+15*(i-1),stats40.at("Stats_DATA_"+key),ice,.75f,94);
    }
   }
   if(!ranks&&stats40.count("Notice"))text(15,143,"Partial history - earlier details unavailable",gold,.73f,290);
   if(ranks&&stats40.at("Unranked")=="1")text(15,143,"Unranked",gold,.77f,290);
   text(15,163,"Left / Right   Mode      B   Back",ice,.82f,290);return;
  }
  text(15,9,"UNDERGROUND",ice,1.16f,205);
  text(226,11,"$"+to_string(campaign.profile.bank),gold,1.01f,80);
  if(!newName.empty()){
   if(pendingProfile.id){
    text(24,48,"Profile saved: "+newName,gold,.92f,277);
    text(24,78,"Could not switch profiles.",white,.82f,277);
    text(20,146,"A   Retry selection      B   Back",ice,.94f,280);return;
   }
   text(24,48,"Start New Game+ as "+newName+"?",gold,.92f,277);
   text(24,78,"Your current profile will be kept.",white,.82f,277);
   text(20,146,"A   Create      B   Cancel",ice,.94f,280);return;
  }
  const auto hub=careerHub();
  for(unsigned i=0;i<hub.size();i++){
   const unsigned y=hub.size()==7?38+20*(i/2):49+23*(i/2);
   text(23+144*(i%2),y,string(i==hubRow?"> ":"  ")+hub.entry(i).label,i==hubRow?gold:white,.86f,136);
  }
  text(23,118,hubNotice.empty()?"Style   "+to_string(campaign.profile.style_points):hubNotice,hubNotice.empty()?ice:gold,.79f,278);
  text(15,145,"A   Select       X   Customize",white,.83f,291);
  text(15,165,"B   Main menu     L/R   Rotate",ice,.77f,291);
 }
