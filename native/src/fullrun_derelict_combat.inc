// Original Derelict combat. Included inside DerelictRun to share its room
// geometry, event stream and retained state. All visual assets are original.
static constexpr const char *mob_names[6]={"skimmer","warden","lancer","bomber","bulwark","prism"};
static constexpr int move_n[6]={15,14,15,15,14,15},move_ms[6]={1320,1000,1320,1320,1000,1320};
static constexpr int attack_n[6]={21,26,21,21,48,21},attack_ms[6]={1386,1782,1386,1386,5544,1386};
static constexpr int death_n[6]={9,24,9,9,27,9},death_ms[6]={594,1650,594,594,1980,594};
static constexpr int mob_hp[6]={972,1728,1404,1296,5184,1944}; // 60 % of stage 4's 1620,2880,2340,2160,8640,3240 ("too hard"): DERELICT_DESIGN.md stage 11

String image_vid(const String &key,int width,int height,int frame=0,bool mirror=false) {
	return "barsteak.derelict:"+key+":"+String::num_int64(width)+":"+String::num_int64(height)+":"+String::num_int64(frame*2+(mirror ? 1 : 0));
}
String mob_vid(int species,const String &action,int frame,bool mirror=false) {
	int count=action=="attack" ? attack_n[species] : action=="death" ? death_n[species] : move_n[species];
	return image_vid("sheet-"+String(mob_names[species])+"-"+action+"-"+String::num_int64(count)+"-v3",species==4 ? 192 : 128,species==4 ? 192 : 128,frame,mirror);
}
void add_live(Room &room,Array &events,int64_t id,const Dictionary &p,bool initial=false) {
	room.live[id]=p;
	if (initial) {Array objects=Dictionary(room.recipe["world"])["objects"];objects.push_back(a({id,p}));Array dyn=room.recipe["dynamic_ids"];dyn.push_back(id);}
	else events.push_back(d({{"kind","create"},{"id",id},{"props",p}}));
}
void move_live(Room &room,Array &events,int64_t id,double x,double y,int ms=66) {
	auto found=room.live.find(id);if(found==room.live.end()) return;
	found->second["xmp"]=int64_t(x*MP);found->second["ymp"]=int64_t(y*MP);
	events.push_back(d({{"kind","move"},{"id",id},{"x",int64_t(x*MP)},{"y",int64_t(y*MP)},{"dt",ms}}));
}
void animate_mob(Room &room,Array &events,Drone &bot) {
	int count=bot.action=="attack" ? attack_n[bot.species] : move_n[bot.species];
	int duration=bot.action=="attack" ? attack_play_ms(bot.species) : move_ms[bot.species]; // faster attack playback, every frame kept: DERELICT_DESIGN.md stage 10
	int frame=int((room.time-bot.clip_at)*1000*count/duration);
	frame=bot.action=="attack" ? std::min(count-1,frame) : frame%count;
	bool flip=int(room.live[bot.id].get("facing",0))==180;
	String vid=mob_vid(bot.species,bot.action,std::max(0,frame),flip);
	if (String(room.live[bot.id].get("vid",""))!=vid) props(room,events,bot.id,d({{"vid",vid}}));
}
void mob_action(Drone &bot,const String &action,double now) {
	if (bot.action!=action) {bot.action=action;bot.clip_at=now;bot.frame=-1;}
}
double floor_below(const Room &room,double x,double y) const {
	for (double py=std::max(24.,y);py<room_height()-8;py+=2) if(solid_at(room,x,py)) return py;
	return room_height()-24;
}
bool mob_clear(const Room &room,const Drone &bot,double x,double y) const {
	double hw=bot.species==4 ? 27 : 15,hh=bot.species==4 ? 31 : bot.species==1 ? 23 : 15;
	for(double dx:{-hw,0.,hw})for(double dy:{-hh,0.,hh})if(solid_at(room,x+dx,y+dy))return false;
	return true;
}
bool spawn_mob(Room &room,Array &events,int species,double cx,double cy,double left,double right,bool initial=false) {
	Drone bot;bot.species=species;bot.maxhp=bot.hp=mob_hp[species];
	bot.id=50000+int64_t(room.drones.size())*2;bot.x=bot.home_x=cx;bot.y=bot.home_y=cy;
	bot.min_x=left;bot.max_x=right;bot.cooldown=1.1+double(room.drones.size()%4)*.22;
	int width=species==4 ? 56 : 32,height=species==4 ? 64 : species==1 ? 48 : 32;
	if(species==1 || species==4)bot.y=bot.home_y=floor_below(room,cx,cy+height/2)-height/2;
	if(!mob_clear(room,bot,bot.x,bot.y))return false;
	Dictionary p=d({{"xmp",int64_t((bot.x-width/2)*MP)},{"ymp",int64_t((bot.y-height/2)*MP)},
		{"wmp",int64_t(width*MP)},{"hmp",int64_t(height*MP)},{"vid",mob_vid(species,"move",0)},
		{"draw",true},{"decorate",false},{"boundsworld",false},{"ownertype",2},{"hitpoints",bot.hp},{"maxhitpoints",bot.hp},
		{"damage",species==4 ? 48 : species==2 ? 38 : 26},{"armor",species==4 ? 40 : 15},{"blocktype",1},
		{"removetype",0},{"terraintype",mob_solid(species) ? 1 : 0}, /* only the big ones are walls: stage 10 */{"z",9},{"soundprefix","dumb.inorg"},{"facing",0}});
	add_live(room,events,bot.id,p,initial);room.drones.push_back(bot);
	if(initial){Array ids=room.recipe["enemy_ids"];ids.push_back(bot.id);}
	return true;
}
void bolt(Room &room,Array &events,double x,double y,double angle,double speed,int damage=34,double life=3.8,int64_t target=0) {
	if(room.shots.size()>=320)return;
	speed*=SHOT_SPEED;life/=SHOT_SPEED; // 75 % speed, the same reach: DERELICT_DESIGN.md stage 11
	int64_t id=room.next_id;room.next_id+=2;double vx=std::cos(angle)*speed,vy=std::sin(angle)*speed;
	Dictionary p=d({{"xmp",int64_t((x-4)*MP)},{"ymp",int64_t((y-4)*MP)},
		{"wmp",4096},{"hmp",4096},{"vid",image_vid("sheet-bolt-move-9-v3",32,32)},
		{"draw",true},{"decorate",false},{"boundsworld",false},{"ownertype",2},{"damage",damage},
		{"blocktype",4},{"removetype",3},{"lifetime",int(life*1000)},{"z",8},
		{"move",d({{"vel",d({{"xvel",int64_t(vx*131.072)},{"yvel",int64_t(vy*131.072)}})}})}});
	add_live(room,events,id,p);room.shots.push_back({id,x-4,y-4,vx,vy,life});
	room.shots.back().target=target;room.shots.back().guidance=target ? 1.6 : 0;
}
void fan(Room &room,Array &events,double x,double y,double tx,double ty,int count,double spread,double speed,int damage=34) {
	double angle=std::atan2(ty-y,tx-x);
	for(int i=0;i<count;++i)bolt(room,events,x,y,angle+(i-(count-1)/2.)*spread,speed,damage);
}
void ring(Room &room,Array &events,double x,double y,int count,double angle,double speed,int gap=2,int damage=34) {
	// The omitted adjacent spokes form a deliberate rotating dodge lane.
	for(int i=gap;i<count;++i)bolt(room,events,x,y,angle+i*6.283185307179586/count,speed,damage);
}
void death_fx(Room &room,Array &events,const Drone &bot) {
	int64_t id=room.next_id;room.next_id+=2;
	Dictionary p=room.live.count(bot.id) ? room.live[bot.id].duplicate(true) : Dictionary();
	if(p.is_empty())return;
	p["vid"]=mob_vid(bot.species,"death",0);p["ownertype"]=0;p["damage"]=0;p["invulnerable"]=true;
	p["blocktype"]=0;p["removetype"]=0;p["terraintype"]=0;
	p.erase("hitpoints");p.erase("maxhitpoints");p.erase("move");p.erase("soundprefix");
	add_live(room,events,id,p);room.fx.push_back({id,bot.species,death_n[bot.species],-1,0,death_ms[bot.species]/2000.});
}
void effects_step(Room &room,Array &events,double dt) {
	for(CombatFx &fx:room.fx){fx.age+=dt;int frame=std::max(0,std::min(fx.frames-1,int(fx.age/fx.duration*fx.frames))); // staggered starts: DERELICT_DESIGN.md stage 7
		if(fx.age>=fx.duration){remove(room,events,fx.id,1);continue;}
		if(frame!=fx.last){props(room,events,fx.id,d({{"vid",fx.key.is_empty() ? mob_vid(fx.species,"death",frame) : image_vid(fx.key,fx.width,fx.height,frame)}}));fx.last=frame;}}
	room.fx.erase(std::remove_if(room.fx.begin(),room.fx.end(),[](const CombatFx &fx){return fx.age>=fx.duration;}),room.fx.end());
}
void trap_objects(Room &room,Trap &t,bool initial) {
	Array rows,events;Box mount=t.area;String key=t.kind=="bossfloor" ? "sheet-trapdeck-idle-10-v3" : "sheet-trapfloor-idle-10-v3";
	if(t.kind=="turret"){key="sheet-trapgun-idle-10-v3";mount={t.area.x,t.area.y,36,36};}
	else if(t.kind=="beam"){key="sheet-traplaser-idle-8-v3";mount={t.area.x-24,t.area.y-12,24,30};}
	else if(t.kind=="crusher"){key="sheet-trapcrusher-idle-10-v3";mount={t.area.x,t.area.y-40,t.area.w,40};}
	else mount={t.area.x,t.area.y+t.area.h-10,t.area.w,12};
	Dictionary p=shape(mount,SOLID);p["vid"]=image_vid(key,int(mount.w*2),int(mount.h*2));p["boundsworld"]=false;p["z"]=14;
	if(t.kind=="turret"){p["ownertype"]=2;p["hitpoints"]=t.hp;p["maxhitpoints"]=t.hp;p["invulnerable"]=false;p["armor"]=25;p["soundprefix"]="dumb.inorg";}
	add_live(room,events,t.mount,p,initial);
	Box warning=t.area;if(t.kind=="crusher")warning={t.area.x,t.area.y+t.area.h-6,t.area.w,6};
	if(t.kind=="turret")warning={t.area.x+10,t.area.y,6,6};
	String warn=t.kind=="crusher" ? "sheet-trapram-warning-10-v3" : t.kind=="beam" ? "sheet-trapbeam-warning-8-v3" : t.kind=="turret" ? "trap-warning-lamp-v3" : t.kind=="bossfloor" ? "sheet-trapdeck-warning-10-v3" : "sheet-trapfloor-warning-10-v3";
	rect(rows,t.warning,warning,0x88ffc36a,d({{"vid",image_vid(warn,int(warning.w*2),int(warning.h*2))},{"draw",false},{"z",7},{"boundsworld",false}}));
	Box hazard=t.area;if(t.kind=="crusher")hazard.h=48;
	String active=t.kind=="beam" ? "sheet-trapbeam-active-8-v3" : t.kind=="bossfloor" ? "sheet-trapdeck-active-8-v3" : "sheet-trapfloor-active-8-v3";
	Dictionary danger=d({{"vid",image_vid(active,int(hazard.w*2),int(hazard.h*2))},{"draw",false},{"ownertype",2},{"damage",0},{"armorpierce",80},{"z",6},{"boundsworld",false}});
	if(t.kind=="crusher"){
		Dictionary h=shape(hazard,ACTIVE);h.merge(danger,true);h["vid"]=image_vid("sheet-trapram-idle-10-v3",int(hazard.w*2),96);h["draw"]=true;rows.push_back(a({t.hazard,h}));
		Dictionary shaft=shape({t.area.x+t.area.w/2-8,t.area.y-4,16,16},SOLID);
		shaft.merge(d({{"vid",image_vid("trap-hydraulic-shaft-v3",32,32)},{"z",5},{"ownertype",0}}),true);rows.push_back(a({t.mount+6,shaft}));
	}else rect(rows,t.hazard,hazard,0xbb26dfff,danger);
	for(int i=0;i<rows.size();++i){Array row=rows[i];add_live(room,events,row[0],row[1],initial);}
	Array specs=room.recipe["traps"];specs.push_back(d({{"kind",gs(t.kind)},{"box",values(t.area)},{"mount",t.mount},{"warning",t.warning},{"hazard",t.hazard},{"warning_seconds",1.1}}));
}
bool trap_surface(Room &room,double want,double left,double right,double width,double &x,double &floor) {
	for(int shift=0;shift<=96;shift+=16)for(int dir:{-1,1}){
		double cx=want+shift*dir;if(cx-width/2<left+16 || cx+width/2>right-16)continue;
		for(double y=floor_level()-256;y<room_height()-64;y+=2){
			if(!solid_at(room,cx,y) || solid_at(room,cx,y-1))continue;
			if(!solid_at(room,cx-width/2+2,y) || !solid_at(room,cx+width/2-2,y))continue;
			if(solid_at(room,cx,y-72))continue;x=cx;floor=y;return true;}}
	return false;
}
void seed_defenses(Room &room,const String &role) {
	Array pieces=room.recipe["pieces"];
	for(int i=0;i<pieces.size();++i){if(role=="entry" && i==0)continue;Dictionary p=pieces[i];double left=p["x"],w=p["width"];
		for(int n=0;n<3;++n){double x=0,fy=0,want=left+144+n*176;
			if(!trap_surface(room,want,left,left+w,n==0 ? 80 : 40,x,fy))continue;
			Trap t;t.mount=80000+int64_t(room.traps.size())*8;t.warning=t.mount+2;t.hazard=t.mount+4;t.slot=(i+n)%3;t.hp=1440; /* 60 %: stage 11 */
			if(n==0){t.kind="floor";t.area={x-40,fy-28,80,28};}
			else if(n==1){t.kind="turret";t.area={x-18,fy-36,36,36};}
			else if(i%2==0){
				double ceiling=fy-128;for(double y=fy-96;y>48;y-=2)if(solid_at(room,x,y)){ceiling=y+2;break;}
				if(fy-ceiling<160)continue;t.kind="crusher";t.area={x-24,ceiling+24,48,fy-ceiling-24};
			}else{t.kind="beam";t.area={x-60,fy-96,120,6};if(!sight(room,t.area.x,t.area.y,t.area.x+120,t.area.y))continue;}
			trap_objects(room,t,true);room.traps.push_back(t);
		}
	}
}
void defenses_step(Room &room,Array &events,const Array &players,double dt) {
	for(Trap &t:room.traps){if(t.disabled)continue;
		if(t.kind=="wallturret"){wall_turret_step(room,events,t,players,dt);continue;}
		if(t.kind=="bossfloor"){
			Custodian &b=room.boss;if(!b.active || b.dead){show(room,events,t.warning,false);show(room,events,t.hazard,false);continue;}
			int rotation=int(b.age/3.4)%8;int lane=(t.slot-rotation+8)%8;
			bool chosen=boss_lane_chosen(room,lane);double cycle=std::fmod(b.age,3.4); // spread lanes, never adjacent: DERELICT_DESIGN.md stage 7
			int phase=!chosen ? 0 : cycle<1.2 ? 1 : cycle<2.35 ? 2 : 0;
			if(phase!=t.phase){show(room,events,t.warning,phase==1);show(room,events,t.hazard,phase==2,phase==2 ? 58 : 0);t.phase=phase;}continue;
		}
		Dictionary target;double nearest=480;
		for(int i=0;i<players.size();++i){Dictionary p=players[i];double px=(double(p.get("xmp",0))+7680)/MP,py=(double(p.get("ymp",0))+10752)/MP;
			double distance=std::hypot(px-t.area.x-t.area.w/2,py-t.area.y-t.area.h/2);
			if(distance<nearest){nearest=distance;target=p;}}
		if(target.is_empty()){t.clock=0;if(t.phase!=0){show(room,events,t.warning,false);show(room,events,t.hazard,false);t.phase=0;}continue;}
		t.clock+=dt;double local=t.clock-1.2-t.slot*.55,cycle=local<0 ? -1 : std::fmod(local,trap_period(t)); // trap guns 3.2 s: stage 10
		int phase=cycle<0 || cycle>2.15 ? 0 : cycle<1.1 ? 1 : 2;
		if(phase==1 && t.phase!=1){t.aim_x=(double(target.get("xmp",0))+7680)/MP;t.aim_y=(double(target.get("ymp",0))+10752)/MP;t.fired=0;}
		if(phase!=t.phase){show(room,events,t.warning,phase==1);show(room,events,t.hazard,phase==2 && t.kind!="turret",phase==2 && t.kind!="turret" ? t.kind=="crusher" ? 72 : 48 : 0);t.phase=phase;}
		if(phase==2 && t.kind=="turret"){
			int shots=std::min(5,1+int((cycle-1.1)/.16));while(t.fired<shots){
				if(sight(room,t.area.x+18,t.area.y+12,t.aim_x,t.aim_y))fan(room,events,t.area.x+18,t.area.y+12,t.aim_x,t.aim_y,3,.08,285,38);++t.fired;}
		}
		if(phase==2 && t.kind=="crusher"){
			double travel=std::clamp((cycle-1.1)/.28,0.,1.);move_live(room,events,t.hazard,t.area.x,t.area.y+std::max(0.,t.area.h-48)*travel,33);
		}
	}
}
void deploy_mine(Room &room,Array &events,double x,double y) {
	if(room.mines.size()>=16)return;
	double floor=floor_below(room,x,y);int64_t id=room.next_id;room.next_id+=2;
	Dictionary p=shape({x-12,floor-24,24,24},SOLID);p.merge(d({{"vid",image_vid("sheet-trapmine-idle-9-v3",48,48)},
		{"ownertype",2},{"damage",0},{"hitpoints",108},{"maxhitpoints",108},{"armor",0} /* 60 %: stage 11 */,{"invulnerable",false},{"z",12}}),true);
	add_live(room,events,id,p);room.mines.push_back({id,x,floor-12});
}
void mines_step(Room &room,Array &events,const Array &players,double dt) {
	for(Mine &mine:room.mines){if(mine.dead)continue;mine.age+=dt;
		trap_mine_pose(room,events,mine);
		bool near=false;for(int i=0;i<players.size();++i){Dictionary p=players[i];double x=(double(p.get("xmp",0))+7680)/MP,y=(double(p.get("ymp",0))+10752)/MP;
			if(std::hypot(x-mine.x,y-mine.y)<128 && sight(room,mine.x,mine.y,x,y))near=true;}
		if(mine.age>1.1 && near && mine.trigger<0)mine.trigger=.7;
		if(mine.trigger>=0){mine.trigger-=dt;
			if(mine.trigger<=0){ring(room,events,mine.x,mine.y,16,-1.9,220,3,42);trap_burst(room,events,mine.id,"sheet-trapmine-death-6-v3",6,.198,96);mine.dead=true;remove(room,events,mine.id,1);}}
	}
	room.mines.erase(std::remove_if(room.mines.begin(),room.mines.end(),[](const Mine &m){return m.dead;}),room.mines.end());
}
void mob_fire(Room &room,Array &events,Drone &bot) {
	if(bot.species==0)fan(room,events,bot.x,bot.y,bot.aim_x,bot.aim_y,5,.105,260,32);
	if(bot.species==1)fan(room,events,bot.x,bot.y-8,bot.aim_x,bot.aim_y,7,.075,300,36);
	if(bot.species==2){fan(room,events,bot.x,bot.y,bot.aim_x,bot.aim_y,9,.06,340,38);bot.state="dash";bot.timer=.38;}
	if(bot.species==3){deploy_mine(room,events,bot.x,bot.y+20);fan(room,events,bot.x,bot.y,bot.aim_x,bot.aim_y,5,.16,210,34);}
	if(bot.species==4){fan(room,events,bot.x,bot.y-12,bot.aim_x,bot.aim_y,13,.065,255,42);fan(room,events,bot.x,bot.y-12,bot.aim_x,bot.aim_y,7,.13,180,34);}
	if(bot.species==5)ring(room,events,bot.x,bot.y,18,room.time*.35,190,3,36);
}
void seed_mobs(Room &room,const String &role,double width,double height) {
	build_navigation(room,width,height);Array events;
	if(role=="boss"){seed_custodian(room,width);boss_seed_decks(room,width);seed_wall_turrets(room,role,width);boss_seed_turrets(room,width);return;} // decks, turrets: DERELICT_DESIGN.md stage 7
	if(role=="mid"){seed_midboss(room,width);return;} // the Lockdown Foreman: DERELICT_DESIGN.md stage 3
	Array parts=room.recipe["pieces"];
	int tier=role=="entry" ? 0 : role=="cargo" ? 1 : role=="reactor" ? 2 : role=="catwalks" ? 3 : role=="assembly" ? 4 : role=="hull" ? 5 : role=="approach" ? 6 : 3;
	static constexpr int roster[7][4]={{0,1,0,1},{0,1,3,1},{5,0,2,1},{0,2,3,5},{1,4,5,2},{2,3,0,4},{4,5,1,2}};
	for(int i=0;i<parts.size();++i){if(role=="entry" && i==0)continue;Dictionary part=parts[i];double left=part["x"],w=part["width"];
		int n=tier>=4 ? 3 : 2;
		for(int j=0;j<n;++j){int species=roster[std::min(tier,6)][(i+j)%4];
			int at=nearest_cell(room,left+160+j*160,floor_level()-128-(j%2)*128,left+72,left+w-72);
			if(at<0)continue;spawn_mob(room,events,species,(at%room.nx)*32+16,(at/room.nx)*32+16,std::max(288.,left-256),std::min(width-288,left+w+256),true);}
		route_extra_mobs(room,events,tier,i,n,left,w,width,roster[std::min(tier,6)]);} // route ramp: DERELICT_DESIGN.md stage 4
	int baseline=int(room.drones.size());
	if(preboss_role(role))preboss_spread_mobs(room,events,role,width,roster[std::min(tier,6)]); // open pre-boss rooms, spread robots (was triple_preboss): DERELICT_DESIGN.md stage 8
	if(!room.drones.empty()){
		const Drone &bot=room.drones.front();int at=-1;double best=1e30;
		for(int cell=0;cell<int(room.nav.size());++cell)if(room.nav[cell]){
			double x=(cell%room.nx)*32+16,y=(cell/room.nx)*32+16;
			if(x<bot.min_x || x>bot.max_x || std::hypot(x-bot.x,y-bot.y)<112 || std::hypot(x-bot.x,y-bot.y)>280)continue;
			bool clear=true;for(double dx:{-16.,16.})for(double dy:{-22.,22.})if(solid_at(room,x+dx,y+dy))clear=false;
			if(!clear || !sight(room,x,y,bot.x,bot.y))continue;
			double score=std::hypot(x-bot.x+144,y-bot.y-48);if(score<best){best=score;at=cell;}}
		if(at>=0){Dictionary entries=room.recipe["entries"];entries["security"]=a({int64_t(((at%room.nx)*32+1)*MP),int64_t(((at/room.nx)*32-5)*MP)});}}
	Dictionary meta=room.recipe["metadata"];meta["enemy_roster"]=a({"Skimmer","Warden","Lancer","Bomber","Bulwark","Prism"});meta["original_enemy_art"]=true;
	meta["baseline_enemy_count"]=baseline;meta["enemy_density_multiplier"]=baseline ? double(room.drones.size())/baseline : 1.; // stage 8
	meta["enemy_walls"]=true;meta["death_speed_multiplier"]=2;
	seed_defenses(room,role);
	if(role=="approach")seed_wall_turrets(room,role,width);
	production_seed(room,role,width); // assemblers and shutters: DERELICT_DESIGN.md stage 4b
	if(preboss_role(role))preboss_turrets(room,role,width); // more guns: DERELICT_DESIGN.md stage 8
}
void mobs_step(Room &room,Array &events,const Array &players,double dt) {
	for(Drone &bot:room.drones){if(bot.dead)continue;bot.cooldown-=dt;bot.repath-=dt;
		Dictionary target;double best=1e30;
		for(int i=0;i<players.size();++i){Dictionary p=players[i];double px=(double(p.get("xmp",0))+double(p.get("wmp",15360))/2)/MP,py=(double(p.get("ymp",0))+double(p.get("hmp",21504))/2)/MP;
			double distance=std::hypot(px-bot.x,py-bot.y);if(distance>=best || distance>600 || std::hypot(px-bot.home_x,py-bot.home_y)>850)continue;
			if(!bot.target && (distance>380 || !sight(room,bot.x,bot.y,px,py)))continue;best=distance;target=p;}
		bot.target=target.is_empty() ? 0 : int64_t(target.get("objid",1));
		double px=target.is_empty() ? bot.home_x : (double(target.get("xmp",0))+double(target.get("wmp",15360))/2)/MP;
		double py=target.is_empty() ? bot.home_y : (double(target.get("ymp",0))+double(target.get("hmp",21504))/2)/MP;
		bool visible=bot.target && sight(room,bot.x,bot.y,px,py),ground=bot.species==1 || bot.species==4;
		if(visible && int(room.live[bot.id].get("facing",0))!=(px>=bot.x ? 0 : 180))props(room,events,bot.id,d({{"facing",px>=bot.x ? 0 : 180}}));
		if(bot.species==5 && room.time>=bot.heal_at){bot.heal_at=room.time+2.5;
			for(Drone &ally:room.drones)if(!ally.dead && ally.id!=bot.id && ally.hp<ally.maxhp && std::hypot(ally.x-bot.x,ally.y-bot.y)<220 && sight(room,bot.x,bot.y,ally.x,ally.y)){
				ally.hp=std::min(ally.maxhp,ally.hp+180);props(room,events,ally.id,d({{"hitpoints",ally.hp}}));}}
		if(bot.state=="windup"){bot.timer-=dt;if(!visible || best>440){bot.state="pursuit";bot.cooldown=.6;mob_action(bot,"move",room.time);}
			else if(bot.timer<=0){if(sight(room,bot.x,bot.y,bot.aim_x,bot.aim_y))mob_fire(room,events,bot);
				if(bot.state!="dash"){bot.state="recovery";bot.timer=std::max(.264,attack_play_ms(bot.species)/1000.-mob_windup(bot.species));}bot.cooldown=mob_cooldown(bot.species);} // stage 10 cadence
			animate_mob(room,events,bot);continue;}
		if(bot.state=="hurt" || bot.state=="recovery"){bot.timer-=dt;
			if(bot.species==4 && bot.state=="recovery" && int(bot.timer*2)!=int((bot.timer+dt)*2) /* a fan each 0.5 s (was 0.25): stage 11 */ && bot.timer>1.5 && visible)
				fan(room,events,bot.x,bot.y-12,bot.aim_x,bot.aim_y,5,.09,260,40);
			if(bot.timer>0){animate_mob(room,events,bot);continue;}bot.state="pursuit";mob_action(bot,"move",room.time);}
		if(visible && best>=64 && best<=380 && bot.cooldown<=0 && bot.state!="dash"){
			bot.state="windup";bot.timer=mob_windup(bot.species); /* stage 10 */bot.aim_x=px;bot.aim_y=py;mob_action(bot,"attack",room.time);animate_mob(room,events,bot);continue;}
		double nx=bot.x,ny=bot.y,speed=bot.target ? 100 : 34;
		if(bot.state=="dash"){
			double dx=bot.aim_x-bot.x,dy=bot.aim_y-bot.y,len=std::max(1.,std::hypot(dx,dy));nx+=dx/len*420*dt;ny+=dy/len*420*dt;
			bot.timer-=dt;if(bot.timer<=0){bot.state="recovery";bot.timer=.28;}}
		else if(ground){
			double goal=bot.target ? px+(px>bot.x ? -180 : 180) : bot.home_x+std::sin(room.time*.4+bot.id)*72;
			double dx=std::clamp(goal-bot.x,-65*dt,65*dt);nx=std::clamp(bot.x+dx,bot.min_x,bot.max_x);
			if(!mob_clear(room,bot,nx,ny)){nx=bot.x;if(bot.species==1 && std::fabs(bot.vy)<1)bot.vy=-390;}
			bot.vy=std::min(600.,bot.vy+900*dt);double desired=ny+bot.vy*dt,delta=desired-ny;
			int steps=std::max(1,int(std::ceil(std::fabs(delta)/3.)));
			for(int i=0;i<steps;++i){double cy=ny+delta/steps;if(!mob_clear(room,bot,nx,cy)){bot.vy=0;break;}ny=cy;}
			bot.state=bot.target ? "pursuit" : "patrol";
		}else{
			double tx=bot.target ? px+(bot.x>=px ? 168 : -168) : bot.home_x+std::sin(room.time*.5+bot.id)*80;
			double ty=bot.target ? py-(bot.species==3 ? 160 : 96) : bot.home_y+std::sin(room.time*.8)*24;
			tx=std::clamp(tx,bot.min_x,bot.max_x);
			if(bot.repath<=0 || std::hypot(bot.way_x-bot.x,bot.way_y-bot.y)<4){navigate(room,bot,tx,ty);bot.repath=.35;}
			double dx=bot.way_x-bot.x,dy=bot.way_y-bot.y,len=std::hypot(dx,dy),step=std::min(len,speed*dt);
			if(len>0.1){nx+=dx/len*step;ny+=dy/len*step;}bot.state=bot.target ? "pursuit" : "patrol";}
		bool clear=true;int slices=std::max(1,int(std::ceil(std::hypot(nx-bot.x,ny-bot.y)/3.)));
		for(int i=1;i<=slices;++i)if(!mob_clear(room,bot,bot.x+(nx-bot.x)*i/slices,bot.y+(ny-bot.y)*i/slices)){clear=false;break;}
		if(clear){bot.x=nx;bot.y=ny;int w=bot.species==4 ? 56 : 32,h=bot.species==4 ? 64 : bot.species==1 ? 48 : 32;move_live(room,events,bot.id,bot.x-w/2,bot.y-h/2,std::max(1,int(dt*1000)));}
		else bot.repath=0;
		if(bot.action!="attack")mob_action(bot,"move",room.time);animate_mob(room,events,bot);
	}
	mines_step(room,events,players,dt);effects_step(room,events,dt);
}

// Four-stage Custodian: destructible arms, exposed/detached head, exposed
// reactor, then a mobile meltdown. Core 88,000; total base health 168,000 (was 150,000 / 330,000: DERELICT_DESIGN.md stage 7).
Box boss_box(const Room &room,int part) const {
	double x=room.boss.x,f=floor_level();
	if(part==0)return {x-80,f-256,160,152}; /* the core fits its art (was 160 tall, 152 drawn): hitbox fit */if(part==1)return {x-33,f-326,66,72}; /* the head fits its art (was 104 wide, 65 drawn): DERELICT_DESIGN.md hitbox fit */
	if(part==2)return {x-164,f-252,92,152};if(part==3)return {x+72,f-252,92,152};
	return {x+(part==4 ? -86 : 0),f-112,86,112};
}
void seed_custodian(Room &room,double width) {
	Custodian &b=room.boss;b.cx=b.x=width/2;Array events,ids;
	static const char *parts[]={"core","head","leftarm","rightarm","leftleg","rightleg"};
	for(int i=0;i<6;++i){Box box=boss_box(room,i);Dictionary p=shape(box,SOLID);
		p.merge(d({{"vid",image_vid("custodian-"+String(parts[i])+(i<=1 ? "-fit" : "")+"-v3",int(box.w*2),int(box.h*2))}, /* core and head: their art cropped to its pixels: hitbox fit */
			{"ownertype",i<4 ? 2 : 0},{"damage",i>=2 && i<=3 ? 44 : 0},{"invulnerable",true},
			{"z",i<2 ? 10 : 12},{"boundsworld",false},{"soundprefix","dumb.inorg"},{"terraintype",1}}),true);
		if(i==2 || i==3)p["vid"]=image_vid("sheet-custodian"+String(i==2 ? "left" : "right")+"-idle-28-v3",256,384,0);
		if(i<4){p["hitpoints"]=b.hp[i];p["maxhitpoints"]=b.maxhp[i];p["armor"]=i>=2 ? 35 : 20;ids.push_back(b.ids[i]);}
		add_live(room,events,b.ids[i],p,true);}
	Array hover=room.recipe["hover_platform_ids"];
	for(int i=0;i<hover.size();++i){int64_t id=hover[i];Dictionary p=room.live[id];p.erase("move");
		b.platforms.push_back({id,{double(p["xmp"])/MP,double(p["ymp"])/MP,double(p["wmp"])/MP,double(p["hmp"])/MP}});}
	Dictionary links=room.recipe["links"];for(const char *key:{"2","3"})if(links.has(key)){Dictionary link=links[key];link["requires"]=String(key)=="2" ? "escape_allowed" : "boss_defeated";}
	room.recipe["boss_ids"]=ids;Dictionary meta=room.recipe["metadata"];meta["boss_pending"]=false;
	Dictionary entries=room.recipe["entries"];entries["combat"]=a({int64_t((width/2-235)*MP),int64_t((floor_level()-42)*MP)});
	meta["custodian"]=d({{"base_total_hp",100800},{"base_core_hp",52800},{"stages",4},{"animated_parts",6},{"rig_pose_budgets",a({28,31,30,23})}});
	Array mark;rect(mark,71000,{b.x-60,floor_level()-8,120,8},WARNING,d({{"draw",false},{"z",7}}));
	for(int i=0;i<mark.size();++i){Array row=mark[i];add_live(room,events,row[0],row[1],true);}
	for(int i=0;i<8;++i){Trap t;t.kind="bossfloor";t.area={512+i*320.,floor_level()-28,300,28};t.slot=i;t.mount=72000+i*8;t.warning=t.mount+2;t.hazard=t.mount+4;
		trap_objects(room,t,true);room.traps.push_back(t);}
}
void boss_title(Room &room,Array &events,const String &text){events.push_back(d({{"kind","worldtitle"},{"text",text},{"x",50},{"y",18}}));}
void detach_part(Room &room,Array &events,int part) {
	Custodian &b=room.boss;int64_t old=b.ids[part];if(!room.live.count(old))return;
	Dictionary p=room.live[old].duplicate(true);remove(room,events,old,1);b.ids[part]=room.next_id;room.next_id+=2;
	p["invulnerable"]=true;p["ownertype"]=2;p["damage"]=0;p["hitpoints"]=1;p["maxhitpoints"]=1;
	add_live(room,events,b.ids[part],p);
}
void finish_custodian(Room &room,Array &events) {
	Custodian &b=room.boss;if(b.dead)return;b.dead=true;b.death_age=0;b.stage=5;
	for(Shot &s:room.shots){s.remaining=0;remove(room,events,s.id,1);}room.shots.clear();
	for(Trap &t:room.traps){t.disabled=true;show(room,events,t.warning,false);show(room,events,t.hazard,false);}
	show(room,events,71000,false);
	boss_turrets_shutdown(room,events); // the guns power down, lasers end: DERELICT_DESIGN.md stage 7
	for(Drone &bot:room.drones)if(!bot.dead){death_fx(room,events,bot);remove(room,events,bot.id,1);bot.dead=true;}
	for(int i=0;i<6;++i)if(room.live.count(b.ids[i]))props(room,events,b.ids[i],d({{"damage",0},{"ownertype",0},{"invulnerable",true},{"terraintype",0}}));
	// Native GeneralUpdate.ScreenFlash: 90 ms rise, 550 ms white, 1300 ms fade.
	// Rewards settle behind the whiteout; victory/exit wait for the full fade.
	events.push_back(d({{"kind","screenflash"},{"start",90},{"hold",550},{"end",1300},{"color",int64_t(0xffffffff)}}));
	events.push_back(d({{"kind","screenshake"},{"magnitude",12},{"duration",640}}));
}
void custodian_feedback(Room &room,Array &events,const Dictionary &feedback) {
	Custodian &b=room.boss;if(custodian_gate_admin(room,feedback))return; // stage gates: DERELICT_DESIGN.md stage 2
	boss_chase_damage(room,feedback); // who hurt it, for the chase target: DERELICT_DESIGN.md stage 7
	if(b.dead || !b.active)return;
	int64_t id=feedback.get("victim",feedback.get("objid",0));String kind=feedback.get("kind","");
	for(int i=0;i<4;++i){if(id!=b.ids[i] || !room.live.count(id))continue;
		bool vulnerable=(b.stage<=1 && i>=2) || (b.stage==2 && i==1) || (b.stage>=3 && i==0);
		if(!vulnerable)return;
		if(kind=="damage")b.hp[i]-=std::max(0,int(feedback.get("value",0)));
		if(kind=="destroy" && int(feedback.get("reason",0))==2)b.hp[i]=0;
		custodian_gate_hold(room,i); // stage gates: DERELICT_DESIGN.md stage 2
		if(b.hp[i]>0){props(room,events,id,d({{"hitpoints",b.hp[i]}}));continue;}
		b.hp[i]=0;
		if(i>=2){detach_part(room,events,i);if(!b.hp[2] && !b.hp[3]){b.stage=2;b.attack_age=-1;b.attack_at=room.time+2;
			props(room,events,b.ids[1],d({{"invulnerable",false}}));}}
		else if(i==1){detach_part(room,events,1);b.stage=3;b.attack_age=-1;b.attack_at=room.time+2;
			props(room,events,b.ids[0],d({{"invulnerable",false}}));}
		else finish_custodian(room,events);
	}
	if(b.stage==3 && b.hp[0]<=b.maxhp[0]*CUSTODIAN_MELTDOWN){ // meltdown line .3 -> .5: DERELICT_DESIGN.md stage 7
		b.stage=4;b.attack_age=-1;b.attack_at=room.time+1.5;}
}
void custodian_step(Room &room,Array &events,const Array &players,double dt) {
	Custodian &b=room.boss;double f=floor_level();
	if(b.dead){b.death_age+=dt;boss_shutdown_step(room,events,dt); /* DERELICT_DESIGN.md stage 7 */double t=std::min(1.,std::floor(b.death_age/.759*23)/22.);
		for(int i=0;i<6;++i){Box p=boss_box(room,i);move_live(room,events,b.ids[i],p.x+(i-2.5)*120*t,p.y+150*t*t-80*t,66);}
		if(b.death_age>=.759)for(int i=0;i<6;++i)remove(room,events,b.ids[i],1);
		if(b.death_age>=1.94)b.stage=6;
		return;}
	Dictionary target;double best=1e30;
	for(int i=0;i<players.size();++i){Dictionary p=players[i];double x=(double(p.get("xmp",0))+7680)/MP,y=(double(p.get("ymp",0))+10752)/MP;
		double distance=std::hypot(x-b.x,y-f+160);if(distance<best){best=distance;target=p;}}
	if(target.is_empty())return;
	double px=(double(target.get("xmp",0))+7680)/MP,py=(double(target.get("ymp",0))+10752)/MP;
	if(!b.active && best<1000 && px>448){b.active=true;b.stage=1;b.attack_at=room.time+2.4;
		double scale=custodian_party_scale(int(players.size())); // DERELICT_DESIGN.md stage 7
		for(int i=0;i<4;++i){b.hp[i]=b.maxhp[i]=int(b.maxhp[i]*scale);props(room,events,b.ids[i],d({{"hitpoints",b.hp[i]},{"maxhitpoints",b.maxhp[i]}}));}
		for(int i=2;i<=3;++i)props(room,events,b.ids[i],d({{"invulnerable",false}}));
		boss_title(room,events,"THE CUSTODIAN");}
	if(!b.active)return;b.age+=dt;
	if(custodian_gate_release(room,events))return; // stage gates: DERELICT_DESIGN.md stage 2
	auto muzzle=[&](int part,double u,double v){const Dictionary &p=room.live[b.ids[part]];
		return std::pair<double,double>{(double(p.get("xmp",0))+double(p.get("wmp",0))*u)/MP,(double(p.get("ymp",0))+double(p.get("hmp",0))*v)/MP};};
	if(b.stage<3)b.x=std::clamp(b.x,640.,double(room.recipe.get("width",3584))-640.);
	boss_chase_step(room,events,players,dt); // the ETL chase replaces the reactor's floor slide: DERELICT_DESIGN.md stage 7
	boss_patterns_step(room,events,players,px,py,dt); // the pattern director replaces V7's attack block: DERELICT_DESIGN.md stage 7
	boss_decks_step(room,events,b.age); // decks: DERELICT_DESIGN.md stage 7 (was the platform loop below)
	if(room.time>=b.rig_at){b.rig_at=room.time+.033;
		// Independent articulated parts: 28-pose idle, 31-pose charge,
		// 30-pose attack and 23-pose death timelines match regular boss budgets.
		double cycle=b.attack_age<0 ? std::fmod(b.age,4.620)/4.620 : b.attack_age<1.98 ? b.attack_age/1.98 : std::min(1.,(b.attack_age-1.98)/1.98);
		int poses=b.attack_age<0 ? 28 : b.attack_age<1.98 ? 31 : 30;
		double wave=std::sin(std::floor(cycle*poses)/poses*6.283185307179586);
		for(int i=0;i<6;++i){Box p=boss_box(room,i);double x=p.x,y=p.y;
			if(i==0){y+=wave*4;if(b.stage==4)y-=72+std::sin(b.age*2)*20;}
			if(i==1 && b.stage==2){x=b.x-33+std::sin(b.age)*100;y=f-230+std::sin(b.age*1.3)*28;}
			if(i==1 && b.stage>=3){x=px-33+std::sin(b.age*1.4)*160;y=std::max(350.,py-180);}
			if(i==1)x=std::clamp(x,24.,double(room.recipe.get("width",3584))-128.);
			if(i>=2 && i<=3){
				if(b.hp[i]<=0){double angle=b.age*(i==2 ? 1 : -1)+i*3.14;x=b.x+std::cos(angle)*300-46;y=f-230+std::sin(angle)*110;}
				else y+=wave*4;
				int frame=std::min(poses-1,int(cycle*poses));
				String action=b.attack_age<0 ? "idle-28" : b.attack_age<1.98 ? "charge-31" : "attack-30";
				props(room,events,b.ids[i],d({{"vid",image_vid("sheet-custodian"+String(i==2 ? "left-" : "right-")+action+"-v3",256,384,frame)}}));
			}
			if(i>=4 && b.stage==4){y+=240;x+=(i==4 ? -1 : 1)*180;}
			boss_chase_pose(room,i,x,y); // DERELICT_DESIGN.md stage 7
			move_live(room,events,b.ids[i],x,y,66);
			if(i>=2 && i<=3){int damage=(b.pattern==1 && b.attack_age>=0 && b.attack_age<1.98) || boss_arm_debris(room,i) ? 0 : 44; // DERELICT_DESIGN.md stage 7
				if(int(room.live[b.ids[i]].get("damage",0))!=damage)props(room,events,b.ids[i],d({{"damage",damage}}));}
		}

	}
}

#include "fullrun_derelict_wall.inc"
#include "fullrun_derelict_trap_art.inc"
