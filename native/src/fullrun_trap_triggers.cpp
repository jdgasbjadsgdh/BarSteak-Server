#include "fullrun_trap_triggers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <set>

namespace fullrun {

std::vector<const PlayerState *> session_players(ActorSession *host) {
	std::vector<const PlayerState *> players = host->players;
	if (players.empty() && host->player != nullptr) {
		players.push_back(host->player);
	}
	return players;
}

void PlayerSweep::update(const std::vector<const PlayerState *> &players) {
	std::map<int64_t, Seen> seen;
	from.clear();
	for (const PlayerState *p : players) {
		if (p == nullptr || !p->alive) {
			continue;
		}
		Seen now{ (double)p->xmp, (double)p->ymp, (double)p->wmp, (double)p->hmp };
		auto before = last.find(p->objid);
		if (before != last.end() && before->second.w == now.w && before->second.h == now.h &&
				std::max(std::fabs(now.x - before->second.x), std::fabs(now.y - before->second.y)) <= MAX_MP) {
			from[p->objid] = { before->second.x, before->second.y };
		}
		seen[p->objid] = now;
	}
	last = seen;
}

bool PlayerSweep::swept(double ax, double ay, double bx, double by, double w, double h, double x, double y, double bw, double bh) {
	// the centre's path against the rectangle grown by half the box (slabs)
	double hw = w / 2, hh = h / 2;
	double start[2] = { ax + hw, ay + hh }, d[2] = { bx - ax, by - ay };
	double low[2] = { x - hw, y - hh }, high[2] = { x + bw + hw, y + bh + hh };
	double t0 = 0, t1 = 1;
	for (int i = 0; i < 2; i++) {
		if (d[i] == 0) {
			if (!(low[i] < start[i] && start[i] < high[i])) {
				return false;
			}
			continue;
		}
		double a = (low[i] - start[i]) / d[i], b = (high[i] - start[i]) / d[i];
		t0 = std::max(t0, std::min(a, b));
		t1 = std::min(t1, std::max(a, b));
		if (t0 >= t1) {
			return false;
		}
	}
	return true;
}

bool PlayerSweep::touches(const PlayerState *p, double x, double y, double w, double h) const {
	if (p == nullptr || !p->alive) {
		return false;
	}
	double px = (double)p->xmp, py_ = (double)p->ymp, pw = (double)p->wmp, ph = (double)p->hmp;
	if (px < x + w && px + pw > x && py_ < y + h && py_ + ph > y) {
		return true;
	}
	auto path = from.find(p->objid);
	return path != from.end() && swept(path->second[0], path->second[1], px, py_, pw, ph, x, y, w, h);
}

void TrapTriggers::prepare(ActorSession *host) {
	boxes.clear();
	// a door's trigger (it goes 1 -> 255 in retail) is a room link's own
	// object, its trigger_id, or the undrawn box over a link's door: one that
	// touches a link object (the doors' boxes sit on their openings)
	std::set<int64_t> doors;
	std::vector<std::array<double, 4>> door_rects;
	Variant lv = host->recipe.get("links", Dictionary());
	if (lv.get_type() == Variant::DICTIONARY) {
		Dictionary links = lv;
		Array keys = links.keys();
		for (int64_t i = 0; i < keys.size(); i++) {
			std::vector<int64_t> ids = { py::to_int(keys[i]) };
			Variant link = links[keys[i]];
			if (link.get_type() == Variant::DICTIONARY && ((Dictionary)link).has("trigger_id")) {
				ids.push_back(py::to_int(((Dictionary)link)["trigger_id"]));
			}
			for (int64_t id : ids) {
				doors.insert(id);
				const Actor *door = host->actors.find(id);
				if (door != nullptr) {
					door_rects.push_back({ door->pos[0], door->pos[1], door->w(), door->h() });
				}
			}
		}
	}
	for (int64_t oid : host->actors.order) {
		const Actor *row = host->actors.find(oid);
		if (row == nullptr || row->dead || !row->vid.is_empty() || doors.count(oid)) {
			continue;
		}
		double x = row->pos[0], y = row->pos[1], w = row->w(), h = row->h();
		if (!py::eq(row->props.get("trigger", Variant()), (int64_t)1) || w <= 0 || h <= 0) {
			continue;
		}
		bool door = false;
		for (const auto &d : door_rects) {
			door = door || (x <= d[0] + d[2] && d[0] <= x + w && y <= d[1] + d[3] && d[1] <= y + h);
		}
		if (!door) {
			boxes.push_back(oid);
		}
	}
}

int TrapTriggers::step(ActorSession *host) {
	std::vector<const PlayerState *> players = session_players(host);
	sweep.update(players);
	if (boxes.empty()) {
		return 0;
	}
	int fired = 0;
	for (size_t i = 0; i < boxes.size();) {
		int64_t oid = boxes[i];
		Actor *row = host->actor(oid);
		if (row == nullptr || row->dead || !py::eq(row->props.get("trigger", Variant()), (int64_t)1)) {
			boxes.erase(boxes.begin() + (std::ptrdiff_t)i);
			continue;
		}
		double x = row->pos[0], y = row->pos[1], w = row->w(), h = row->h();
		bool entered = false;
		for (const PlayerState *p : players) {
			if (sweep.touches(p, x, y, w, h)) {
				entered = true;
				break;
			}
		}
		if (!entered) {
			i++;
			continue;
		}
		row->props["trigger"] = (int64_t)0;
		host->batch.modify(oid, "TRIGGER", (int64_t)0);
		boxes.erase(boxes.begin() + (std::ptrdiff_t)i);
		fired++;
	}
	spent += fired;
	return fired;
}

} // namespace fullrun
