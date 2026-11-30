// V8 trap sprites. Included inside DerelictRun. Collision, shot speeds and
// telegraph durations remain the encounter's; these functions only pose art.
void trap_pose(Room &room,Array &events,int64_t id,const String &key,int width,int height,int frame=0,bool flip=false) {
	auto found=room.live.find(id);if(found==room.live.end())return;
	String vid=image_vid(key,width,height,frame,flip);
	if(String(found->second.get("vid",""))!=vid)props(room,events,id,d({{"vid",vid}}));
	if(room.live.count(id+1) && bool(room.live[id+1].get("draw",false)))props(room,events,id+1,d({{"draw",false}}));
}
void trap_burst(Room &room,Array &events,int64_t source,const String &key,int frames,double duration,int size) {
	if(!room.live.count(source))return;
	Dictionary p=room.live[source].duplicate(true);
	double cx=(double(p.get("xmp",0))+double(p.get("wmp",0))/2)/MP;
	double cy=(double(p.get("ymp",0))+double(p.get("hmp",0))/2)/MP;
	p.merge(d({{"xmp",int64_t((cx-size/4.)*MP)},{"ymp",int64_t((cy-size/4.)*MP)},
		{"wmp",int64_t(size*MP/2)},{"hmp",int64_t(size*MP/2)},{"vid",image_vid(key,size,size)},
		{"ownertype",0},{"damage",0},{"blocktype",0},{"terraintype",0},{"invulnerable",true},{"draw",true}}),true);
	for(const char *field:{"hitpoints","maxhitpoints","move","soundprefix"})p.erase(field);
	int64_t id=room.next_id;room.next_id+=2;add_live(room,events,id,p);
	CombatFx fx;fx.id=id;fx.frames=frames;fx.duration=duration;fx.key=key;fx.width=fx.height=size;room.fx.push_back(fx);
}
void trap_art_step(Room &room,Array &events) {
	int idle=int(room.time*1000/158.4)%10;
	for(Trap &t:room.traps){
		if(t.kind=="wallturret"){
			trap_pose(room,events,t.warning,"trap-warning-lamp-v3",12,12);
			continue;
		}
		int phase=t.disabled ? 0 : std::max(0,t.phase);
		if(t.kind=="floor" || t.kind=="bossfloor"){
			String type=t.kind=="bossfloor" ? "deck" : "floor";
			trap_pose(room,events,t.mount,"sheet-trap"+type+(phase ? "-charge-10-v3" : "-idle-10-v3"),int(t.area.w*2),24,idle);
			trap_pose(room,events,t.warning,"sheet-trap"+type+"-warning-10-v3",int(t.area.w*2),56,idle);
			trap_pose(room,events,t.hazard,"sheet-trap"+type+"-active-8-v3",int(t.area.w*2),56,int(room.time/.066)%8);
		}else if(t.kind=="beam"){
			trap_pose(room,events,t.mount,phase ? "sheet-traplaser-charge-8-v3" : "sheet-traplaser-idle-8-v3",48,60,int(room.time/.066)%8);
			trap_pose(room,events,t.warning,"sheet-trapbeam-warning-8-v3",int(t.area.w*2),12,int(room.time/.1375)%8);
			trap_pose(room,events,t.hazard,"sheet-trapbeam-active-8-v3",int(t.area.w*2),12,int(room.time/.066)%8);
		}else if(t.kind=="turret"){
			String state=phase==2 ? "active" : phase==1 ? "charge" : "idle";
			trap_pose(room,events,t.mount,"sheet-trapgun-"+state+"-10-v3",72,72,int(room.time/.132)%10,phase && t.aim_x<t.area.x+18);
			trap_pose(room,events,t.warning,"trap-warning-lamp-v3",12,12);
		}else if(t.kind=="crusher"){
			trap_pose(room,events,t.mount,"sheet-trapcrusher-idle-10-v3",96,80,idle);
			trap_pose(room,events,t.hazard,"sheet-trapram-idle-10-v3",96,96,idle);
			trap_pose(room,events,t.warning,"sheet-trapram-warning-10-v3",96,12,idle);
			if(t.disabled)continue;
			if(phase!=2 && room.live.count(t.hazard) && double(room.live[t.hazard].get("ymp",0))/MP!=t.area.y)
				move_live(room,events,t.hazard,t.area.x,t.area.y,100);
			if(room.live.count(t.hazard)){
				if(!bool(room.live[t.hazard].get("draw",false)))props(room,events,t.hazard,d({{"draw",true}}));
				double top=t.area.y-4,head=double(room.live[t.hazard].get("ymp",0))/MP;
				double height=std::max(8.,head-top+12);
				Dictionary shaft=d({{"xmp",int64_t((t.area.x+t.area.w/2-8)*MP)},{"ymp",int64_t(top*MP)},
					{"wmp",int64_t(16*MP)},{"hmp",int64_t(height*MP)},{"vid",image_vid("trap-hydraulic-shaft-v3",32,int(height*2))}});
				if(room.live.count(t.mount+6) && (room.live[t.mount+6].get("hmp",0)!=shaft["hmp"] || room.live[t.mount+6].get("vid","")!=shaft["vid"]))
					props(room,events,t.mount+6,shaft);
			}
		}
	}
	if(room.live.count(71000))trap_pose(room,events,71000,"sheet-trapimpact-warning-10-v3",240,16,idle);
}

void trap_mine_pose(Room &room,Array &events,const Mine &mine) {
	String state=mine.trigger>=0 ? "trigger" : mine.age>1.1 ? "armed" : "idle";
	trap_pose(room,events,mine.id,"sheet-trapmine-"+state+"-9-v3",48,48,int(mine.age/.066)%9);
}
