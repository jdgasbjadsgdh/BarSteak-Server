// Derelict perimeter guns and density changes. Included inside DerelictRun.
// Stage 8 (DERELICT_DESIGN.md): the battery's fire comes down to the measured
// real ones as the guns multiply. Real turrets fire 0.25-0.35 shots/s at
// 76-170 lpx/s (homing to 231): EGY's boss guns 167.8, ETL's fastest boss fire
// 228.7. V7: 9 bullets a ~6 s cycle at 480 (seekers 2 at 400), ~22 shots/s
// from the approach's twelve. Now one 3-bullet burst (seekers one missile) a
// cycle at 230 (missiles 231, EGY's homing top speed): 0.5 shots/s a gun,
// still above every real battery.
static constexpr double WALL_NORMAL_SPEED=230.,WALL_SEEK_SPEED=231.;
static constexpr const char *wall_directions[4]={"right","down","left","up"};
double wrap_angle(double value) const {return std::atan2(std::sin(value),std::cos(value));}
bool overlaps_box(const Box &a,const Box &b,double gap=0) const {
	return a.x<b.x+b.w+gap && a.x+a.w+gap>b.x && a.y<b.y+b.h+gap && a.y+a.h+gap>b.y;
}
std::pair<double,double> wall_pivot(const Trap &t) const {
	double angle=t.direction*1.5707963267948966;
	return {t.area.x+24-std::cos(angle)*4,t.area.y+24-std::sin(angle)*4};
}
String wall_vid(const Trap &t,int frame,bool death=false) {
	return image_vid("sheet-wall"+String(t.seeking ? "seeker-" : "normal-")+String(wall_directions[t.direction])+
		(death ? "-death-13-v3" : "-move-10-v3"),96,96,frame);
}
void guide_shot(Room &room,Array &events,Shot &s,const Array &players,double dt) {
	if(!s.target || s.guidance<=0 || s.remaining<=0)return;
	Dictionary target;double best=1e30;
	for(int i=0;i<players.size();++i){Dictionary p=players[i];double x=(double(p.get("xmp",0))+double(p.get("wmp",15360))/2)/MP;
		double y=(double(p.get("ymp",0))+double(p.get("hmp",21504))/2)/MP;
		double distance=std::hypot(x-s.x,y-s.y);if(int64_t(p.get("objid",0))==s.target){target=p;break;}
		if(distance<best){best=distance;target=p;}}
	s.guidance-=dt;if(target.is_empty())return;
	double tx=(double(target.get("xmp",0))+double(target.get("wmp",15360))/2)/MP;
	double ty=(double(target.get("ymp",0))+double(target.get("hmp",21504))/2)/MP;
	double before=std::atan2(s.vy,s.vx),wanted=std::atan2(ty-s.y-4,tx-s.x-4);
	double angle=before+std::clamp(wrap_angle(wanted-before),-2.2*dt,2.2*dt),speed=std::hypot(s.vx,s.vy);
	s.vx=std::cos(angle)*speed;s.vy=std::sin(angle)*speed;
	if(room.time>=s.network_at){s.network_at=room.time+.05;
		props(room,events,s.id,d({{"move",d({{"vel",d({{"xvel",int64_t(std::round(s.vx*131.072))},{"yvel",int64_t(std::round(s.vy*131.072))}})}})}}));}
}
void triple_preboss(Room &room,Array &events) {
	size_t baseline=room.drones.size();
	for(size_t i=0;i<baseline;++i)for(int copy=0;copy<2;++copy){Drone original=room.drones[i],probe=original;
		double best=1e30,bx=0,by=0;bool found=false;
		int w=probe.species==4 ? 56 : 32,h=probe.species==4 ? 64 : probe.species==1 ? 48 : 32;
		for(int cell=0;cell<int(room.nav.size());++cell)if(room.nav[cell]){
			double x=(cell%room.nx)*32+16,y=(cell/room.nx)*32+16;
			if(x<probe.min_x || x>probe.max_x)continue;
			if(probe.species==1 || probe.species==4)y=floor_below(room,x,y+h/2)-h/2;
			if(!mob_clear(room,probe,x,y))continue;
			Box candidate{x-w/2.,y-h/2.,double(w),double(h)};bool clear=true;
			for(const Drone &other:room.drones){int ow=other.species==4 ? 56 : 32,oh=other.species==4 ? 64 : other.species==1 ? 48 : 32;
				if(overlaps_box(candidate,{other.x-ow/2.,other.y-oh/2.,double(ow),double(oh)},8)){clear=false;break;}}
			if(!clear)continue;
			double score=std::hypot(x-original.x+(copy ? 64 : -64),y-original.y);
			if(score<best){best=score;bx=x;by=y;found=true;}}
		if(!found || !spawn_mob(room,events,probe.species,bx,by,probe.min_x,probe.max_x,true)){
			error="Derelict pre-boss density cannot fit its complete threefold roster";return;}}
}
bool wall_mount_clear(const Room &room,const Box &area,int dir) const {
	double nx=std::cos(dir*1.5707963267948966),ny=std::sin(dir*1.5707963267948966),cx=area.x+24,cy=area.y+24;
	for(double across:{-20.,0.,20.}){
		if(!solid_at(room,cx-nx*22-ny*across,cy-ny*22+nx*across))return false;
		for(double along:{-16.,0.,20.,36.})if(solid_at(room,cx+nx*along-ny*across,cy+ny*along+nx*across))return false;}
	for(const Trap &t:room.traps)if(t.kind=="wallturret" && overlaps_box(area,t.area,16))return false;
	Dictionary entries=room.recipe["entries"];Array names=entries.keys();
	for(int i=0;i<names.size();++i){Array at=entries[names[i]];
		if(at.size()>=2 && overlaps_box(area,{double(at[0])/MP,double(at[1])/MP,30,42},48))return false;}
	for(const auto &row:room.live){const Dictionary &p=row.second;
		bool boss_part=row.first>=70000 && row.first<=70010;
		if(!boss_part && !(int(p.get("ownertype",0))==2 && int(p.get("hitpoints",0))>0))continue;
		Box b{double(p.get("xmp",0))/MP,double(p.get("ymp",0))/MP,double(p.get("wmp",0))/MP,double(p.get("hmp",0))/MP};
		if(overlaps_box(area,b,4))return false;}
	return true;
}
bool wall_site(const Room &room,int dir,double wanted,double width,Box &area) const {
	for(int shift=0;shift<=384;shift+=16)for(int sign:{1,-1}){
		double point=wanted+shift*sign;
		if(dir==0 || dir==2){if(point<360 || point>floor_level()-128)continue;
			Box b{dir==0 ? 20. : width-68,point-24,48,48};
			if(wall_mount_clear(room,b,dir)){area=b;return true;}continue;}
		if(point<304 || point>width-304)continue;
		if(dir==1){for(double y=24;y<floor_level()-96;y+=2){
			if(!solid_at(room,point,y-1) || solid_at(room,point,y))continue;
			Box b{point-24,y-4,48,48};if(wall_mount_clear(room,b,dir)){area=b;return true;}}}
		else for(double y=floor_level();y>=96;y-=2){
			if(!solid_at(room,point,y) || solid_at(room,point,y-1))continue;
			Box b{point-24,y-44,48,48};if(wall_mount_clear(room,b,dir)){area=b;return true;}}
	}
	return false;
}
void seed_wall_turrets(Room &room,const String &role,double width) {
	int horizontal=role=="boss" ? 6 : 4,total=horizontal*2+4;
	Rng rng{role_seed(seed,role)^UINT64_C(0xd3e1c77)};Array events,specs;
	for(int i=0;i<total;++i){int dir;double desired;
		if(i<horizontal*2){dir=i<horizontal ? 1 : 3;desired=256+(width-512)*(i%horizontal+1)/(horizontal+1);}
		else{dir=i<horizontal*2+2 ? 0 : 2;desired=floor_level()-(i%2 ? 160 : 320);}
		Box site;if(!wall_site(room,dir,desired,width,site)){error="Derelict cannot attach all fixed perimeter turrets";return;}
		Trap t;t.kind="wallturret";t.area=site;t.direction=dir;t.seeking=rng.pick(2)!=0;t.angle=dir*1.5707963267948966;
		t.mount=90000+i*8;t.warning=t.mount+2;t.hazard=t.mount+4;t.gun=t.seeking ? 0 : t.mount+6;t.slot=i;t.hp=1440; /* 60 %: stage 11 */
		Dictionary p=shape(site,SOLID);p.merge(d({{"vid",wall_vid(t,0)},{"ownertype",2},{"hitpoints",t.hp},{"maxhitpoints",t.hp},
			{"armor",25},{"invulnerable",false},{"terraintype",1},{"blocktype",1},{"soundprefix","dumb.inorg"},{"z",13}}),true);
		add_live(room,events,t.mount,p,true);
		Box lamp{site.x+21,site.y+21,6,6};Dictionary indicator=shape(lamp,WARNING);indicator["draw"]=false;indicator["z"]=6;
		add_live(room,events,t.warning,indicator,true);
		Dictionary unused=shape({site.x,site.y,1,1},0);unused["draw"]=false;add_live(room,events,t.hazard,unused,true);
		if(t.gun){auto pivot=wall_pivot(t);int frame=(int(std::round(t.angle/6.283185307179586*72))+72)%72;
			Dictionary gun=shape({pivot.first-48,pivot.second-48,96,96},SOLID);
			gun.merge(d({{"vid",image_vid("sheet-wallgun-move-72-v3",192,192,frame)},{"ownertype",0},{"z",12}}),true);
			add_live(room,events,t.gun,gun,true);}
		room.traps.push_back(t);
		Dictionary spec=d({{"kind","wallturret"},{"mount",t.mount},{"gun",t.gun},{"warning",t.warning},{"hazard",t.hazard},
			{"box",values(site)},{"direction",dir},{"seeking",t.seeking},{"bullet_speed",t.seeking ? WALL_SEEK_SPEED : WALL_NORMAL_SPEED},{"warning_seconds",1.1}});
		specs.push_back(spec);Array traps=room.recipe["traps"];traps.push_back(spec);
	}
	Dictionary meta=room.recipe["metadata"];meta["wall_turrets"]=specs;meta["fixed_wall_turret_count"]=total;
	Dictionary entries=room.recipe["entries"];const Trap &first=room.traps[room.traps.size()-total+horizontal];auto p=wall_pivot(first);
	int best_cell=-1;double score=1e30;
	for(int cell=0;cell<int(room.nav.size());++cell)if(room.nav[cell]){
		double x=(cell%room.nx)*32+16,y=(cell/room.nx)*32+16;
		Box player{x-16,y-22,32,44};bool clear=true;
		for(double dx:{-16.,16.})for(double dy:{-22.,22.})if(solid_at(room,x+dx,y+dy))clear=false;
		for(const auto &live:room.live){const Dictionary &v=live.second;
			if(int(v.get("terraintype",0))!=1 || int(v.get("ownertype",0))!=2)continue;
			if(overlaps_box(player,{double(v.get("xmp",0))/MP,double(v.get("ymp",0))/MP,double(v.get("wmp",0))/MP,double(v.get("hmp",0))/MP},8))clear=false;}
		if(!clear)continue;double distance=std::hypot(x-p.first-128,y-p.second+64);
		if(distance<score){score=distance;best_cell=cell;}}
	if(best_cell>=0)entries["turrets"]=a({int64_t(((best_cell%room.nx)*32+1)*MP),int64_t(((best_cell/room.nx)*32-5)*MP)});
}
void wall_death_fx(Room &room,Array &events,const Trap &t) {
	if(!room.live.count(t.mount))return;int64_t id=room.next_id;room.next_id+=2;
	Dictionary p=room.live[t.mount].duplicate(true);p["ownertype"]=0;p["damage"]=0;p["terraintype"]=0;p["blocktype"]=0;p["invulnerable"]=true;
	p.erase("hitpoints");p.erase("maxhitpoints");p.erase("soundprefix");p["vid"]=wall_vid(t,0,true);
	add_live(room,events,id,p);String key="sheet-wall"+String(t.seeking ? "seeker-" : "normal-")+String(wall_directions[t.direction])+"-death-13-v3";
	room.fx.push_back({id,0,13,-1,0,.462,key,96,96});
}
void wall_turret_step(Room &room,Array &events,Trap &t,const Array &players,double dt) {
	if(boss_gun_step(room,events,t,players,dt))return; // the bridge's battery: DERELICT_DESIGN.md stage 7
	if(room.boss.cx && (!room.boss.active || room.boss.dead))return;
	auto pivot=wall_pivot(t);double axis=t.direction*1.5707963267948966,best=900;Dictionary target;
	for(int i=0;i<players.size();++i){Dictionary p=players[i];double x=(double(p.get("xmp",0))+double(p.get("wmp",15360))/2)/MP;
		double y=(double(p.get("ymp",0))+double(p.get("hmp",21504))/2)/MP;
		double angle=std::atan2(y-pivot.second,x-pivot.first),distance=std::hypot(x-pivot.first,y-pivot.second);
		if(distance<best && std::fabs(wrap_angle(angle-axis))<1.4 && sight(room,pivot.first+std::cos(axis)*28,pivot.second+std::sin(axis)*28,x,y)){
			target=p;best=distance;}}
	if(target.is_empty()){t.clock=0;if(t.phase!=0){show(room,events,t.warning,false);t.phase=0;}return;}
	double px=(double(target.get("xmp",0))+double(target.get("wmp",15360))/2)/MP;
	double py=(double(target.get("ymp",0))+double(target.get("hmp",21504))/2)/MP;
	if(t.phase<=0){double wanted=axis+std::clamp(wrap_angle(std::atan2(py-pivot.second,px-pivot.first)-axis),-1.25,1.25);
		t.angle+=std::clamp(wrap_angle(wanted-t.angle),-2.4*dt,2.4*dt);}
	t.clock+=dt;double local=t.clock-1.2-t.slot*.17,cycle=local<0 ? -1 : std::fmod(local,WALL_CYCLE+(t.slot%3)*.15); // 3.0 s (was 5.8): stage 10
	int phase=cycle<0 || cycle>2.15 ? 0 : cycle<1.1 ? 1 : 2;
	if(phase==1 && t.phase!=1){t.aim_x=px;t.aim_y=py;t.fired=0;}
	if(phase!=t.phase){show(room,events,t.warning,phase==1);t.phase=phase;}
	int pose=phase==1 ? std::min(9,int(cycle/1.1*10)) : int(room.time/1.32*10)%10;
	String body=wall_vid(t,pose);if(String(room.live[t.mount].get("vid",""))!=body)props(room,events,t.mount,d({{"vid",body}}));
	if(t.gun){int frame=(int(std::round(t.angle/6.283185307179586*72))+72)%72;
		String gun=image_vid("sheet-wallgun-move-72-v3",192,192,frame);
		if(String(room.live[t.gun].get("vid",""))!=gun)props(room,events,t.gun,d({{"vid",gun}}));}
	if(phase!=2)return;
	int count=1; // one burst a cycle (was 2 seekers / 3 bursts): DERELICT_DESIGN.md stage 8
	while(t.fired<count){double angle=t.seeking ? axis : t.angle,length=t.seeking ? 26 : 40;
		double x=pivot.first+std::cos(angle)*length,y=pivot.second+std::sin(angle)*length;
		if(sight(room,x,y,t.aim_x,t.aim_y)){
			if(t.seeking)bolt(room,events,x,y,angle,WALL_SEEK_SPEED,42,5.5,int64_t(target.get("objid",1)));
			else for(int j=-1;j<=1;++j)bolt(room,events,x,y,angle+j*.045,WALL_NORMAL_SPEED,38,4.);
		}++t.fired;}
}
