"""Isolated reference AI worker for BarSteak. JSON lines on stdin/stdout only.

Uses the actual reference packs, room sessions, controllers, mechanics and RNG.
Never calls start(), opens a server socket, injects a client or imports SBPE.
EGY only runs environment mechanisms here. Its enemy AI stays in Godot.
"""
import argparse
import base64
import contextlib
import copy
import gzip
import hashlib
import importlib
import json
import math
import os
from pathlib import Path
import sys
import traceback
from types import SimpleNamespace
import zipfile

# Windows embedded Python does not add this materialized script directory.
sys.path.insert(0, str(Path(__file__).resolve().parent))

MAPS = ('efb_run', 'eff_run', 'eub_run', 'est_run', 'etl_run', 'sc_run')


class GodotEnemies:
    """No reference NPC AI is constructed or stepped for EGY."""
    def __init__(self, host):
        self.host = host

    def prepare(self): pass
    def step(self, dt): pass
    def feedback(self, event): return False
    def expire(self, oid): return False
    def status(self): return {'ai': 'godot', 'reference_npc_ticks': 0}

    def add_actor(self, oid):
        row = self.host.actors[oid]
        self.host.bridge.commands.append(dict(kind='egy_actor', id=oid,
                                             props=row['props']))


def strip(value):
    if isinstance(value, dict):
        return {str(k).rstrip('_'): strip(v) for k, v in value.items()}
    if isinstance(value, (list, tuple)):
        return [strip(v) for v in value]
    return value


def install_reference(archive, cache):
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    plain = os.path.normpath(os.path.abspath(cache / digest))
    # Windows: the archive's deepest files pass 260 characters under a long
    # user folder, which plain paths cannot reach without the long-path form
    root = Path('\\\\?\\' + plain) if os.name == 'nt' else Path(plain)
    if not (root / '.complete').is_file():
        root.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(archive) as source:
            for info in source.infolist():
                target = os.path.normpath(os.path.join(plain, info.filename))
                if not target.startswith(plain + os.sep):
                    raise ValueError('Invalid bundled reference path')
                source.extract(info, root)
        (root / '.complete').write_text(digest, encoding='utf-8')
    sys.path.insert(0, str(root))
    return root


def install_eff_capture_policy():
    from eff_capture_policy import install
    install()
    install_eff_drop_policy()
    install_eff_flyer_walls()


# USER-REPORTED (2026-10-21): "nothing should be able to go through walls in
# eff. the flying enemies are flying through the walls." The reference flies
# its bomb droppers straight at their target and its bugs with the Forest
# boss's open-arena insect law; neither tests the room's terrain. Every move
# a flyer sends now slides along solid terrain (terraintype 1, triangles by
# their filled half) and never enters it: the whole step, else across only,
# else down only, else it stays. A flyer already inside rock may leave it.
EFF_FLYERS = ('dropper', 'bug')


def _solid_rects(host):
    out = []
    for row in host.actors.values():
        p = row['props']
        if row.get('dead') or p.get('terraintype') != 1: continue
        w, h = p.get('wmp', 0), p.get('hmp', 0)
        if w > 0 and h > 0: out.append((row['pos'][0], row['pos'][1], w, h, p.get('shapetype', 0)))
    return out


def _in_solid(rect, px, py):
    x, y, w, h, shape = rect
    if not (x <= px <= x + w and y <= py <= y + h): return False
    u, v = (px - x) / w, (py - y) / h
    return {1: u + v >= 1, 2: v >= u, 3: u + v <= 1, 4: v <= u}.get(shape, True)


def _box_blocked(box, rects):
    x, y, w, h = box
    points = [(x + w * i / 2, y + h * j / 2) for i in (0, 1, 2) for j in (0, 1, 2)]
    for r in rects:
        if r[0] >= x + w or x >= r[0] + r[2] or r[1] >= y + h or y >= r[1] + r[3]: continue
        if r[4] == 0 or any(_in_solid(r, px, py) for px, py in points): return True
    return False


def install_eff_flyer_walls():
    module = importlib.import_module('localserver.maps.eff_run.enemies')
    enemies = module.ExplorationEnemies
    if getattr(enemies, '_barsteak_flyer_walls', False):
        return
    original_step = enemies.step

    def step(self, dt):
        host = self.host
        flyers = {oid: list(row['pos']) for oid, row in host.actors.items()
                  if self.states.get(oid, {}).get('species') in EFF_FLYERS}
        if not flyers:
            return original_step(self, dt)
        rects = _solid_rects(host)
        batch = host.batch
        had_own = 'move_to' in vars(batch)
        send = batch.move_to

        def move_to(oid, x, y, *args, **kwargs):
            row = host.actors.get(oid)
            if oid in flyers and row is not None:
                w, h = row['props']['wmp'], row['props']['hmp']
                ox, oy = flyers[oid]
                if not _box_blocked((ox, oy, w, h), rects):
                    for cx, cy in ((x, y), (x, oy), (ox, y), (ox, oy)):
                        if not _box_blocked((cx, cy, w, h), rects):
                            x, y = cx, cy
                            break
                row['pos'] = [x, y]
                flyers[oid] = [x, y]
                fauna = getattr(self, 'fauna', None)
                actor = fauna.actors.get(oid) if fauna is not None else None
                if actor is not None:
                    actor['pos'] = [x / 256, y / 256]
                x, y = round(x), round(y)
            return send(oid, x, y, *args, **kwargs)

        batch.move_to = move_to
        try:
            return original_step(self, dt)
        finally:
            if had_own: batch.move_to = send
            else: del batch.move_to

    enemies.step = step
    enemies._barsteak_flyer_walls = True


# Supply drops in Elite Fire Forest, measured from seven retail recordings
# (2026-10-20/21: six full runs and an entry room, 1,164 kills), every server
# CreateLoot matched to the kill at whose feet it fell
# (research/tools/eff_analysis/measure_drops.py ->
# research/docs/references/eff_enemy_20261021/drop_measurements.json).
# Item types: 18 health, 21 ammo, 49/96/50 the 1/5/10 EC pieces (no 25 EC
# seen). Gear and run boosts (Max Health, Armor, Damage...) are not supply.
# The reference default here was 1% health, 1% ammo and no EC per kill.
#
# Supply items per kill by group, then one HP/ammo/EC mix shared by all.
EFF_DROP_CHANCE = {
    'regular': .2448,  # 768 kills: goblins, jumpers, droppers, crawlers, shields
    'bug': .1676,      # 185 forest.gobling
    'frog': .0114,     # 88 forest.yjball
    'large': .6132,    # 106 forest.trooper and forest.largeplant
    'hive': 1.,        # 10 of 10 forest.goblinhive
}
EFF_DROP_MIX = ((18, .2881), (21, .3254), (49, .2678), (96, .0678), (50, .0508))
# The run's own rooms and its midboss/boss encounters (which keep their
# standalone map ids inside the run). This policy loads in EFF workers only.
EFF_DROP_MAPS = ('eff_run', 'forest_mid', 'forest_boss')
EFF_DROP_GROUPS = {'forest.yjball': 'frog', 'forest.gobling': 'bug', 'forest.trooper': 'large',
                   'forest.largeplant': 'large', 'forest.goblinhive': 'hive'}
# The supply items of each recorded boss's death loot (one CreateLoot of many
# items, gear left out); a kill drops one of these, chosen at random.
EFF_BOSS_BUNDLES = {
    'mid': ((21,), (49,), (50,), (21,), (49,), (18,), (21,), (18,)),
    'boss': ((18, 49, 50, 49, 49, 49), (96, 49, 49, 49, 49, 49), (21, 49, 50, 49, 50, 50),
             (21, 49, 49, 50, 96), (21, 49, 49, 49, 96, 49)),
}


def install_eff_drop_policy():
    from localserver import supply
    module = importlib.import_module('localserver.maps.eff_run.enemies')
    forest = importlib.import_module('localserver.maps.fireforest.session')
    if getattr(supply.SupplyDrops, '_barsteak_eff_drops', False):
        return
    original_rates = supply.SupplyDrops.rates

    def rates(self):
        if self.map_id not in EFF_DROP_MAPS:
            return original_rates(self)
        # An encounter's unnamed rolls are its bugs and frogs.
        return EFF_DROP_CHANCE[getattr(self, '_eff_drop_class', None) or 'bug'], EFF_DROP_MIX

    supply.SupplyDrops.rates = rates
    supply.SupplyDrops._barsteak_eff_drops = True

    def rolling(supplies, group, call):
        supplies._eff_drop_class = group
        try:
            return call()
        finally:
            supplies._eff_drop_class = None

    # Whichever exploration enemy class is installed: each kill rolls its group.
    enemies = module.ExplorationEnemies
    original_retire = enemies._retire

    def _retire(self, oid, reason, drop=False):
        row = self.host.actors.get(oid)
        group = EFF_DROP_GROUPS.get(row.get('vid') if row is not None else '', 'regular')
        return rolling(self.host.supplies, group, lambda: original_retire(self, oid, reason, drop))

    enemies._retire = _retire
    # Midboss and boss rooms: their bugs and frogs roll as bugs and frogs, and
    # the boss's own death drops one recorded bundle at its feet.
    sessions = [cls for cls in vars(forest).values() if isinstance(cls, type) and '_action' in vars(cls)]
    for session in sessions:
        original_action = session._action

        def _action(self, e, original_action=original_action):
            supplies = getattr(self, 'supplies', None)
            kind = e.get('kind')
            if supplies is None or supplies.map_id not in EFF_DROP_MAPS:
                return original_action(self, e)
            actor = e.get('actor') or {}
            if kind == 'remove' and actor.get('kind') in ('frog', 'bug'):
                return rolling(supplies, actor['kind'], lambda: original_action(self, e))
            dying = kind == 'boss_destroy' and e.get('id', self.controller.boss['id']) not in self.retired
            result = original_action(self, e)
            if dying:
                boss = self.controller.boss
                bundle = supplies.rng.choice(EFF_BOSS_BUNDLES['mid' if self.KIND == 'mid' else 'boss'])
                supplies.pending.append({'props_': {'xmp_': round((boss['pos'][0] + boss['size'][0] / 2) * 256),
                                                    'ymp_': round((boss['pos'][1] + boss['size'][1]) * 256)},
                                         'itemprops_': [{'type_': item} for item in bundle]})
            return result

        session._action = _action


class Bridge:
    def __init__(self):
        self.players = {}
        self.events = []
        self.native_context = {}
        self.commands = []
        self.keys = {'interact': False}
        self.focus = None
        self.serial = 0

    def snapshot(self):
        return self.players.get(self.focus, next(iter(self.players.values()), None)), self.keys

    def poll_events(self, limit=None):
        count = len(self.events) if limit is None else int(limit)
        events, self.events = self.events[:count], self.events[count:]
        return events

    def request_player_teleport(self, oid, player, point):
        self.serial += 1
        serial = self.serial
        self.commands.append(dict(kind='teleport', id=oid, player=player.objid,
                                  point=list(point), token=serial))
        self.events.append(dict(kind='player_teleport_result', objid=oid,
                                source_oid=oid, command_id=serial, token=serial,
                                success=True, ok=True, applied=True))
        return serial


class Transport:
    def __init__(self, layouts):
        self.layouts = layouts
        self.output = []
        self.instance = None

    def _send_raw(self, channel, kind, payload, label='', record=False):
        if kind == 20:
            chat = strip(self.layouts.decode('Chat', payload))
            self.output.append(dict(kind='npc_say', speaker=chat.get('username', ''),
                                    text=chat.get('filteredmessage', chat.get('message', ''))))
            return True
        if kind != 12:
            raise ValueError('Unexpected reference transport message: ' + str(kind))
        from localserver.world_snapshot import decode_delta, WorldSnapshot
        message = decode_delta(self.layouts, payload)
        cleared = set()
        # The source Forest controller clears MOVE with intval=0. Its live
        # snapshot helper assumes all message-valued properties carry a raw
        # message and raises on that valid clear. Normalize the clear at this
        # transport boundary; keep the actual controller/session untouched.
        for update in message.get('worldupdate_', {}).get('objectupdates_', []):
            mod = update.get('modifyprops_', {})
            if mod and not any(k in mod for k in ('messageval_', 'intval_', 'boolval_', 'stringval_')):
                cleared.add(id(update))
            if mod.get('property_') in WorldSnapshot.MESSAGE_FIELDS and 'messageval_' not in mod:
                # Protobuf may omit the default-valued zero entirely.
                if set(mod) - {'property_', 'intval_'} or mod.get('intval_', 0) != 0:
                    raise ValueError('Unsupported message-property scalar: ' + str(mod))
                mod['messageval_'] = {'raw': ''}
        if self.instance is not None:
            self.instance.snapshot.apply(message)
        world = message.get('worldupdate_', {})
        events = []
        for update in world.get('generalupdates_', []):
            offset = update.get('offset_', 0)
            for key, value in update.items():
                if isinstance(value, dict):
                    events.append(dict(kind=key.rstrip('_'), offset=offset, **strip(value)))
        names = self.layouts.enums['SharedProperty']
        names = {v: WorldSnapshot.ALIASES.get(k.replace('PROPERTY_', ''),
                 k.replace('PROPERTY_', '').lower()) for k, v in names.items()}
        for update in world.get('objectupdates_', []):
            oid, offset = update['objid_'], update.get('offset_', 0)
            if 'modifyprops_' in update:
                mod = update['modifyprops_']
                number = mod['property_']
                if id(update) in cleared:
                    field = WorldSnapshot.MESSAGE_FIELDS[number][0].rstrip('_') if number in WorldSnapshot.MESSAGE_FIELDS else names.get(number)
                    if number == 42: field = 'move'
                    if field: events.append(dict(kind='clear_props', id=oid, fields=[field], offset=offset))
                    continue
                if number in WorldSnapshot.MESSAGE_FIELDS:
                    field, typ = WorldSnapshot.MESSAGE_FIELDS[number]
                    value = strip(self.layouts.decode(typ, base64.b64decode(mod['messageval_']['raw'])))
                    if number == 42:
                        value, field = dict(to=value), 'move'
                    field = field.rstrip('_')
                else:
                    field = names.get(number)
                    value = next((mod[k] for k in ('intval_', 'boolval_', 'stringval_') if k in mod), None)
                if field:
                    events.append(dict(kind='props', id=oid, offset=offset, values={field: value}))
            if 'movetoxmp_' in update or 'movetoymp_' in update:
                events.append(dict(kind='move', id=oid, offset=offset,
                    x=update.get('movetoxmp_'), y=update.get('movetoymp_'), dt=update.get('movetodt_', 50)))
            if 'playsound_' in update:
                events.append(dict(kind='playsound', id=oid, offset=offset, **strip(update['playsound_'])))
        for key, value in message.items():
            if key != 'worldupdate_':
                events.append(dict(kind=key.rstrip('_'), **strip(value)))
        self.output.extend(sorted(events, key=lambda e: e.get('offset', 0)))
        return True


class FullRunWorker:
    def __init__(self, map_id, source_seed):
        if map_id not in (*MAPS, 'egy_run'):
            raise ValueError('Reference AI is not permitted for ' + map_id)
        if map_id == 'eff_run':
            install_eff_capture_policy()
        from localserver import pb_layout
        from localserver.maps.run_common.session import session_class
        self.cls = session_class(map_id)
        if map_id == 'egy_run':
            from localserver.maps.egy_run.run import EgyRun
            from localserver.maps.egy_run.scene import EgyRunPack
            from localserver.maps.egy_run.session import _initial_snapshot, _progress
            self.cls = SimpleNamespace(RUN_CLASS=EgyRun, PACK_CLASS=EgyRunPack,
                initial_snapshot=_initial_snapshot, apply_progress=_progress)
        self.run = self.cls.RUN_CLASS(self.cls.PACK_CLASS(), source_seed)
        self.bridge = Bridge()
        self.bridges = {}
        self.server = Transport(pb_layout.default_layouts())
        self.wrappers = {}
        self.role = 'entry'
        self.map_id = map_id
        self.sequence = 0

    def activate(self, role, reply=True, resume=True):
        if role not in self.run.pack.room_names:
            raise ValueError('Unknown room: ' + str(role))
        previous = self.role
        if self.map_id == 'sc_run' and previous != role and previous in self.wrappers:
            self.run.observe(self.run.room(previous))
        self.role, self.run.current = role, role
        self.bridge = self.bridges.setdefault(role, Bridge())
        instance = self.run.room(role)
        self.server.instance = instance
        if self.map_id == 'sc_run' and instance.runtime is not None and resume:
            self.cls.initial_snapshot(self.server, self.run, instance)
        if instance.runtime is None:
            self.cls.initial_snapshot(self.server, self.run, instance)
            wrapper = self.cls.__new__(self.cls) if self.map_id != 'egy_run' else SimpleNamespace()
            wrapper.run, wrapper.instance, wrapper.proxy = self.run, instance, self.server
            wrapper.channel, wrapper.bridge, wrapper.log = None, self.bridge, lambda *_: None
            options = SimpleNamespace(map=self.map_id, live_seed=instance.seed,
                room_roll_seed=instance.seed, bridge_port=0, player_type=1, worldid=1)
            if self.map_id == 'egy_run':
                if role in ('mid', 'boss'):
                    raise ValueError('EGY encounters must use Godot AI')
                from localserver.maps.run_common.actors import ActorSession
                from localserver.maps.egy_run.mechanics import ExplorationMechanics
                from localserver.maps.egy_run.presentation import Presentation
                instance.runtime = ActorSession(self.server, None, options, instance,
                    self.bridge, self.run.pack, map_id='egy_run',
                    enemies_factory=GodotEnemies, mechanics_factory=ExplorationMechanics,
                    presentation_factory=Presentation)
                wrapper.encounter_finished = lambda: False
            else:
                instance.runtime = wrapper.create_runtime(options, None)
                if self.map_id == 'sc_run' and instance.recipe['metadata'].get('encounter_kind') == 'patriarch':
                    # The native simulator personalizes the whole world's
                    # trapdoor terrain for one viewer. Our shared room uses
                    # per-player collision exceptions instead (reply below).
                    instance.runtime.personalize_delta = lambda document, worldid: document
            wrapper.current = instance.runtime
            self.wrappers[role] = wrapper
        self.cls.apply_progress(self.run, instance, emit=True)
        return self.reply(initial=True) if reply else None

    def set_players(self, rows):
        from localserver.live.bridge import PlayerState
        self.bridge.players = {int(p['objid']): PlayerState(**p) for p in rows}
        runtime = self.run.room(self.role).runtime
        # ActorSession needs PlayerState objects; encounter controllers take centers.
        from localserver.maps.run_common.actors import ActorSession
        if isinstance(runtime, ActorSession):
            runtime.players_provider = lambda: self.bridge.players
        else:
            runtime.players_provider = lambda: {
                (p.worldid, p.objid): dict(center=p.center(), alive=p.alive,
                    name=p.raw.get('name') or 'Player', life_id=p.raw.get('life_id', 0))
                for p in self.bridge.players.values() if p.alive}

    def step(self, command):
        role = command.get('role', self.role)
        if role != self.role:
            self.activate(role, reply=False, resume=False)
        instance = self.run.room(self.role)
        runtime = instance.runtime
        if self.map_id == 'egy_run':
            progress = command.get('progress', {})
            for colour, active in progress.get('activated', {}).items():
                if colour in self.run.activated:
                    self.run.activated[colour] = bool(active)
            self.run.mid_defeated = bool(progress.get('mid_defeated', self.run.mid_defeated))
            self.cls.apply_progress(self.run, instance, emit=True)
        self.set_players(command.get('players', []))
        for original in command.get('feedback', []):
            event = dict(original)
            if isinstance(event.get('player_id'), int):
                event['player_id'] = [2, event['player_id']]
            self.bridge.events.append(event)
        self.bridge.keys['interact'] = False
        mechanics = getattr(runtime, 'mechanics', None)
        if mechanics is not None and hasattr(mechanics, '_teleport_press'):
            for player in self.bridge.players.values():
                self.bridge.focus = player.objid
                mechanics._teleport_press(player)
        for interaction in command.get('interact', []):
            player = self.bridge.players.get(int(interaction.get('player', 0)))
            if mechanics is not None and player is not None:
                self.bridge.focus = player.objid
                self.bridge.keys['interact'] = True
                mechanics.interact(int(interaction['id']), player)
        self.bridge.focus = None
        dt = float(command.get('dt', 1 / 60))
        if not 0 <= dt <= .25:
            raise ValueError('Invalid simulation time slice')
        runtime.step(dt)
        wrapper = self.wrappers[self.role]
        if wrapper.encounter_finished() or instance.flags.get('encounter:' + self.role):
            self.run.mark_defeated(self.role)
        if self.map_id == 'sc_run':
            self.run.observe(instance)
            count = len(self.run.gens)
            for index in range(getattr(self.run, '_announced_gen_count', 0) + 1, count + 1):
                self.server.output.append(dict(kind='announcement', text=f'Gen{index} Offline'))
            self.run._announced_gen_count = count
            minutes = self.run.timer_notice()
            if minutes is not None:
                self.server.output.append(dict(kind='announcement',
                    text=f'Firing Sequence Completes in {minutes} Minutes'))
            age = self.run.collapse_age()
            if age is not None and not self.run.boss_entered:
                if not getattr(self.run, '_announced', False):
                    self.server.output.append(dict(kind='announcement', text='Firing Sequence Cancelled'))
                    self.run._announced = True
                level = min(20, int(age))
                if level > getattr(wrapper, '_shake_level', 0):
                    self.server.output.append(dict(kind='screenshake', magnitude=2 * level, duration=1000))
                    wrapper._shake_level = level
                if self.run.boss_due():
                    self.bridge.commands.append(dict(kind='sc_boss_warp'))
        self.cls.apply_progress(self.run, instance, emit=True)
        # SC progress updates are added after the child's commit, as in its
        # RunLiveSession._flush_progress. Do not leave them queued until a tick
        # that may belong to another room.
        if self.map_id == 'sc_run' and (runtime.batch.general or runtime.batch.objects or runtime.batch.extra):
            runtime.batch.dt = 0
            self.server._send_raw(None, 12, runtime.batch.encode())
            runtime.batch.clear()
        self.sequence += 1
        return self.reply()

    def reply(self, initial=False):
        instance = self.run.room(self.role)
        events, self.server.output = self.server.output, []
        commands, self.bridge.commands = self.bridge.commands, []
        if self.map_id == 'sc_run' and instance.recipe['metadata'].get('encounter_kind') == 'patriarch':
            controller = instance.runtime.controller
            selected = controller.selected
            commands.append(dict(kind='patriarch_platform', id=18,
                open=controller.state in ('dying', 'done'),
                player=selected[1] if isinstance(selected, tuple) else None))
        result = dict(ok=True, role=self.role, sequence=self.sequence, events=events,
            commands=commands, flags=instance.flags, defeated=list(self.run.defeated),
            completed=self.run.completed, status=instance.runtime.status())
        if self.map_id == 'sc_run':
            result['sc_progress'] = self.run.status()
            result['sc_progress']['boss_due'] = self.run.boss_due()
        if initial:
            result['objects'] = [[oid, strip(row['props'])]
                for (owner, oid), row in instance.snapshot.objects.items() if owner == 1]
        return result


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--archive', type=Path, required=True)
    parser.add_argument('--cache', type=Path, required=True)
    args = parser.parse_args()
    install_reference(args.archive, args.cache)
    worker = None
    for line in sys.stdin:
        try:
            command = json.loads(line)
            with contextlib.redirect_stdout(sys.stderr):
                op = command.get('op')
                if op == 'init_generation':
                    from run_generation import descriptor
                    worker = FullRunWorker(command['map'], int(command['seed']))
                    result = dict(ok=True, descriptor=descriptor(worker), generated_roles=list(worker.run.rooms))
                elif op == 'generate_room':
                    from run_generation import generate_room
                    result = dict(ok=True, role=command['role'], recipe=generate_room(worker, command['role']),
                                  generated_roles=list(worker.run.rooms))
                elif op == 'init':
                    worker = FullRunWorker(command['map'], int(command['seed']))
                    result = worker.activate(command.get('role', 'entry'))
                elif op == 'activate':
                    result = worker.activate(command['role'])
                elif op == 'step':
                    result = worker.step(command)
                elif op == 'quit':
                    return
                else:
                    raise ValueError('Unknown worker operation')
            print(json.dumps(result, separators=(',', ':'), allow_nan=False), flush=True)
        except Exception:
            print(json.dumps(dict(ok=False, error=traceback.format_exc())), flush=True)


if __name__ == '__main__':
    main()
