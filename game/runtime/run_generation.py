"""Lazy room generation from the shipped reference packs; normalization matches the exporter."""
import base64
import copy


def strip(value):
    if isinstance(value, dict):
        return {str(k).rstrip('_'): strip(v) for k, v in value.items()}
    if isinstance(value, (list, tuple)):
        return [strip(v) for v in value]
    return value


def world_document(map_id, recipe):
    world = recipe["world"]
    props = dict(world.get("worldprops_") or {})
    decoration = props.pop("decoration_", {})
    return {"map": map_id, "props": readable(strip(props)), "decoration": readable(strip(decoration)),
            "spawn": int(recipe["metadata"]["spawn_marker_id"]),
            "objects": [[int(oid), strip(p)] for oid, p in sorted(recipe["objects"].items())]}

def readable(value):
    # Some pack generators preserve raw protobuf string wrappers in scenery.
    # The regular exporter decoded these already; generated recipes may not.
    if isinstance(value, dict):
        if set(value) == {'raw'}:
            return base64.b64decode(value['raw']).decode('utf-8')
        return {key: readable(item) for key, item in value.items()}
    if isinstance(value, list):
        return [readable(item) for item in value]
    return value

def runtime_terrain_ids(runtime, recipe):
    terrain = {int(oid) for oid, p in recipe['objects'].items() if p.get('terraintype') in (1, 2)}
    result = set()
    seen = set()
    def visit(value):
        if not isinstance(value, (dict, list, tuple, set)) or id(value) in seen:
            return
        seen.add(id(value))
        if isinstance(value, dict):
            for key, child in value.items():
                if str(key).isdigit() and int(key) in terrain:
                    result.add(int(key))
                if (str(key).endswith('_id') or key in ('objid', 'id')) and isinstance(child, int) and child in terrain:
                    result.add(child)
                visit(child)
        else:
            for child in value:
                if isinstance(child, int) and child in terrain:
                    result.add(child)
                visit(child)
    for owner in (getattr(runtime, 'enemies', None), getattr(runtime, 'mechanics', None)):
        if owner is not None:
            for key, value in vars(owner).items():
                if key not in ('host', 'pack', 'recipe', 'templates'):
                    visit(value)
    controller = getattr(runtime, 'controller', None)
    if controller is not None:
        for key, value in vars(controller).items():
            if key not in ('pack', 'rng', 'players'):
                visit(value)
    scene = getattr(getattr(runtime, 'pack', None), 'scene', {})
    for key, value in scene.items():
        if key != 'inventory':
            if str(key).endswith('_id') and isinstance(value, int) and value in terrain:
                result.add(value)
            visit(value)
    return sorted(result)

def descriptor(worker):
    # Planning a typed route chooses each numbered slot's permitted kind,
    # without constructing any room recipe or starting its enemies.
    roles = list(worker.run.pack.room_names)
    pack = worker.run.pack
    route = getattr(pack, 'plan', None)
    if worker.map_id == 'sc_run':
        # SC plans eagerly prepare all authored rooms. Do not embed the
        # complete bank again in every network room descriptor.
        route = {k: v for k, v in route.items() if k != 'rooms'}
    return dict(schema=2, map=worker.map_id, generation="lazy-source-v1",
                seed=worker.run.seed, roles=roles,
                typed_route=route,
                dynamic_templates=strip(pack.dynamic_templates))


def generate_room(worker, role):
    if role not in worker.run.pack.room_names:
        raise ValueError("Unknown numbered room: " + role)
    instance = worker.run.room(role)
    recipe = instance.recipe
    compiled = copy.deepcopy({k: v for k, v in recipe.items() if k not in ("world", "objects")})
    compiled.update(world=world_document(worker.map_id, recipe), source_seed=instance.seed)
    if worker.map_id == 'sc_run':
        # Source arrivals retain native feet and avoid the narrower purple
        # door trigger. Use our standard 20x40 logical player footprint.
        for entry in compiled.get('entries', {}):
            point = worker.cls.entry_position(worker.run, role, entry, 10240, 20480)
            compiled['entries'][entry] = list(point)
        compiled['metadata']['spawn_footprint_mp'] = [10240, 20480]
    if worker.map_id != "egy_run" or role not in ("mid", "boss"):
        worker.activate(role)
        compiled["dynamic_ids"] = runtime_terrain_ids(instance.runtime, recipe)
    else:
        compiled["dynamic_ids"] = []
    return compiled
