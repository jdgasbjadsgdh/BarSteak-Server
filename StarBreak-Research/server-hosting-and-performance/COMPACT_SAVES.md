# Compact saves

USER-REQUESTED (2026-11-09): saves small enough to keep in browser cookies,
for a future web/hosted version, losslessly and with the older saves still
loading.

Both saves are now written as **one line of cookie-safe text** that fits a
single cookie value (≤ 3,800 characters) for every real and realistic save:

| Save | Prefix | Code | File |
|---|---|---|---|
| Godot game save (`PlayerStats`) | `BS2-` | `game/scripts/compact_save.gd` | `user://barsteak_save.sav` |
| Save codes (`/savecode`) | `BS2-` | same (character only, no settings) | — |
| Native-client server profile (`StarBreakServer`) | `BN1-` | `native/src/compact_save.{h,cpp}` | `server-profile.sav` next to the `--profile=…json` path |

## Sizes

Measured 2026-11-09 by `tools/compact_save_verify.tscn` (copies of the
owner's saves; nothing live was read or written). "Before" is the JSON file;
`BS1-` is the earlier save-code format (gzip JSON, base64).

| Save | JSON before | `BS1-` | **Compact** | Cookies |
|---|---:|---:|---:|---:|
| Owner's Godot save (full, with settings and bindings) | 14,257 B on disk (9,034 minified) | 2,636 | **967** | 1 |
| Owner's Godot save as a save code (no settings) | 6,737 | 1,708 | **648** | 1 |
| `res://data/starting_profile.json` | 5,777 | 1,536 | **606** | 1 |
| Stock test kit (full / save code) | 3,886 / 1,741 | 1,568 / 640 | **508 / 159** | 1 |
| **Worst-case Godot save** (full) | 14,759 | 5,044 | **2,944** | 1 |
| Worst-case Godot save as a save code | 11,725 | 3,488 | **2,054** | 1 |
| Owner's server profile | 7,498 | 1,768 | **1,074** | 1 |
| **Full server profile, real item kinds** | 18,247 | 3,968 | **2,812** | 1 |
| Server profile, random boosts (pessimistic bound) | 22,603 | 5,432 | 3,823 | 2 |

Worst-case Godot save: every shell with six equipped and eight carried items,
the eight Home chests full (48), every item with the most modifiers it takes
(valid random rolls through `Items.create_item`), every mission, 60 key zones,
60 depository pillars, all 49 bindings set in all three columns, a 30-character
Unicode name.

Full server profile: four shells × (6 + 8) items, 48 stash items, a Spark's
saved fallen shell (a fifth full loadout), 60 key zones, totals and every
mission. "Real item kinds" draws each item from the type/stat combinations
of the owner's profile and the bundled class players, values among those
seen. "Random boosts" gives every item a random type and five random stats
with random values — no real item is that irregular — and is the one case
that needs two cookies (see below).

## Format

```
text   = prefix + base64url( revision byte + zlib( packed value ) )   (no "=" padding)
```

`packed` is a tagged binary of a JSON-like value. Each value starts with one tag byte:

| Tag | Value |
|---|---|
| `00` / `01` / `02` | null / false / true |
| `03` | int: zigzag varint (any int64) |
| `04` | float with an integral value (\|x\| ≤ 2⁵³, not −0.0): zigzag varint |
| `05` | float: IEEE 754 double, little-endian (NaN, ±inf, −0.0, fractions) |
| `06` | table string: varint (index − 128) |
| `07` | other string: varint byte length + UTF-8 |
| `08` | array: varint count + values |
| `09` | dictionary: varint count + key/value pairs (keys are values: int keys survive) |
| `0A` | record: varint shape, varint field mask, the present fields' values in shape order |
| `0B` | array of records: varint shape, varint count, per row varint `0` (null) or `mask·2+1`, values |
| `10`–`7F` | the ints −16 … 95 |
| `80`–`FF` | table strings 0 … 127 |

Each codec has a frozen **table**: strings (keys, item ids, modifier names,
shell names, missions, …; the most frequent 128 cost one byte) and record
**shapes** (field lists such as `["id", "mods"]` or the 20 `charprops`
fields). A Dictionary whose keys are all fields of a shape is written as the
first such shape's number, a bit mask and the values, without its keys.
Anything not in the table is written out in full, so new keys, items and
fields still save; they just cost more until added to the table.

- **Lossless**: `decode(encode(x))` returns `x` with types intact (an int
  stays an int, a whole float a float, −0.0 and NaN too). As with JSON, a
  StringName comes back as a String and a packed array as an Array.
  Dictionary key order is not kept for records (Godot compares Dictionaries
  without order; the JSON saves were written with sorted keys).
- **Integrity**: zlib's Adler-32 and a strict parser (every count bounded by
  the bytes left, every byte used, UTF-8 checked, nesting ≤ 64) refuse
  damaged, cut-off or mixed text. Writers also decode what they wrote and fall
  back to JSON if it would not read back as the same save.
- **Versioning**: the byte after the prefix is the table revision. Tables are
  **append-only** — never reorder, remove or edit a string or shape; append,
  then raise `SAVE_FORMAT` (GDScript) / `PROFILE_FORMAT` (C++). A reader
  accepts every revision up to its own and refuses newer ones. A change to the
  tags themselves would need a new prefix (`BS3-`, `BN2-`).
- Both implementations write **identical text** for the same value and table
  (checked by the verify tool in both directions, with both tables).

## Files and migration

- `PlayerStats.save_game` writes the compact save to `user://barsteak_save.sav`
  (test runs: `barsteak_save.test.sav`). `load_game` reads the `.sav`, else
  the earlier `barsteak_save.json`, which is **never rewritten** and stays as
  the pre-migration backup. A damaged `.sav` falls back to the JSON. `/reset`
  (`delete_save`) removes both.
- The native server (`--profile=…/server-profile.json`) reads
  `server-profile.sav`, else the JSON; the first save after a change writes the
  `.sav` (the JSON is left alone). A damaged `.sav` stops the server from
  starting ("Could not read local profile: …") rather than overwriting it, as a
  damaged JSON did before.
- Downgrading: an older build reads only the JSON, i.e. the save as it was
  when this build first migrated it. Delete the `.sav` to go back to the JSON
  on purpose.
- `tools/bake_starting_profile.gd` reads the save through `CompactSave.read_save`.
- `user://server_eschaton.json` (`EschatonState`, the server's pillar counts,
  a few dozen bytes) is server-side world state, not a player save, and is
  unchanged.

## Export and import (the cookie string)

GDScript (`const CompactSave := preload("res://scripts/compact_save.gd")`):

```gdscript
var text := CompactSave.encode_save(PlayerStats.save_data())   # full save; save_data(false): no settings
var data: Variant = CompactSave.decode_save(text)              # Dictionary, or a String saying why not
PlayerStats.apply_save_data(data, true)                        # as load_game does
var file_data: Variant = CompactSave.read_save(PlayerStats.save_path())  # .sav, else old JSON
CompactSave.parse_save_text(text)                              # either format → Dictionary or null
```

`/savecode` and `/loadcode` use the same codec (`scripts/save_code.gd`); the
earlier `BS1-` codes still load and the chat box accepts both prefixes.

Native profile (from GDScript, static on `StarBreakServer`):

```gdscript
var t: Dictionary = StarBreakServer.compact_profile_table()   # {prefix, format, strings, shapes}
StarBreakServer.compact_encode(document, t.prefix, t.strings, t.shapes, t.format)  # -> "BN1-…"
StarBreakServer.compact_decode(text, t.prefix, t.strings, t.shapes, t.format)      # {value} / {error}
StarBreakServer.read_profile(path)           # {value, path} / {error} / {}
StarBreakServer.write_profile(path, document) # "" or the error
```

In C++: `compact::encode/decode(value, prefix, table)`,
`compact::profile_table()`, `compact::read_profile/write_profile(path, …)`.

### Cookies

No cookie backend is built yet. When there is one:

- Store the text as the cookie value as is: base64url and `-` need no
  escaping (`encodeURIComponent` leaves them alone). Budget: 3,800 characters
  per value (`CompactSave.COOKIE_CHARS`, as `scripts/cookie_preferences.gd`),
  under the 4,096 bytes browsers allow for a cookie's name and value.
- `CompactSave.to_cookies(text)` returns `[text]` when it fits (every real save
  above), else up to `MAX_COOKIES` = 4 parts `"<n><count><piece>"` (e.g.
  `12BS2-…`, `22…`). `from_cookies(values)` joins them in any order and returns
  `""` when a part is missing, repeated or from another split; parts of two
  different saves join into text whose Adler-32 fails, so a half-updated set
  never loads. Write all parts, then delete stale higher-numbered ones
  (names such as `__Host-barsteak_save_1` … `_4`; same attributes as the
  preferences cookie in `web/shell.html`).
- Settings and bindings make up about a third of a full Godot save; the
  username/controls are already in their own cookie (`BP1-`,
  `scripts/cookie_preferences.gd`), so a cookie save can store
  `save_data(false)` (the save-code form) and keep settings device-local.

## Checks

```
godot --headless --path game res://tools/compact_save_verify.tscn -- --saves=<folder with COPIES> [--report=sizes.json]
```

218 checks (2026-11-09; 164 when the C++ part is skipped): edge values and types, every cut-off length and
changed characters refused, malformed binaries, cookie split/join, the size
table above, the owner's JSON save and its compact form loading the same
player, the worst cases being saves this build reads, `.sav`/JSON file
handling and migration, `PlayerStats` save/load/reset, GDScript ⇄ C++
identical text and exact decoding for both tables, `read_profile` /
`write_profile`, and `StarBreakServer.start` from a JSON profile, from a
compact one, and refusing a damaged one. The C++ checks run when the loaded
library has `StarBreakServer.compact_encode` (they are skipped with an older
`game/bin` build).

Updated suites (all pass): `save_code_verify` (229, incl. `BS1-` codes still
loading), `persistence_verify` (54), `fabricator_verify` (40),
`cookie_preferences_verify` (35), `chat_paste_verify`, `chat_capture_verify`,
`mission_completion_verify`.
