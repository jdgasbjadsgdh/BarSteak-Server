// Original Derelict prototype. Authored sockets, seeded composition and
// collision live on the server; development-baked surface art follows each
// piece, including its procedural mirroring. No Python at runtime.
#include "fullrun_kernel.h"
#include <mutex>
#include "fullrun_step60.h"

#include <godot_cpp/classes/file_access.hpp>
#include <godot_cpp/classes/os.hpp> // BARSTEAK_DERELICT_TRAP_ART: DERELICT_DESIGN.md section 6
#include <godot_cpp/classes/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <queue>
#include <string>
#include <vector>

using namespace godot;

namespace fullrun {
namespace {

Dictionary d(std::initializer_list<std::pair<const char *, Variant>> fields) {
	Dictionary out;
	for (const auto &field : fields) out[field.first] = field.second;
	return out;
}
Array a(std::initializer_list<Variant> fields) {
	Array out;
	for (const auto &field : fields) out.push_back(field);
	return out;
}
std::string str(const String &value) { return value.utf8().get_data(); }
String gs(const std::string &value) { return String::utf8(value.c_str()); }
struct Rng {
	uint64_t state;
	uint64_t next() {
		uint64_t z = (state += UINT64_C(0x9e3779b97f4a7c15));
		z = (z ^ (z >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
		z = (z ^ (z >> 27)) * UINT64_C(0x94d049bb133111eb);
		return z ^ (z >> 31);
	}
	int pick(int count) { return int(next() % uint64_t(count)); }
};
uint64_t role_seed(int64_t seed, const String &role) {
	uint64_t hash = UINT64_C(14695981039346656037);
	for (unsigned char c : str(role)) hash = (hash ^ c) * UINT64_C(1099511628211);
	return uint64_t(seed) ^ hash;
}
constexpr double MP = 512.;
constexpr uint32_t SOLID = 0xff69727c, LEDGE = 0xffa2abb4, BACK = 0xff171d24;
constexpr uint32_t IDLE = 0xff586571, WARNING = 0xccffcb62, ACTIVE = 0xffef655a;
struct Box { double x = 0, y = 0, w = 0, h = 0; };
Box box(const Array &v) { return {v[0], v[1], v[2], v[3]}; }
Array values(const Box &b) { return a({b.x, b.y, b.w, b.h}); }

// Two native triangles form a rectangle. Only its first object carries
// collision/damage; its second is visual. Both use the same moving origin.
Dictionary shape(const Box &b, uint32_t color, bool second = false) {
	int w = int(std::round(b.w * 2)), h = int(std::round(b.h * 2));
	String vid = "barsteak.tri:" + String::num_uint64(color) + ":1:";
	vid += second ? String("0:0:") + String::num_int64(w) + ":" + String::num_int64(h) + ":0:" + String::num_int64(h)
		: String("0:0:") + String::num_int64(w) + ":0:" + String::num_int64(w) + ":" + String::num_int64(h);
	return d({{"xmp", int64_t(std::round(b.x * MP))}, {"ymp", int64_t(std::round(b.y * MP))},
		{"wmp", int64_t(std::round(b.w * MP))}, {"hmp", int64_t(std::round(b.h * MP))},
		{"vid", vid}, {"draw", true}, {"decorate", false}, {"boundsworld", false},
		{"invulnerable", true}, {"removetype", 0}, {"z", 35}});
}
void rect(Array &objects, int64_t id, const Box &b, uint32_t color, const Dictionary &extra = Dictionary()) {
	Dictionary first = shape(b, color), second = shape(b, color, true);
	first.merge(extra, true);
	for (const char *key : {"draw", "move", "lifetime", "z"}) if (extra.has(key)) second[key] = extra[key];
	objects.push_back(a({id, first}));
	objects.push_back(a({id + 1, second}));
}

struct Trap {
	std::string kind;
	Box area;
	int64_t mount = 0, warning = 0, hazard = 0;
	int slot = 0, phase = -1, fired = 0, hp = 1600, target_cursor = 0;
	bool disabled = false;
	double aim_x = 0, aim_y = 0;
	double clock=0;
	bool seeking=false;
	int direction=0;
	int64_t gun=0;
	double angle=0;
};
struct Shot {
	int64_t id;
	double x, y, vx, vy, remaining;
	int reason = 6;
	int64_t target=0;
	double guidance=0, network_at=0;
};
struct Drone {
	int64_t id=0,target=0; int hp=480,maxhp=480,species=0,frame=-1;
	double x=0,y=0,home_x=0,home_y=0,min_x=0,max_x=0;
	double timer=0,cooldown=1.,repath=0,aim_x=0,aim_y=0,way_x=0,way_y=0,clip_at=0;
	double vy=0,heal_at=0;bool dead=false; String state="patrol",action="move";
};
struct Collider { Box b; int type=0; };
struct CombatFx { int64_t id;int species,frames,last=-1;double age=0,duration;String key;int width=0,height=0; };
struct Mine { int64_t id;double x,y,age=0,trigger=-1;int hp=108;bool dead=false; }; // 60 %: stage 11
struct Custodian {
	bool active=false,dead=false,scaled=false;int stage=0,pattern=0,sequence=0,volley=0;
	double cx=0,x=0,age=0,attack_at=0,attack_age=-1,shot_at=0,aim_x=0,aim_y=0,death_age=0,pose_at=0,rig_at=0;
	int hp[4]={52800,26400,10800,10800},maxhp[4]={52800,26400,10800,10800}; // 60 % of stage 7's 88k/44k/18k/18k (was 150k/90k/45k/45k): DERELICT_DESIGN.md stage 11
	int64_t ids[6]={70000,70002,70004,70006,70008,70010};
	std::vector<std::pair<int64_t,Box>> platforms;
};
struct Room {
	Dictionary recipe;
	std::map<int64_t, Dictionary> live;
	std::vector<Trap> traps;
	std::vector<Shot> shots;
	std::vector<Drone> drones;
	std::vector<Collider> terrain;
	std::vector<uint8_t> nav;
	std::vector<std::vector<int>> buckets;
	int nx=0,ny=0;
	std::vector<CombatFx> fx;
	std::vector<Mine> mines;
	Custodian boss;
	double art_tick=0;
	double time = 0;
	int64_t next_id = 100000;
};

class DerelictRun : public Run {
	int64_t seed;
	Dictionary catalog;
	Dictionary surface_pieces;
	Array rooms, modules, branch_ends, roles;
	std::map<std::string, Room> built;
	String error;
	bool textured = false;
	bool scene_textured = false;
	String catalog_path = "res://data/world/derelict_run/pieces.json";
	double floor_level() const { return double(catalog.get("floor_level",576)); }
	double room_height() const { return double(catalog.get("height",704)); }
	bool solid_at(const Room &room,double x,double y) const {
		auto inside=[&](const Collider &c) {
			const Box &b=c.b;
			if (x<b.x || y<b.y || x>=b.x+b.w || y>=b.y+b.h) return false;
			double u=(x-b.x)/b.w,v=(y-b.y)/b.h;
			if (!c.type || (c.type==1 && u+v>=1) || (c.type==2 && v>=u) ||
				(c.type==3 && u+v<=1) || (c.type==4 && v<=u)) return true;
			return false;
		};
		if(!room.buckets.empty()){
			int gx=int(std::floor(x/32)),gy=int(std::floor(y/32));if(gx<0 || gy<0 || gx>=room.nx || gy>=room.ny)return true;
			for(int i:room.buckets[gy*room.nx+gx])if(inside(room.terrain[i]))return true;
		}else for(const Collider &c:room.terrain)if(inside(c))return true;
		return false;
	}
	bool sight(const Room &room,double x,double y,double tx,double ty) const {
		int steps=std::max(1,int(std::ceil(std::hypot(tx-x,ty-y)/8.)));
		for (int i=0;i<=steps;++i) if (solid_at(room,x+(tx-x)*i/steps,y+(ty-y)*i/steps)) return false;
		return true;
	}
	bool body_clear(const Room &room,double x,double y) const {
		for (double dx:{-14.,0.,14.}) for (double dy:{-14.,0.,14.}) if (solid_at(room,x+dx,y+dy)) return false;
		return true;
	}
	void build_navigation(Room &room,double width,double height) {
		for (auto &row:room.live) {
			const Dictionary &p=row.second;
			if (int(p.get("terraintype",0))!=1) continue;
			room.terrain.push_back({{double(p.get("xmp",0))/MP,double(p.get("ymp",0))/MP,
				double(p.get("wmp",0))/MP,double(p.get("hmp",0))/MP},int(p.get("shapetype",0))});
		}
		room.nx=int(std::ceil(width/32.));room.ny=int(std::ceil(height/32.));
		room.buckets.resize(room.nx*room.ny);
		for(int i=0;i<int(room.terrain.size());++i){const Box &b=room.terrain[i].b;
			for(int y=std::max(0,int(b.y/32));y<std::min(room.ny,int(std::ceil((b.y+b.h)/32)));++y)
				for(int x=std::max(0,int(b.x/32));x<std::min(room.nx,int(std::ceil((b.x+b.w)/32)));++x)room.buckets[y*room.nx+x].push_back(i);}
		room.nav.resize(room.nx*room.ny);
		for (int y=0;y<room.ny;++y) for (int x=0;x<room.nx;++x)
			room.nav[y*room.nx+x]=body_clear(room,x*32+16,y*32+16);
	}
	int nearest_cell(const Room &room,double x,double y,double left,double right) const {
		int best=-1;double score=1e30;
		for (int i=0;i<int(room.nav.size());++i) if (room.nav[i]) {
			double cx=(i%room.nx)*32+16,cy=(i/room.nx)*32+16;
			if (cx<left || cx>right) continue;
			double distance=(cx-x)*(cx-x)+(cy-y)*(cy-y);
			if (distance<score) {score=distance;best=i;}
		}
		return best;
	}
	void navigate(Room &room,Drone &bot,double tx,double ty) {
		bot.way_x=bot.x;bot.way_y=bot.y;
		int start=nearest_cell(room,bot.x,bot.y,bot.min_x,bot.max_x);
		int goal=nearest_cell(room,tx,ty,bot.min_x,bot.max_x);
		if (start<0 || goal<0) return;
		bool direct=true;int samples=std::max(1,int(std::ceil(std::hypot(tx-bot.x,ty-bot.y)/8.)));
		for (int i=0;i<=samples;++i) if (!body_clear(room,bot.x+(tx-bot.x)*i/samples,bot.y+(ty-bot.y)*i/samples)) {direct=false;break;}
		if (direct) {bot.way_x=tx;bot.way_y=ty;return;}
		std::vector<int> parent(room.nav.size(),-1);std::queue<int> open;
		parent[start]=start;open.push(start);
		while (!open.empty() && parent[goal]<0) {
			int at=open.front();open.pop();int x=at%room.nx,y=at/room.nx;
			for (auto delta:{std::pair<int,int>{-1,0},{1,0},{0,-1},{0,1}}) {
				int px=x+delta.first,py=y+delta.second;
				if (px<0 || px>=room.nx || py<0 || py>=room.ny || px*32+16<bot.min_x || px*32+16>bot.max_x) continue;
				int next=py*room.nx+px;
				if (!room.nav[next] || parent[next]>=0) continue;
				parent[next]=at;open.push(next);
			}
		}
		if (parent[goal]<0) return;
		int next=goal;
		while (next!=start && parent[next]!=start) next=parent[next];
		bot.way_x=(next%room.nx)*32+16;bot.way_y=(next/room.nx)*32+16;
	}

#include "fullrun_derelict_combat.inc"
#include "fullrun_derelict_gates.inc" // Custodian stage gates: DERELICT_DESIGN.md stage 2
#include "fullrun_derelict_mid.inc" // the Lockdown Foreman midboss: DERELICT_DESIGN.md stage 3
#include "fullrun_derelict_route.inc" // route robot ramp: DERELICT_DESIGN.md stage 4
#include "fullrun_derelict_boss.inc" // DERELICT_DESIGN.md stage 7
#include "fullrun_derelict_doors.inc" // locked doors look closed: DERELICT_DESIGN.md door locks
#include "fullrun_derelict_decor.inc" // rear-wall props: DERELICT_DESIGN.md wall decor

	Dictionary room_spec(const String &role) const {
		for (int i = 0; i < rooms.size(); ++i) {
			Dictionary room = rooms[i];
			if (room.get("role", "") == role) return room;
		}
		return Dictionary();
	}
	void geometry(Room &room, int64_t &id, const Box &b, bool ledge = false) {
		if (b.w <= 0 || b.h <= 0) return;
		Array objects = ((Dictionary)room.recipe["world"])["objects"];
		rect(objects, id, b, textured ? 0 : ledge ? LEDGE : SOLID, d({{"terraintype", ledge ? 2 : 1}, {"boundsworld", true}}));
		id += 2;
	}
	void surface(Room &room, int64_t &id, const String &name, double x, double width, bool mirrored = false) {
		if (!textured) return;
		Dictionary p = shape({x, 0, width, room_height()}, SOLID);
		p["vid"] = "barsteak.derelict:" + name + "-v2:" + String::num_int64(int64_t(width * 2)) + ":"+String::num_int64(int64_t(room_height()*2))+":" + (mirrored ? "1" : "0");
		p["z"] = 34;
		Array objects = ((Dictionary)room.recipe["world"])["objects"];
		objects.push_back(a({id++, p}));
	}
	void hover_platform(Room &room, int64_t &id, const Box &b, int period) {
		Dictionary p = shape(b, SOLID);
		p["vid"] = "barsteak.derelict:hover-" + String::num_int64(int64_t(b.w)) + "-v2:" + String::num_int64(int64_t(b.w*2)) + ":40:0";
		p["terraintype"] = 2;
		p["z"] = 33;
		// The native client and Godot already evaluate this motion law. Art,
		// one-way collider and a standing player move together; no per-frame
		// position packets or decorative-only bobbing are needed.
		p["move"] = d({{"sin", d({{"xmp", int64_t(b.x*MP)}, {"ymp", int64_t(b.y*MP)},
			{"amp", int64_t(3*MP)}, {"period", period}, {"pos", 0}, {"vel", 0}})}});
		Array objects = ((Dictionary)room.recipe["world"])["objects"];
		Array dynamic = room.recipe["dynamic_ids"], hovers = room.recipe["hover_platform_ids"];
		dynamic.push_back(id); hovers.push_back(id);
		objects.push_back(a({id++, p}));
	}
	void fixed_platform(Room &room, int64_t &id, const Box &b) {
		Dictionary p=shape(b,SOLID);
		p["vid"]="barsteak.derelict:fixed-"+String::num_int64(int64_t(b.w))+"-v3:"+String::num_int64(int64_t(b.w*2))+":48:0";
		p["terraintype"]=2;p["z"]=33;
		Array objects=((Dictionary)room.recipe["world"])["objects"], fixed=room.recipe["fixed_platform_ids"];
		fixed.push_back(id);objects.push_back(a({id++,p}));
	}
	void scene_art(Room &room,int64_t &id,const String &role,const String &part,double x,double width,bool mirrored=false) {
		if (!scene_textured) return;
		Dictionary p=shape({x,0,width,room_height()},SOLID);
		String art_role=scene_art_role(role=="mid" ? String("approach") : role,part); // mid wears the approach's art (stage 3); borrowed module art (stage 8)
		p["vid"]="barsteak.derelict:scene-"+art_role+"-"+part+"-v3:"+String::num_int64(int64_t(width*2))+":"+String::num_int64(int64_t(room_height()*2))+":"+(mirrored ? "1" : "0");
		p["z"]=650;
		Array objects=((Dictionary)room.recipe["world"])["objects"];objects.push_back(a({id++,p}));
	}
	void triangle(Room &room, int64_t &id, Array points, double offset, double width, bool mirrored) {
		points=points.duplicate(true); // placement must never change the reusable source piece
		double left=1e30, top=1e30, right=-1e30, bottom=-1e30;
		for (int n=0;n<3;++n) {
			Array point=points[n]; double x=point[0],y=point[1];
			if (mirrored) x=width-x;
			point=a({x+offset,y}); points[n]=point;
			left=std::min(left,x+offset);right=std::max(right,x+offset);top=std::min(top,y);bottom=std::max(bottom,y);
		}
		if (left==right || top==bottom) return;
		bool corners[4]={false,false,false,false};
		String vid="barsteak.tri:"+String::num_uint64(textured ? 0 : SOLID)+":1";
		for (int n=0;n<3;++n) {
			Array point=points[n]; double x=point[0],y=point[1];
			int corner=(y==top ? 0 : 2)+(x==left ? 0 : 1); corners[corner]=true;
			vid+=":"+String::num_int64(int64_t(std::round((x-left)*2)))+":"+String::num_int64(int64_t(std::round((y-top)*2)));
		}
		int type=!corners[0] ? 1 : !corners[1] ? 2 : !corners[3] ? 3 : 4;
		Dictionary props=shape({left,top,right-left,bottom-top},SOLID);
		props.merge(d({{"vid",vid},{"terraintype",1},{"shapetype",type},{"boundsworld",true}}),true);
		Array objects=((Dictionary)room.recipe["world"])["objects"]; objects.push_back(a({id++,props}));
	}
	void door(Room &room, int64_t id, const String &destination, const String &entry, double x, bool external = false) {
		Array objects = ((Dictionary)room.recipe["world"])["objects"];
		Dictionary links = room.recipe["links"];
		double floor=floor_level();
		double frame[4]={x, floor-88, 32, 88};
		Dictionary p = shape({frame[0], frame[1], frame[2], frame[3]}, 0xff73c7bf);
		bool right=id!=2;
		if (scene_textured) {
			String role=room.recipe["role"];
			String kind=(role=="entry" || role=="cargo" || role=="hull") ? "airlock" : "bulkhead";
			// The recorded EUB next/prev doors use 60x100 logical units;
			// the original Hulk doorway art is about 200 native pixels tall.
			frame[0]=id==2 ? 22. : x-2.; frame[1]=floor-100; frame[2]=60; frame[3]=100;
			p=shape({frame[0], frame[1], frame[2], frame[3]},SOLID);
			p["vid"]="barsteak.derelict:door-"+kind+"-v3:120:200:"+(right ? "1" : "0");
			p["z"]=30;
		}
		p["interactdescription"] = d({{"type", 1}, {"gatename", external ? String("Eschaton") : destination}});
		objects.push_back(a({id, p}));
		// The boundary trigger, separate from its visible frame: the frame's
		// outer half at full height, as every recorded walk-in door's
		// (MEASURED, 2026-11-21 retail captures: UB's 60x100 doors trigger on
		// their outer 30; research/docs/DOOR_PROMPTS_2026-11-21.md). INFERRED
		// for this original door. Arrivals stand clear of it, so returning
		// never immediately travels back.
		double half=frame[2]/2.;
		Dictionary trigger = d({{"xmp", int64_t((right ? frame[0]+half : frame[0]) * MP)}, {"ymp", int64_t(frame[1] * MP)},
			{"wmp", int64_t(half * MP)}, {"hmp", int64_t(frame[3] * MP)}, {"draw", false}, {"boundsworld", false}});
		objects.push_back(a({id + 10, trigger}));
		links[String::num_int64(id)] = d({{"destination", destination}, {"entry", entry},
			{"trigger", "boundary"}, {"trigger_id", id + 10}, {"external", external}});
	}
	void trap(Room &room, int64_t &id, const Dictionary &spec, double offset, double width, bool mirrored, int slot) {
		Trap t;
		t.kind = str(spec["kind"]);
		t.area = box(spec["box"]);
		if (mirrored) t.area.x = width - t.area.x - t.area.w;
		t.area.x += offset;
		t.slot = slot % 3;
		t.mount = id; t.warning = id + 2; t.hazard = id + 4;
		Array objects = ((Dictionary)room.recipe["world"])["objects"];
		Array dynamic = room.recipe["dynamic_ids"];
		Box mount = t.kind == "turret" ? t.area : Box{t.area.x, t.area.y + t.area.h, t.area.w, 6};
		Dictionary props;
		if (t.kind == "turret") props = d({{"ownertype", 2}, {"hitpoints", t.hp}, {"maxhitpoints", t.hp},
			{"armor", 20}, {"invulnerable", false}, {"removetype", 1}});
		rect(objects, id, mount, IDLE, props);
		rect(objects, id + 2, t.area, WARNING, d({{"draw", false}, {"z", 15}}));
		Box hazard = t.area;
		if (t.kind == "crusher") hazard.h = 48;
		if (t.kind == "sweep") hazard.w = std::min(64., hazard.w);
		rect(objects, id + 4, hazard, ACTIVE, d({{"draw", false}, {"ownertype", 2}, {"damage", 0}, {"z", 15}}));
		for (int n = 0; n < 6; ++n) dynamic.push_back(id + n);
		Array traps = room.recipe["traps"];
		traps.push_back(d({{"kind", spec["kind"]}, {"box", values(t.area)}, {"slot", t.slot},
			{"mount", t.mount}, {"warning", t.warning}, {"hazard", t.hazard},
			{"warning_seconds", 1.2}, {"active_seconds", .9}, {"recovery_seconds", 1.3}}));
		room.traps.push_back(t);
		id += 6;
	}
	bool sockets_match(const Dictionary &mod) const {
		Array transitions = mod.get("transitions", Array());
		bool left = false, right = false;
		for (int n = 0; n < transitions.size(); ++n) {
			Dictionary port = transitions[n]; Array at = port.get("at", Array());
			if (at.size() != 2 || int(port.get("size", 0)) != 160 || double(at[1]) != floor_level()) continue;
			left |= port.get("side", "") == "left" && double(at[0]) == 0.;
			right |= port.get("side", "") == "right" && double(at[0]) == double(mod["width"]);
		}
		return left && right;
	}
	void branch(Room &room, int64_t &id, const Dictionary &parent, double offset, bool mirrored, int slot, Rng &rng) {
		Dictionary socket = parent["child_slot"];
		Box sleeve = box(socket["box"]);
		Array compatible;
		for (int n = 0; n < branch_ends.size(); ++n) {
			Dictionary child = branch_ends[n]; Array transitions = child["transitions"];
			if (transitions.size() != 1 || double(child["width"]) != sleeve.w || double(child["height"]) != sleeve.h) continue;
			Dictionary port = transitions[0];
			Array at = port.get("at", Array());
			if (port["side"] == socket["side"] && port["size"] == socket["size"] && at.size() == 2 &&
					double(at[0]) + sleeve.x == 320. && double(at[1]) + sleeve.y == 320.) compatible.push_back(child);
		}
		if (compatible.is_empty()) { error = "No compatible Derelict branch end"; return; }
		Dictionary child = compatible[rng.pick(compatible.size())];
		double width = parent["width"];
		for (const char *key : {"solids", "ledges"}) {
			Array boxes = child[key];
			for (int n = 0; n < boxes.size(); ++n) {
				Box r = box(boxes[n]); r.x += sleeve.x; r.y += sleeve.y;
				if (mirrored) r.x = width - r.x - r.w;
				r.x += offset;
				geometry(room, id, r, std::string(key) == "ledges");
			}
		}
		Array traps = child["traps"];
		for (int n = 0; n < traps.size(); ++n) {
			Dictionary spec = ((Dictionary)traps[n]).duplicate(true);
			Box r = box(spec["box"]); r.x += sleeve.x; r.y += sleeve.y; spec["box"] = values(r);
			trap(room, id, spec, offset, width, mirrored, slot + 1);
		}
		Array branches = room.recipe["branches"];
		branches.push_back(d({{"id", child["id"]}, {"type", "branch_end"}, {"parent", slot}, {"mirrored", mirrored},
			{"bounds", values({offset + (mirrored ? width - sleeve.x - sleeve.w : sleeve.x), sleeve.y, sleeve.w, sleeve.h})},
			{"socket", d({{"side", "down"}, {"size", 128}, {"at", a({offset + 320, 320})}})}}));
	}
	Room *get(const String &role) {
		if (!error.is_empty()) return nullptr;
		auto old = built.find(str(role));
		if (old != built.end()) return &old->second;
		Dictionary spec = room_spec(role);
		if (spec.is_empty() || !error.is_empty()) return nullptr;
		Room &room = built[str(role)];
		Rng rng{role_seed(seed, role)};
		double height=room_height(), floor=floor_level();
		Array count = spec["count"], families = spec["families"];
		int length = int(count[0]) + rng.pick(int(count[1]) - int(count[0]) + 1);
		room.recipe = d({{"role", role}, {"source_seed", seed}, {"spawn", a({int64_t(112 * MP), int64_t((floor-42) * MP)})},
			{"links", Dictionary()}, {"entries", Dictionary()}, {"switches", Dictionary()},
			{"dynamic_ids", Array()}, {"hover_platform_ids", Array()}, {"fixed_platform_ids",Array()}, {"enemy_ids",Array()}, {"traps", Array()}, {"pieces", Array()}, {"branches", Array()},
			{"caps", catalog.get("caps", Array())},
			{"world", d({{"map", "derelict_run"}, {"spawn", 1}, {"graybox", true}, {"objects", Array()},
				{"props", d({{"seed", int64_t(role_seed(seed, role) & 0x7fffffff)}, {"zone", "derelict"}, {"safe", false}})},
				{"decoration", Dictionary()}})},
			{"metadata", d({{"spawn_marker_id", 1}, {"spawn_footprint_mp", a({15360, 21504})},
				{"dynamic_id_start", 100000}, {"graybox", true}, {"boss_pending", false},
				{"title", spec["title"]}, {"deck", spec["deck"]}, {"purpose", spec["purpose"]},
				{"generation", d({{"mode", "derelict-authored-pacing-v2"}, {"seed", seed}})}})}});
		Array objects = ((Dictionary)room.recipe["world"])["objects"];
		objects.push_back(a({1, d({{"xmp", int64_t(112 * MP)}, {"ymp", int64_t((floor-42) * MP)}, {"wmp", 15360},
			{"hmp", 21504}, {"spawn", true}, {"draw", false}, {"boundsworld", false}})}));
		int64_t id = 100;
		geometry(room, id, {0, floor, 256, height-floor});
		geometry(room,id,{0,0,256,double(catalog.get("ceiling_level",24))});
		surface(room, id, "arrival-cap", 0, 256);
		scene_art(room,id,role,"arrival-cap",0,256);
		double offset = 256;
		std::vector<String> used;
		int branch_at = -1;
		if (role != "entry" && role != "boss" && rng.pick(100) < int(catalog.get("branch_probability", 70))) branch_at = rng.pick(length);
		for (int index = 0; index < length; ++index) {
			String family = families[index % families.size()];
			Dictionary pacing=spec.get("pacing",Dictionary());
			if (!pacing.is_empty() && length>=3) {
				if (index==0) family=pacing["intro"];
				else if (index==length-1) family=pacing["exit"];
				else if (index==length/2) family=pacing["anchor"];
				else {Array fillers=pacing["fillers"];family=fillers[rng.pick(fillers.size())];}
			}
			if (role == "boss" && index == 1) family = "cradle";
			Array pool;
			for (int m = 0; m < modules.size(); ++m) {
				Dictionary mod = modules[m];
				bool is_branch = mod.get("type", "mid") == "branch";
				bool unused = !bool(mod.get("unique", true)) || std::find(used.begin(), used.end(), String(mod["id"])) == used.end();
				if (mod["family"] == family && is_branch == (index == branch_at) && unused && sockets_match(mod)) pool.push_back(mod);
			}
			if (pool.is_empty()) { error = "Empty Derelict piece family: " + family; return nullptr; }
			Dictionary mod = pool[rng.pick(pool.size())];
			used.push_back(mod["id"]);
			double width = mod["width"];
			bool mirrored = rng.pick(2) != 0 && bool(mod.get("mirror", true));
			Array pieces = room.recipe["pieces"];
			pieces.push_back(d({{"id", mod["id"]}, {"type", mod.get("type", "mid")}, {"transitions", mod["transitions"]},
				{"family", family}, {"x", offset}, {"width", width}, {"mirrored", mirrored},
				{"left_socket", a({offset, floor})}, {"right_socket", a({offset + width, floor})}}));
			geometry(room, id, {offset, double(mod.get("floor_y", 576)), width, height - double(mod.get("floor_y", 576))});
			Dictionary art_spec = textured ? Dictionary(surface_pieces.get(mod["id"], Dictionary())) : Dictionary();
			Array skip_ledges = art_spec.get("skip_ledges", Array());
			for (const char *key : {"solids", "ledges"}) {
				Array boxes = mod[key];
				for (int b = 0; b < boxes.size(); ++b) {
					if (std::string(key) == "ledges" && (skip_ledge(skip_ledges, b) || ledge_under_art(art_spec, box(boxes[b])))) continue; // numeric match (JSON numbers are floats): DERELICT_DESIGN.md platform fix
					Box r = box(boxes[b]);
					if (mirrored) r.x = width - r.x - r.w;
					r.x += offset;
					geometry(room, id, r, std::string(key) == "ledges");
				}
			}
			Array hover_specs = art_spec.get("hover", Array());
			for (int n = 0; n < hover_specs.size(); ++n) {
				Dictionary hs = hover_specs[n]; Box r = box(hs["box"]);
				if (hover_copies_shelf(hs, art_spec.get("fixed", Array()))) continue; // one platform per ledge: DERELICT_DESIGN.md platform fix
				if (mirrored) r.x = width-r.x-r.w;
				r.x += offset;
				hover_platform(room, id, r, int(hs.get("period_ms", 4000)));
			}
			Array fixed_specs=art_spec.get("fixed",Array());
			for (int n=0;n<fixed_specs.size();++n) {
				Box r=box(Dictionary(fixed_specs[n])["box"]);
				if (mirrored) r.x=width-r.x-r.w;
				r.x+=offset;fixed_platform(room,id,r);
			}
			Array slopes=mod.get("triangles",Array());
			for (int n=0;n<slopes.size();++n) triangle(room,id,slopes[n],offset,width,mirrored);
			surface(room, id, mod["id"], offset, width, mirrored);
			scene_art(room,id,role,mod["id"],offset,width,mirrored);
			Array machines=mod.get("machines",Array());
			for (int n=0;!scene_textured && n<machines.size();++n) {
				Box r=box(machines[n]); if (mirrored) r.x=width-r.x-r.w; r.x+=offset;
				rect(objects,id,r,0xff424e5b,d({{"z",60}}));id+=2;
			}
			Array traps = mod["traps"];
			for (int t = 0; t < traps.size(); ++t) trap(room, id, traps[t], offset, width, mirrored, index);
			if (mod.has("child_slot")) branch(room, id, mod, offset, mirrored, index, rng);
			if (!error.is_empty()) return nullptr;
			if (family == "cradle") {
				// Inert boss-volume studies, behind the playable platforms.
				// No health, damage, collision, rewards or pretend encounter.
				for (Box r : {Box{352, 320, 192, 224}, Box{384, 224, 128, 96},
						Box{208, 352, 112, 160}, Box{576, 352, 112, 160}}) {
					r.x += offset;
					rect(objects, id, r, 0xff424e5b, d({{"z", 60}})); id += 2;
				}
				Dictionary metadata = room.recipe["metadata"];
				metadata["boss_volumes"] = d({{"origin", a({offset, 0})},
					{"torso", a({352, 320, 192, 224})}, {"head", a({384, 224, 128, 96})},
					{"left_arm", a({208, 352, 112, 160})}, {"right_arm", a({576, 352, 112, 160})}});
			}
			offset += width;
		}
		geometry(room, id, {offset, floor, 256, height-floor});
		geometry(room,id,{offset,0,256,double(catalog.get("ceiling_level",24))});
		surface(room, id, "arrival-cap", offset, 256, true);
		scene_art(room,id,role,"arrival-cap",offset,256,true);
		double width = offset + 256;
		geometry(room, id, {0, 0, width, 24});
		geometry(room, id, {0, 0, 24, height});
		geometry(room, id, {width - 24, 0, 24, height});
		rect(objects, id, {24, 24, width - 48, height-48}, BACK, d({{"z", 1000}})); id += 2;
		Dictionary entries = room.recipe["entries"];
		entries["default"] = room.recipe["spawn"];
		entries["left"] = room.recipe["spawn"];
		entries["right"] = a({int64_t((width - 144) * MP), int64_t((floor-42) * MP)});
		int at = roles.find(role);
		int last = roles.find("boss"); // the main route ends at the boss (DERELICT_DESIGN.md stage 3 added the mid)
		String previous = at > 0 && at <= last ? String(roles[at - 1]) : String("eschaton");
		String following = at < last ? String(roles[at + 1]) : String("eschaton");
		if (role == "salvage") { previous = "catwalks"; following = "catwalks"; }
		door(room, 2, previous, "right", 48, previous == "eschaton");
		door(room, 3, following, "left", width - 80, following == "eschaton");
		if (role == "catwalks") {
			door(room, 4, "salvage", "left", width - 208);
			entries["annex"] = a({int64_t((width - 304) * MP), int64_t((floor-42) * MP)});
		}
		if (role == "salvage") {
			Dictionary links = room.recipe["links"];
			for (int n : {2, 3}) { Dictionary link = links[String::num_int64(n)]; link["entry"] = "annex"; }
		}
		Dictionary metadata = room.recipe["metadata"];
		metadata["bounds"] = a({0, 0, width, height});
		metadata["layout"] = catalog.get("layout","A");
		metadata["layout_revision"] = catalog.get("layout_revision",0);
		metadata["floor_level"] = floor;
		metadata["surface_art"] = textured ? "derelict-original-v6" : "graybox";
		metadata["rim_client_pixels"] = 32;
		metadata["art_progression"]=scene_textured ? role : String();
		metadata["ambient_background"]=scene_textured;
		metadata["safe_arrival_width"] = 192;
		metadata["assembly"] = room.recipe["pieces"];
		for (int n = 0; n < objects.size(); ++n) {
			Array pair = objects[n];
			room.live[int64_t(pair[0])] = pair[1];
		}
		seed_mobs(room,role,width,height);
		door_locks_seed(room); // DERELICT_DESIGN.md door locks
		decor_seed(room); // DERELICT_DESIGN.md wall decor
		if(!error.is_empty()){built.erase(str(role));return nullptr;}
		return &room;
	}
	void props(Room &room, Array &events, int64_t id, const Dictionary &p) {
		auto found = room.live.find(id);
		if (found == room.live.end()) return;
		found->second.merge(p, true);
		events.push_back(d({{"kind", "props"}, {"id", id}, {"values", p}}));
	}
	void show(Room &room, Array &events, int64_t id, bool visible, int damage = 0) {
		props(room, events, id, d({{"draw", visible}, {"damage", damage}}));
		if(room.live.count(id+1))props(room, events, id + 1, d({{"draw", visible && !String(room.live[id].get("vid","")).begins_with("barsteak.derelict:")}}));
	}
	void remove(Room &room, Array &events, int64_t id, int reason = 1) {
		for (int n = 0; n < 2; ++n) if (room.live.erase(id + n)) events.push_back(d({{"kind", "destroy"}, {"id", id + n}, {"reason", reason}}));
	}
	void create_rect(Room &room, Array &events, int64_t id, const Box &b, const Dictionary &extra) {
		Array rows;
		rect(rows, id, b, ACTIVE, extra);
		for (int n = 0; n < rows.size(); ++n) {
			Array pair = rows[n]; room.live[int64_t(pair[0])] = pair[1];
			events.push_back(d({{"kind", "create"}, {"id", pair[0]}, {"props", pair[1]}}));
		}
	}
	void shot(Room &room, Array &events, Trap &t) {
		double x = t.area.x + t.area.w / 2, y = t.area.y + t.area.h / 2;
		double dx = t.aim_x - x, dy = t.aim_y - y, length = std::max(1., std::hypot(dx, dy));
		int64_t vx = int64_t(std::round(dx / length * 190 * 131.072)), vy = int64_t(std::round(dy / length * 190 * 131.072));
		Dictionary motion = d({{"vel", d({{"xvel", vx}, {"yvel", vy}})}});
		int64_t id = room.next_id; room.next_id += 2;
		create_rect(room, events, id, {x - 4, y - 4, 8, 8}, d({{"ownertype", 2}, {"damage", 32},
			{"invulnerable", false}, {"removetype", 3}, {"blocktype", 4}, {"lifetime", 2400}, {"move", motion}, {"z", 10}}));
		room.shots.push_back({id, x - 4, y - 4, vx / 131.072, vy / 131.072, 2.4});
	}
	Dictionary reply(Room &room, const String &role, const Array &events = Array(), bool snapshot = false) {
		Array enemies;
		for (const Drone &bot:room.drones) enemies.push_back(d({{"id",bot.id},{"state",bot.dead ? String("dead") : bot.state},
			{"hp",bot.hp},{"target",bot.target},{"x",bot.x},{"y",bot.y}}));
		bool won=room.boss.stage==6;
		Dictionary out = d({{"ok", true}, {"role", role}, {"events", events}, {"commands", Array()}, {"flags",d({{"boss_defeated",won},{"escape_allowed",!room.boss.active || won}})},
			{"defeated",role=="boss" && won ? a({"boss"}) : Array()}, {"status", d({{"phase",role=="boss" ? won ? "done" : room.boss.dead ? "death" : "custodian" : "exploring"},{"boss_stage",room.boss.stage},{"boss_gate_left",custodian_gate_left(room)},{"boss_hp",room.boss.hp[0]},{"boss_total_hp",room.boss.hp[0]+room.boss.hp[1]+room.boss.hp[2]+room.boss.hp[3]},{"death_age",room.boss.death_age},{"reward_feet",a({room.boss.x,floor_level()})}, {"time", room.time}, {"enemies",enemies},
				{"shots",int64_t(room.shots.size())},{"traps", int64_t(room.traps.size())}, {"boss_pending", false}})}});
		if (snapshot) {
			Array objects;
			for (auto &pair : room.live) {
				Dictionary p=pair.second.duplicate(true);
				for (const Drone &bot:room.drones) if (!bot.dead && bot.id==pair.first && p.has("animprops")) {
					Dictionary clip=p["animprops"];double ms=clip.get("time",1);
					double elapsed=std::max(0.,room.time-bot.clip_at)*1000;
					clip["pos"]=int64_t(bool(clip.get("loop",false)) ? std::fmod(elapsed,ms) : std::min(elapsed,ms-1));
				}
				objects.push_back(a({pair.first,p}));
			}
			out["objects"] = objects;
		}
		if(role=="mid")mid_reply(room,out); // DERELICT_DESIGN.md stage 3
		if(role=="boss")boss_reply(room,out); // DERELICT_DESIGN.md stage 7
		door_locks_reply(room,out); // DERELICT_DESIGN.md door locks
		if(boss_probe_on){boss_probe(room,out);boss_probe_on=false;} // DERELICT_DESIGN.md stage 7
		return out;
	}

public:
	explicit DerelictRun(int64_t value) : seed(value) {
		if (FileAccess::file_exists("res://data/world/derelict_run/geometry-pieces.json")) catalog_path="res://data/world/derelict_run/geometry-pieces.json";
		Variant parsed = JSON::parse_string(FileAccess::get_file_as_string(catalog_path));
		if (parsed.get_type() != Variant::DICTIONARY) { error = "Missing Derelict piece catalog"; return; }
		catalog = parsed; rooms = catalog["rooms"]; modules = catalog["modules"]; branch_ends = catalog.get("branch_ends", Array());
		if (catalog.get("layout", "A") == "C" && FileAccess::file_exists("res://assets/derelict/surfaces-v2/manifest.json")) {
			Variant art = JSON::parse_string(FileAccess::get_file_as_string("res://assets/derelict/surfaces-v2/manifest.json"));
			if (art.get_type() == Variant::DICTIONARY) {
				surface_pieces = Dictionary(art).get("pieces", Dictionary());
				textured = surface_pieces.has("arrival-cap");
			}
		}
		scene_textured=textured && FileAccess::file_exists("res://assets/derelict/scene-v3/manifest.json");
		for (int n = 0; n < rooms.size(); ++n) roles.push_back(((Dictionary)rooms[n])["role"]);
	}
	Dictionary init_generation() override {
		if (!error.is_empty()) return failure(error);
		return d({{"ok", true}, {"generated_roles", Array()}, {"descriptor", d({{"schema", 2}, {"map", "derelict_run"},
			{"seed", seed}, {"generation", "lazy-source-v1"}, {"roles", roles}, {"dynamic_templates", Dictionary()},
			{"graybox", true}, {"piece_catalog", catalog_path}, {"layout",catalog.get("layout","A")}})}});
	}
	Dictionary generate_room(const String &role) override {
		Room *room = get(role);
		return room ? d({{"ok", true}, {"role", role}, {"recipe", room->recipe.duplicate(true)}})
			: failure(error.is_empty() ? "Unknown Derelict room: " + role : error);
	}
	Dictionary activate(const String &role) override {
		Room *room = get(role);
		return room ? reply(*room, role, Array(), true) : failure("Unknown Derelict room: " + role);
	}
	Dictionary step(const Dictionary &command) override {
		String role = command.get("role", "entry");
		Room *ptr = get(role);
		if (!ptr) return failure("Unknown Derelict room: " + role);
		Room &room = *ptr;
		Array events;
		boss_probe_on = bool(command.get("probe", false)); // tests' dodge bot: DERELICT_DESIGN.md stage 7
		double dt = double(command.get("dt", 0.));
		if (!std::isfinite(dt) || dt < 0 || dt > .25) return failure("Derelict dt must be in [0, 0.25]");
		Array feedback = command.get("feedback", Array());
		for (int n = 0; n < feedback.size(); ++n) {
			Dictionary f = feedback[n]; int64_t id = f.get("victim", f.get("objid", 0));
			String kind = f.get("kind", "");
			if(role=="boss")custodian_feedback(room,events,f);
			production_feedback(room,events,f); // assemblers, shutters: DERELICT_DESIGN.md stage 4b
			for(Mine &mine:room.mines)if(!mine.dead && mine.id==id){if(kind=="damage")mine.hp-=int(f.get("value",0));if(mine.hp<=0 || (kind=="destroy" && int(f.get("reason",0))==2)){trap_burst(room,events,mine.id,"sheet-trapmine-death-6-v3",6,.198,96);mine.dead=true;remove(room,events,mine.id,1);}}
			for (Drone &bot:room.drones) if (!bot.dead && bot.id==id) {
				if (kind=="damage") bot.hp-=std::max(0,int(f.get("value",0)));
				mid_foreman_hold(room,bot); // DERELICT_DESIGN.md stage 3
				if (bot.hp<=0 || (kind=="destroy" && int(f.get("reason",0))==2)) {
					death_fx(room,events,bot);bot.dead=true;bot.hp=0;bot.state="dead";bot.target=0;remove(room,events,bot.id,1);
				} else if (kind=="damage") {
					bot.state="hurt";bot.timer=.12;bot.cooldown=std::max(.6,bot.cooldown);
					props(room,events,bot.id,d({{"hitpoints",bot.hp}}));
				}
			}
			for (Trap &t : room.traps) if (!t.disabled && (t.kind == "turret" || t.kind == "wallturret") && id == t.mount) {
				if (kind == "damage") t.hp -= int(f.get("value", 0));
				mid_pylon_hold(room, t); // DERELICT_DESIGN.md stage 3
				if ((kind == "destroy" && int(f.get("reason", 0)) == 2) || t.hp <= 0) {
					t.disabled = true;
					if(t.kind=="wallturret"){wall_death_fx(room,events,t);if(t.gun)remove(room,events,t.gun,1);}
					else trap_burst(room,events,t.mount,"sheet-trapgun-death-13-v3",13,.462,72);
					remove(room, events, t.mount, 1); show(room, events, t.warning, false); show(room, events, t.hazard, false);
				} else if (kind == "damage") props(room, events, t.mount, d({{"hitpoints", t.hp}}));
			}
			if (kind == "destroy") for (Shot &s : room.shots) if (s.id == id || s.id + 1 == id) {
				s.remaining = 0; s.reason = int(f.get("reason", 1));
			}
		}
		Array players = command.get("players", Array()), alive;
		for (int n = 0; n < players.size(); ++n) {
			Dictionary p = players[n]; if (bool(p.get("alive", true))) alive.push_back(p);
		}
		// An empty room pauses, preserving the warning/active state on revisits.
		if (alive.is_empty()) return reply(room, role, events);
		// The room steps in steps of at most 1/60 s, the world it was made and
		// tuned in: at one 50 ms step (a 20 Hz world, retail_game.gd
		// _host_world_hz) the Warden's jumps came out 8 % lower, the boss decks'
		// 66 ms moves came every 100 ms (a stall each), the crushers moved 33 ms
		// a 50 ms step and the chase rings drifted (fullrun_step60.h). At 60 Hz
		// it is the one step as before.
		const int substeps = step60::count(dt);
		const double whole = dt;
		dt = whole / substeps;
		for (int substep = 0; substep < substeps; ++substep) {
		room.time += dt;
		for (Shot &s : room.shots) {
			guide_shot(room,events,s,alive,dt);
			double ox=s.x,oy=s.y;
			s.remaining -= dt; s.x += s.vx * dt; s.y += s.vy * dt;
			if (!sight(room,ox+4,oy+4,s.x+4,s.y+4)) {s.remaining=0;s.reason=3;}
			if (s.remaining <= 0) remove(room, events, s.id, s.reason);
			else for (int n = 0; n < 2; ++n) {
				auto found = room.live.find(s.id + n);
				if (found != room.live.end()) { found->second["xmp"] = int64_t(std::round(s.x * MP)); found->second["ymp"] = int64_t(std::round(s.y * MP)); }
			}
		}
		room.shots.erase(std::remove_if(room.shots.begin(), room.shots.end(), [](const Shot &s) { return s.remaining <= 0; }), room.shots.end());
		mobs_step(room,events,alive,dt);
		production_step(room,events,alive,dt); // DERELICT_DESIGN.md stage 4b
		if(role=="boss")custodian_step(room,events,alive,dt);
		if(role=="mid")mid_step(room,events,alive,dt); // DERELICT_DESIGN.md stage 3
		defenses_step(room,events,alive,dt);
		door_locks_step(room,events,dt); // DERELICT_DESIGN.md door locks
		}
		decor_step(room,events); // DERELICT_DESIGN.md wall decor
		if(trap_art_on())trap_art_step(room,events); // the V8 trap sprites, switchable: DERELICT_DESIGN.md section 6
		return reply(room, role, events);
	}
};

} // namespace
FULLRUN_REGISTER("derelict_run", DerelictRun, true)
} // namespace fullrun
