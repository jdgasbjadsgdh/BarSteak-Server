"""EFF capture corrections, scoped to its reference worker.

MEASURED constants: research/docs/EFF_ENEMY_BEHAVIOUR.md and the reproducible
24-room audit. Trooper perception/recovery and encounter-frog acquisition and
terrain choices are fitted simulator policy, not recovered Lua. No recorded
trajectory is replayed.
"""
import importlib
import math
from dataclasses import dataclass, field
from collections import Counter


@dataclass
class TrooperFsm:
    direction: int
    movement: str = 'patrol'
    attack: str = 'ready'
    think_at: float = 0.
    fire_at: object = None
    hold_until: float = 0.
    ready_at: float = 0.
    physics: dict = field(default_factory=lambda: dict(vy=0., grounded=False, gravity=340000.))


def install():
    """Measured corrections from three retail EFF runs, 2026-10-20.

    Retain reference encounter phase machines with measured motion/emitters;
    label unmeasured acquisition, routing and cooldown policy as SIM.
    The original archive stays unchanged.
    """
    module = importlib.import_module('localserver.maps.eff_run.enemies')
    if getattr(module, '_barsteak_capture_policy', False):
        return
    original = module.ExplorationEnemies
    module.PROJECTILES.add('forest.bullet')
    original_fauna = module._Fauna

    class MeasuredFauna(original_fauna):
        def ground(self, actor, dt):
            if actor['vel'][0]:
                actor['vel'][0] = (58000 if actor['vel'][0] > 0 else -59000)/256
            if actor['kind'] == 'frog':
                # Jumper/yjball command acceleration clusters at 340000 mp/s²,
                # not the reference's 179200 (700 client px/s²).
                actor['gravity'] = 340000/256
            return super().ground(actor, dt)

    module._Fauna = MeasuredFauna

    # Encounter sessions resolve this symbol when constructed. Scope the
    # corrections to workers that explicitly install the EFF policy.
    forest_session = importlib.import_module('localserver.maps.fireforest.session')
    original_controller = forest_session.ForestController

    class MeasuredForestController(original_controller):
        def target(self, actor, distance=math.inf):
            # FIT encounter-minion acquisition: native midboss frogs move
            # beyond the old 260-logical-px gate (up to 502 in these runs).
            # That gate zeroed a thrown frog's vx and parked it on its ledge.
            if actor.get('kind') == 'frog': distance = math.inf
            return super().target(actor, distance)

        def mid_emit(self, event):
            self._capture_mid_phase = event['index']
            try: return super().mid_emit(event)
            finally: self._capture_mid_phase = None

        def new(self, kind, vid, pos, vel=(0., 0.), life=math.inf, **extra):
            phase = getattr(self, '_capture_mid_phase', None)
            if phase is not None and kind in ('frog', 'seed', 'groundseed'):
                offsets = ((2048,10240),(2816,5632),(4864,12032)) if kind == 'frog' else (
                    (4352,9984),(5120,5376),(7168,11776))
                dx, dy = (v/256 for v in offsets[phase])
                if self.boss['facing'] == 0:
                    dx = self.boss['size'][0] - dx - self.pack.props(vid)['wmp']/256
                pos = (self.boss['pos'][0]+dx, self.boss['pos'][1]+dy)
            speed = {'forest.gmseed':30000, 'forest.gmseedpart':12000,
                     'forest.fireball':35840}.get(vid)
            if speed is not None and kind in ('seed', 'part', 'fireball'):
                # Native seed/part/fireball nominal speeds and integer-degree
                # vectors (within one wire unit, native trig precision).
                # Direction selection remains the reference's fitted policy.
                angle = math.radians(round(math.degrees(math.atan2(vel[1], vel[0]))))
                vel = (int(speed*math.cos(angle))*1000/65536,
                       int(speed*math.sin(angle))*1000/65536)
            if kind == 'fireball': extra['max_fall'] = 20000*1000/65536
            if kind == 'frog': extra['gravity'] = 340000/256
            if kind == 'flame':
                vel = (54000/256 if vel[0] >= 0 else -55000/256, -48000/256)
                extra.update(gravity=340000/256, _capture_flame_next=self.time+.05)
                life = 1.
            return super().new(kind, vid, pos, vel, life, **extra)

        def ground(self, actor, dt):
            if actor['kind'] == 'flame':
                while self.time + 1e-9 >= actor['_capture_flame_next']:
                    gravity = actor['gravity']
                    actor['vel'][1] = min(160000/256, actor['vel'][1]+gravity*.05)
                    actor['gravity'] = 0.
                    super().ground(actor, .05)
                    actor['gravity'] = gravity
                    self.pose(actor, 5 if actor['grounded'] else 3 if actor['vel'][1] < 0 else 1)
                    actor['_capture_flame_next'] += .05
                return
            if actor['kind'] == 'frog':
                actor['gravity'] = 340000/256
                if actor['grounded'] and actor['vel'][1] < 0:
                    # FIT route choice, not recovered Lua. Clean native jump
                    # starts cluster at -118000 mp/s after their first leg;
                    # 135000 launch speed accounts for one gravity tick.
                    speed = 135000/256
                    direction = 1 if actor['vel'][0] >= 0 else -1
                    x,y = actor['pos'];w,h = actor['size'];feet = y+h
                    ahead = x+w+64 if direction > 0 else x-64
                    for sx,sy,sw,sh in self.pack.solids:
                        if sx <= ahead <= sx+sw and 0 < feet-sy <= 200:
                            speed = max(speed, math.sqrt(2*actor['gravity']*(feet-sy+12)))
                    actor['vel'][1] = -min(200000/256, speed)
                    actor['_capture_launched'] = False
                if actor['vel'][0] and not actor.get('_capture_launched', True):
                    actor['vel'][0] = (58000 if actor['vel'][0] > 0 else -59000)/256
                if actor['grounded']: actor['_capture_launched'] = False
            return super().ground(actor, dt)

        def fire(self, air=False, slot=2):
            if not air: return super().fire(air, slot)
            boss = self.boss
            point = [boss['pos'][0]+(240 if boss['facing'] == 0 else 48),boss['pos'][1]+180]
            target = self.target(boss) or [point[0],point[1]+500]
            dx,dy = target[0]-point[0],target[1]-point[1]
            distance = math.hypot(dx,dy) or 1.
            # Native firebombs include negative yvel; forcing every aim down
            # discards that observed branch. 54 launches have speed 17920.
            speed = 17920*1000/65536
            self.new('firebomb','forest.firebomb',point,(dx/distance*speed,dy/distance*speed),life=12)
            self.emit('boss_fire',air=True)

        def status(self):
            out = super().status()
            out['capture_policy'] = ('MEASURED muzzle/vector/flame families; FIT frog jumps/terrain; '
                'SIM frog acquisition, boss phases/target age/fireball gravity; no recovered Lua')
            return out

    forest_session.ForestController = MeasuredForestController

    class MeasuredForestEnemies(original):
        def __init__(self, host):
            self.troopers = {}
            self.flames = {}
            # Native creations in all 44 bullet samples agree on these fields.
            host.pack.dynamic_templates.setdefault('forest.bullet', dict(vid='forest.bullet',
                wmp=2560, hmp=2560, lifetime=4000, blocktype=4, ownertype=2, damage=30, removetype=3))
            host.pack.dynamic_templates.setdefault('forest.trooper', dict(vid='forest.trooper',
                wmp=13824, hmp=24576, blocktype=1, ownertype=2, damage=30, hitpoints=240, soundprefix='forest.grunt'))
            super().__init__(host)

        def add_actor(self, oid):
            row = self.host.actors.get(oid)
            if row and row['vid'] == 'forest.trooper':
                if oid not in self.owned:
                    self.owned.add(oid)
                    row['_eff_driven'] = True
                    self.troopers[oid] = TrooperFsm(-1 if row['props'].get('facing', 0) == 180 else 1)
                return
            super().add_actor(oid)
            if row and row['vid'] == 'forest.lpflame':
                # Native flames have MOVE_TO orders, a hop, then walk pose 5.
                # They slide on terrain and expire at 1000 ms, rather than
                # exploding on their first floor contact.
                self.shots.pop(oid, None)
                row['props'].pop('move', None)
                pending = getattr(self.host, '_pending_creates', {}).get(oid)
                if pending: pending['create_']['props_'].pop('move_', None)
                self.flames.setdefault(oid, dict(next=row.get('born', self.host.room_time), vy=-48000.,
                    grounded=False, gravity=340000., direction=-1 if row['props'].get('facing', 0) == 180 else 1))

        def _schedule(self, row, delay, kind, **values):
            if kind == 'throw':
                delay = (.396, .594, .792)[values.get('phase', 0)]
            if kind == 'drop':
                state = self.states[row['id']]
                phase = state.get('_capture_drop_phase', 0)
                state['_capture_drop_phase'] = (phase + 1) % 3
                values['capture_phase'] = phase
                # 14 observed multi-shot sequences: ~760 ms then ~410 ms.
                delay = (.1, .86, 1.27)[phase]
            return super()._schedule(row, delay, kind, **values)

        def _emit(self, event):
            if event['kind'] == 'hive':
                parent = self.host.actors.get(event['parent'])
                if not parent or parent['id'] in self.retired: return
                state = self.states[parent['id']]
                if sum(oid in self.host.actors for oid in state['children']) >= 6: return
                vid = self.host.rng.choice(('forest.goblinsworder','forest.goblinthrower','forest.goblinfirethrower','forest.goblinhopling'))
                height = self.host.pack.props(vid)['hmp']
                child = self.host._create(vid, (parent['pos'][0]+11776,parent['pos'][1]+parent['props']['hmp']-height),creator=parent['id'])
                self.host.created_at_end(child)
                self.add_actor(child)
                state['children'].add(child)
                self.host.presentation.sound(child,'forest.goblinhivespawn',child)
                self.counts['hive_births'] += 1
                return child
            if event['kind'] == 'throw':
                parent = self.host.actors.get(event['parent'])
                if not parent or parent['id'] in self.retired: return
                phase = event.get('phase', 0)
                direction = self.states[parent['id']]['dir']
                dx, dy = ((17664, 1024), (16896, 1024), (16896, 1280))[phase]
                if direction < 0: dx = parent['props']['wmp'] - dx - 4608
                return self._shot(parent, 'forest.gtproj', dict(xvel=direction*10000, yvel=0),
                                  (parent['pos'][0]+dx, parent['pos'][1]+dy))
            if event['kind'] != 'drop':
                return super()._emit(event)
            parent = self.host.actors.get(event['parent'])
            if not parent or parent['id'] in self.retired:
                return
            direction = self.states[parent['id']]['dir']
            vx, vy = ((-12202, 27406), (0, 30000), (19283, 22981))[event.get('capture_phase', 0)]
            phase = event.get('capture_phase', 0)
            dx, dy = ((6400, 7168), (6656, 6656), (6656, 5888))[phase]
            if direction < 0: dx = parent['props']['wmp'] - dx - 2560
            point = (parent['pos'][0] + dx, parent['pos'][1] + dy)
            return self._shot(parent, 'forest.bdbomb', dict(xvel=direction * vx, yvel=vy), point)

        def _shot(self, parent, vid, vel, point=None, changes=None):
            if vid == 'forest.bcbomb':
                state = self.states[parent['id']]
                phase = state.get('_capture_crawler_phase', 0)
                state['_capture_crawler_phase'] = (phase + 1) % 3
                vx, vy = ((20784, -12000), (19283, -22981), (15732, -43225))[phase]
                vel = dict(xvel=state['dir'] * vx, yvel=vy, yaccel=40)
                point = (parent['pos'][0] + (parent['props']['wmp']-2560)/2,
                         parent['pos'][1] - 1280)
                if phase == 2:
                    # FIT rest state: 92 complete triple-to-triple gaps span
                    # 1.870..3.800 s, versus the old unconditional .710 s.
                    state['_capture_rest_until'] = self.host.room_time + self.host.rng.uniform(1.85, 3.75)
            elif vid == 'forest.lpseed':
                # Every measured launch is an integer degree in [-15, +15]
                # about vertical at speed 30000, truncated like the client.
                angle = math.radians(self.host.rng.randint(-15, 15))
                vel = dict(xvel=int(30000 * math.sin(angle)),
                           yvel=int(-30000 * math.cos(angle)), yaccel=30)
            if vid == 'forest.lpflame':
                changes = dict(changes or {}, facing=180 if vel.get('xvel', 0) < 0 else 0, lifetime=1000)
            return super()._shot(parent, vid, vel, point, changes)

        def _impact(self, oid, reason='BLOCKED', effect_point=None):
            shot = self.shots.get(oid)
            if not shot or shot['vid'] != 'forest.lpseed':
                return super()._impact(oid, reason, effect_point)
            row = self.host.actors.get(oid)
            if row is None: return
            # FIT split origin: equal 16x16 logical bodies start at the seed's
            # impact point. Sampled positions don't establish an exact muzzle.
            for direction in (-1, 1):
                child = self._shot(row, 'forest.lpflame', dict(xvel=direction), row['pos'])
                self.host.created_at_end(child)
                self.flames[child]['next'] = self.host.actors[child]['born']
            self.host.presentation.sound(oid, 'forest.lpseedsplit', oid)
            self._retire(oid, reason)

        def _retire(self, oid, reason, drop=False):
            self.troopers.pop(oid, None)
            self.flames.pop(oid, None)
            return super()._retire(oid, reason, drop)

        def _fire_trooper(self, row, fsm):
            dx = 14336 if fsm.direction > 0 else -3072
            point = (row['pos'][0]+dx, row['pos'][1]+6400)
            target = self.target(row)
            vx, vy = (target[0]-point[0]-1280, target[1]-point[1]-1280) if target else (fsm.direction, 0)
            length = math.hypot(vx, vy) or 1.
            # Measured 169.6..172.8 logical px/s after per-axis native shifts.
            # Aim uses the current selected player: no invented integer-angle
            # restriction (that hypothesis only fits 29/44 native bullets).
            vel = dict(xvel=(int(vx/length*22500) >> 8)*256,
                       yvel=(int(vy/length*22500) >> 8)*256)
            oid = self._shot(row, 'forest.bullet', vel, point,
                             dict(pose=2 if abs(vx) >= abs(vy) else 3))
            self.host.presentation.sound(oid, 'forest.bulletgen', oid)
            self.counts['trooper_shots'] += 1

        def _step_trooper(self, row, fsm, dt):
            at = self.host.room_time
            if fsm.fire_at is not None and at >= fsm.fire_at:
                self._fire_trooper(row, fsm)
                fsm.fire_at = None
                fsm.attack = 'recovery'
            if fsm.attack == 'recovery' and at >= fsm.ready_at: fsm.attack = 'ready'
            if at >= fsm.think_at:
                fsm.think_at = at + .05
                # SIM perception: action positions span 10..561 logical px.
                # The blog's Underground Trooper rule is a design reference;
                # it does not establish an exact Forest wake/range predicate.
                target = self.target(row, 600*512)
                dx = target[0] - row['pos'][0] - row['props']['wmp']/2 if target else 0
                if fsm.attack == 'ready' and target and dx*fsm.direction >= 0:
                    fsm.attack = 'windup'
                    fsm.fire_at = at + .300       # 44 births: predominantly 300..315 ms
                    fsm.hold_until = at + .528   # native attack slot 2, 528 ms
                    fsm.ready_at = at + 1.25     # FIT policy; repeat observations ~1.25..1.34 s
                    self.host.batch.animprops(row['id'], 2, 528, offset=self.host._offset())
            fsm.movement = 'hold' if at < fsm.hold_until else 'patrol'
            vx = 0 if fsm.movement == 'hold' else 39000 if fsm.direction > 0 else -40000
            blocked = module.ground(self.host, row, fsm.physics, dt, vx, avoid_edges=True)
            if vx and (blocked or fsm.physics.get('edge')):
                fsm.direction *= -1
                facing = 0 if fsm.direction > 0 else 180
                row['props']['facing'] = facing
                self.host.batch.modify(row['id'], 'FACING', intval=facing, offset=self.host._offset())
            self._pose(row, 4 if fsm.movement == 'hold' else 5 if fsm.physics['grounded'] else 1)
            self.host.batch.move_to(row['id'], *map(round, row['pos']), dt=max(1,round(dt*1000)), offset=self.host._offset())

        def _step_flames(self):
            at = self.host.room_time
            for oid, state in list(self.flames.items()):
                row = self.host.actors.get(oid)
                if not row:
                    self.flames.pop(oid, None)
                    continue
                if self.host.wire_lifetime_due(oid):
                    self._retire(oid, 'LIFETIME')
                    continue
                while at + 1e-9 >= state['next']:
                    # FIT 50 ms semi-implicit launch samples: y steps -1550,
                    # -700,+150... mp; x is +2700 / -2750 mp per tick.
                    previous_vy = state['vy']
                    state['vy'] += .5*340000*.05
                    module.ground(self.host, row, state, .05, 54000 if state['direction'] > 0 else -55000)
                    if not state['grounded']:
                        state['vy'] = min(160000., previous_vy+340000*.05)
                    self._pose(row, 5 if state['grounded'] else 3 if state['vy'] < 0 else 1)
                    self.host.batch.move_to(oid, *map(round,row['pos']), dt=50, offset=self.host._offset())
                    state['next'] += .05

        def step(self, dt):
            super().step(dt)
            for state in self.states.values():
                if state['species'] == 'crawler' and '_capture_rest_until' in state:
                    state['next'] = max(state['next'], state['_capture_rest_until'])
            for oid, fsm in list(self.troopers.items()):
                row = self.host.actors.get(oid)
                if row and oid not in self.retired: self._step_trooper(row, fsm, dt)
            self._step_flames()

        def status(self):
            out = super().status()
            out['species']['trooper'] = len(self.troopers)
            out['flames'] = len(self.flames)
            out['trooper_movement_fsm'] = dict(Counter(s.movement for s in self.troopers.values()))
            out['trooper_attack_fsm'] = dict(Counter(s.attack for s in self.troopers.values()))
            out['capture_policy'] = 'MEASURED emitters/traits; FIT flame motion; SIM Trooper perception, routing, recovery; no recovered Lua'
            return out

    module.ExplorationEnemies = MeasuredForestEnemies
    module._barsteak_capture_policy = True
