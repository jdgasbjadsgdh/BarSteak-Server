# StarBreak research, by topic

Everything BarSteak learned while rebuilding StarBreak: measurements from the
original game, captures, decompiled behaviour and design notes. Copied from
`research/docs` and `research/scripts_commented` (2026-11-22) and sorted by topic.
Links inside the documents still use their old `research/docs/...` paths; the
table at the bottom maps each old path to its new place.

## Topics

- `00-start-here/` (6)
- `art-and-file-formats/` (2)
- `chat-social-and-admin/` (4)
- `clients-web-and-installers/` (15)
- `combat-movement-and-enemies/` (16)
- `cpp-port/` (4)
- `decompiled-scripts-annotated/` (1)
- `eschaton-hub-and-home/` (14)
- `items-loot-and-shops/` (28)
- `missions/all-runs/` (8)
- `missions/derelict/` (7)
- `missions/fire-basin/` (8)
- `missions/fire-forest/` (5)
- `missions/fungus-cave/` (2)
- `missions/graveyard/` (17)
- `missions/lab/` (3)
- `missions/star-cathedral/` (11)
- `missions/strands/` (1)
- `missions/underground-bunker/` (1)
- `missions/vanquished/` (2)
- `networking-and-protocol/` (13)
- `reference-data/` (2)
- `server-hosting-and-performance/` (10)

## Old path -> new path

| was | now |
|---|---|
| `research/docs/ANIMATION_GUIDE.md` | `combat-movement-and-enemies/ANIMATION_GUIDE.md` |
| `research/docs/ARBLAST_LINE.md` | `combat-movement-and-enemies/ARBLAST_LINE.md` |
| `research/docs/BLAST_CAPTURE.md` | `combat-movement-and-enemies/BLAST_CAPTURE.md` |
| `research/docs/BLAST_INTERACT.md` | `combat-movement-and-enemies/BLAST_INTERACT.md` |
| `research/docs/BOSS_DROPS.md` | `items-loot-and-shops/BOSS_DROPS.md` |
| `research/docs/BPB_AND_TEXTURES.md` | `art-and-file-formats/BPB_AND_TEXTURES.md` |
| `research/docs/BPB_FORMAT.md` | `art-and-file-formats/BPB_FORMAT.md` |
| `research/docs/CALLOUT_TRACKER.md` | `chat-social-and-admin/CALLOUT_TRACKER.md` |
| `research/docs/CHAT_ADMIN_COMMANDS.md` | `chat-social-and-admin/CHAT_ADMIN_COMMANDS.md` |
| `research/docs/CHAT_AND_FACTIONS.md` | `chat-social-and-admin/CHAT_AND_FACTIONS.md` |
| `research/docs/CHAT_CAPTURE.md` | `chat-social-and-admin/CHAT_CAPTURE.md` |
| `research/docs/CHEST_PER_PLAYER_2026-11-21.md` | `items-loot-and-shops/CHEST_PER_PLAYER_2026-11-21.md` |
| `research/docs/CLIENT_HIT_AUTHORITY.md` | `combat-movement-and-enemies/CLIENT_HIT_AUTHORITY.md` |
| `research/docs/CLIENT_UPDATES.md` | `clients-web-and-installers/CLIENT_UPDATES.md` |
| `research/docs/CLIP_MEASUREMENTS_2026_08_20.md` | `combat-movement-and-enemies/CLIP_MEASUREMENTS_2026_08_20.md` |
| `research/docs/CLUSTER_POOLS.md` | `items-loot-and-shops/CLUSTER_POOLS.md` |
| `research/docs/COMPACT_SAVES.md` | `server-hosting-and-performance/COMPACT_SAVES.md` |
| `research/docs/CURRENCY.md` | `items-loot-and-shops/CURRENCY.md` |
| `research/docs/DAMAGE_NUMBER_CAPTURE.md` | `combat-movement-and-enemies/DAMAGE_NUMBER_CAPTURE.md` |
| `research/docs/DEDICATED_SERVER.md` | `server-hosting-and-performance/DEDICATED_SERVER.md` |
| `research/docs/DERELICT_ART_PASS_V3.md` | `missions/derelict/DERELICT_ART_PASS_V3.md` |
| `research/docs/DERELICT_COMBAT_V6.md` | `missions/derelict/DERELICT_COMBAT_V6.md` |
| `research/docs/DERELICT_COMBAT_V7.md` | `missions/derelict/DERELICT_COMBAT_V7.md` |
| `research/docs/DERELICT_DESIGN.md` | `missions/derelict/DERELICT_DESIGN.md` |
| `research/docs/DERELICT_GRAYBOX.md` | `missions/derelict/DERELICT_GRAYBOX.md` |
| `research/docs/DERELICT_PORTAL.md` | `missions/derelict/DERELICT_PORTAL.md` |
| `research/docs/DERELICT_SECURITY_V5.md` | `missions/derelict/DERELICT_SECURITY_V5.md` |
| `research/docs/DOOR_PROMPTS_2026-11-21.md` | `eschaton-hub-and-home/DOOR_PROMPTS_2026-11-21.md` |
| `research/docs/DUPLICATE_MODIFIERS.md` | `items-loot-and-shops/DUPLICATE_MODIFIERS.md` |
| `research/docs/DUSKWING_ITEMS_CAPTURE.md` | `items-loot-and-shops/DUSKWING_ITEMS_CAPTURE.md` |
| `research/docs/EDGE_CULLING_2026-11-13.md` | `networking-and-protocol/EDGE_CULLING_2026-11-13.md` |
| `research/docs/EFB_AI_2026-11-11.md` | `missions/fire-basin/EFB_AI_2026-11-11.md` |
| `research/docs/EFB_CAPTURE_FINDINGS.md` | `missions/fire-basin/EFB_CAPTURE_FINDINGS.md` |
| `research/docs/EFB_ENEMY_FIXES_2026-11-09.md` | `missions/fire-basin/EFB_ENEMY_FIXES_2026-11-09.md` |
| `research/docs/EFB_PROCEDURAL_2026-11-11.md` | `missions/fire-basin/EFB_PROCEDURAL_2026-11-11.md` |
| `research/docs/EFB_PROCEDURAL_2026-11-12_FIXES.md` | `missions/fire-basin/EFB_PROCEDURAL_2026-11-12_FIXES.md` |
| `research/docs/EFB_RETAIL_FLOORS.md` | `missions/fire-basin/EFB_RETAIL_FLOORS.md` |
| `research/docs/EFC_BOSS_FLIES_2026-11-13.md` | `missions/fungus-cave/EFC_BOSS_FLIES_2026-11-13.md` |
| `research/docs/EFF_CAPTURE_FINDINGS.md` | `missions/fire-forest/EFF_CAPTURE_FINDINGS.md` |
| `research/docs/EFF_ENEMY_BEHAVIOUR.md` | `missions/fire-forest/EFF_ENEMY_BEHAVIOUR.md` |
| `research/docs/EFF_MAC_CAPTURE.md` | `missions/fire-forest/EFF_MAC_CAPTURE.md` |
| `research/docs/EFF_ROOM_TRANSITION_FIXES.md` | `missions/fire-forest/EFF_ROOM_TRANSITION_FIXES.md` |
| `research/docs/EGY_20HZ.md` | `missions/graveyard/EGY_20HZ.md` |
| `research/docs/EGY_AI_CAPTURE.md` | `missions/graveyard/EGY_AI_CAPTURE.md` |
| `research/docs/EGY_BOSS_MEASURED.md` | `missions/graveyard/EGY_BOSS_MEASURED.md` |
| `research/docs/EGY_DRONE_BEHAVIOUR.md` | `missions/graveyard/EGY_DRONE_BEHAVIOUR.md` |
| `research/docs/EGY_DRONE_NOTES.md` | `missions/graveyard/EGY_DRONE_NOTES.md` |
| `research/docs/EGY_HANDBOOK.md` | `missions/graveyard/EGY_HANDBOOK.md` |
| `research/docs/EGY_LIZARD_BEHAVIOUR.md` | `missions/graveyard/EGY_LIZARD_BEHAVIOUR.md` |
| `research/docs/EGY_LIZARD_NOTES.md` | `missions/graveyard/EGY_LIZARD_NOTES.md` |
| `research/docs/EGY_RECORDER.md` | `missions/graveyard/EGY_RECORDER.md` |
| `research/docs/EGY_RUN_CPP_PORT.md` | `missions/graveyard/EGY_RUN_CPP_PORT.md` |
| `research/docs/EGY_SHIP_BEHAVIOUR.md` | `missions/graveyard/EGY_SHIP_BEHAVIOUR.md` |
| `research/docs/EGY_SHIP_NOTES.md` | `missions/graveyard/EGY_SHIP_NOTES.md` |
| `research/docs/EGY_TRIAL_FINDINGS.md` | `missions/graveyard/EGY_TRIAL_FINDINGS.md` |
| `research/docs/ESCHATON_CAPTURE.md` | `eschaton-hub-and-home/ESCHATON_CAPTURE.md` |
| `research/docs/ESCHATON_DUMMY.md` | `eschaton-hub-and-home/ESCHATON_DUMMY.md` |
| `research/docs/ESCHATON_LODGE.md` | `eschaton-hub-and-home/ESCHATON_LODGE.md` |
| `research/docs/ESCHATON_PORTAL_LAYOUT.md` | `eschaton-hub-and-home/ESCHATON_PORTAL_LAYOUT.md` |
| `research/docs/ESCHATON_WALKERS.md` | `eschaton-hub-and-home/ESCHATON_WALKERS.md` |
| `research/docs/ESCHATON_WINGS.md` | `eschaton-hub-and-home/ESCHATON_WINGS.md` |
| `research/docs/ESC_RUN_2026-11-10.md` | `missions/star-cathedral/ESC_RUN_2026-11-10.md` |
| `research/docs/ETL_MID_POPULATION_2026-11-12.md` | `missions/lab/ETL_MID_POPULATION_2026-11-12.md` |
| `research/docs/ETL_RETAIL_MECHANICS_2026-11-21.md` | `missions/lab/ETL_RETAIL_MECHANICS_2026-11-21.md` |
| `research/docs/EVQ_RUN_2026-11-13.md` | `missions/vanquished/EVQ_RUN_2026-11-13.md` |
| `research/docs/EXPORT_KEY_ASSEMBLY.md` | `items-loot-and-shops/EXPORT_KEY_ASSEMBLY.md` |
| `research/docs/FABRICATOR.md` | `items-loot-and-shops/FABRICATOR.md` |
| `research/docs/FABRICATOR_NATIVE_FINDINGS.md` | `items-loot-and-shops/FABRICATOR_NATIVE_FINDINGS.md` |
| `research/docs/FACTION_PORTAL.md` | `eschaton-hub-and-home/FACTION_PORTAL.md` |
| `research/docs/FB_RUN_2026-11-11.md` | `missions/fire-basin/FB_RUN_2026-11-11.md` |
| `research/docs/FB_RUN_2026-11-21.md` | `missions/fire-basin/FB_RUN_2026-11-21.md` |
| `research/docs/FC_RUN_2026-11-21.md` | `missions/fungus-cave/FC_RUN_2026-11-21.md` |
| `research/docs/FF_RUN_2026-11-21.md` | `missions/fire-forest/FF_RUN_2026-11-21.md` |
| `research/docs/FRAME_CAP.md` | `networking-and-protocol/FRAME_CAP.md` |
| `research/docs/FULL_MAP_PORT.md` | `cpp-port/FULL_MAP_PORT.md` |
| `research/docs/FULL_RUN_IMPROVEMENTS_2026-11-09.md` | `missions/all-runs/FULL_RUN_IMPROVEMENTS_2026-11-09.md` |
| `research/docs/FULL_RUN_NATIVE_PORT.md` | `cpp-port/FULL_RUN_NATIVE_PORT.md` |
| `research/docs/GDSCRIPT_TO_CPP.md` | `cpp-port/GDSCRIPT_TO_CPP.md` |
| `research/docs/GY_CAPTURE.md` | `missions/graveyard/GY_CAPTURE.md` |
| `research/docs/GY_RUN_2026-11-21.md` | `missions/graveyard/GY_RUN_2026-11-21.md` |
| `research/docs/HAT_SHOP.md` | `items-loot-and-shops/HAT_SHOP.md` |
| `research/docs/HIVE_RECORDER.md` | `missions/graveyard/HIVE_RECORDER.md` |
| `research/docs/HOME_WING.md` | `eschaton-hub-and-home/HOME_WING.md` |
| `research/docs/HP_OBJECT_CAP_2026-11-13.md` | `combat-movement-and-enemies/HP_OBJECT_CAP_2026-11-13.md` |
| `research/docs/HUD_HIVE_WEB_FOLLOWUP.md` | `clients-web-and-installers/HUD_HIVE_WEB_FOLLOWUP.md` |
| `research/docs/INVENTORY_UI.md` | `clients-web-and-installers/INVENTORY_UI.md` |
| `research/docs/IRONCLAD_CAPTURE.md` | `combat-movement-and-enemies/IRONCLAD_CAPTURE.md` |
| `research/docs/IRONCLAD_RESEARCH.md` | `combat-movement-and-enemies/IRONCLAD_RESEARCH.md` |
| `research/docs/IRONCLAD_SWAP_DIAGNOSTIC.md` | `combat-movement-and-enemies/IRONCLAD_SWAP_DIAGNOSTIC.md` |
| `research/docs/ITEM_FLOW_INVESTIGATION.md` | `items-loot-and-shops/ITEM_FLOW_INVESTIGATION.md` |
| `research/docs/ITEM_GROUND_ART.md` | `items-loot-and-shops/ITEM_GROUND_ART.md` |
| `research/docs/ITEM_INVENTORY_2026-11-11.md` | `items-loot-and-shops/ITEM_INVENTORY_2026-11-11.md` |
| `research/docs/KEY_DEPOSITORY.md` | `eschaton-hub-and-home/KEY_DEPOSITORY.md` |
| `research/docs/KEY_MASTER.md` | `eschaton-hub-and-home/KEY_MASTER.md` |
| `research/docs/KILL_DROPS_2026-11-21.md` | `items-loot-and-shops/KILL_DROPS_2026-11-21.md` |
| `research/docs/LIVE_PARITY_PLAN.md` | `server-hosting-and-performance/LIVE_PARITY_PLAN.md` |
| `research/docs/LIVE_PARITY_REPORT.md` | `server-hosting-and-performance/LIVE_PARITY_REPORT.md` |
| `research/docs/LOOT_PRESS.md` | `items-loot-and-shops/LOOT_PRESS.md` |
| `research/docs/MAC_INSTALLER.md` | `clients-web-and-installers/MAC_INSTALLER.md` |
| `research/docs/MAPWORK_COMPARISON.md` | `00-start-here/MAPWORK_COMPARISON.md` |
| `research/docs/MEASUREMENTS.md` | `00-start-here/MEASUREMENTS.md` |
| `research/docs/MECHANIZED_MACRON.md` | `items-loot-and-shops/MECHANIZED_MACRON.md` |
| `research/docs/MISSION_DROPS.md` | `items-loot-and-shops/MISSION_DROPS.md` |
| `research/docs/MISSION_INSTANCES.md` | `missions/all-runs/MISSION_INSTANCES.md` |
| `research/docs/MOVEMENT_CAPTURE.md` | `combat-movement-and-enemies/MOVEMENT_CAPTURE.md` |
| `research/docs/MULTIPLAYER_BOTS.md` | `networking-and-protocol/MULTIPLAYER_BOTS.md` |
| `research/docs/NATIVE_CLIENT_CONTINUATION_PROMPT_2026-11-08.md` | `clients-web-and-installers/NATIVE_CLIENT_CONTINUATION_PROMPT_2026-11-08.md` |
| `research/docs/NATIVE_CLIENT_STATUS_2026-11-09.md` | `clients-web-and-installers/NATIVE_CLIENT_STATUS_2026-11-09.md` |
| `research/docs/NEEDLEBOW_KULBEDA.md` | `items-loot-and-shops/NEEDLEBOW_KULBEDA.md` |
| `research/docs/NET_SMOOTHNESS.md` | `networking-and-protocol/NET_SMOOTHNESS.md` |
| `research/docs/NEW_ITEMS_2026-11-11.md` | `items-loot-and-shops/NEW_ITEMS_2026-11-11.md` |
| `research/docs/ORACLE_HOSTING.md` | `server-hosting-and-performance/ORACLE_HOSTING.md` |
| `research/docs/ORIGINAL_CLIENT_SERVER.md` | `networking-and-protocol/ORIGINAL_CLIENT_SERVER.md` |
| `research/docs/PARSER_FIX.md` | `networking-and-protocol/PARSER_FIX.md` |
| `research/docs/PERFORMANCE.md` | `server-hosting-and-performance/PERFORMANCE.md` |
| `research/docs/PERFORMANCE_PROFILE_2026-11-09.md` | `server-hosting-and-performance/PERFORMANCE_PROFILE_2026-11-09.md` |
| `research/docs/PLUGIN_LIMITS_REAL_STARBREAK.md` | `networking-and-protocol/PLUGIN_LIMITS_REAL_STARBREAK.md` |
| `research/docs/POLYCHROME_SKEIN.md` | `items-loot-and-shops/POLYCHROME_SKEIN.md` |
| `research/docs/PORTAL_ROTATION.md` | `eschaton-hub-and-home/PORTAL_ROTATION.md` |
| `research/docs/PRESS_TOUCH_2026-11-21.md` | `combat-movement-and-enemies/PRESS_TOUCH_2026-11-21.md` |
| `research/docs/PROXY_CAPTURE.md` | `networking-and-protocol/PROXY_CAPTURE.md` |
| `research/docs/QUAESTOR_CAPTURE.md` | `items-loot-and-shops/QUAESTOR_CAPTURE.md` |
| `research/docs/R4_GEAR.md` | `items-loot-and-shops/R4_GEAR.md` |
| `research/docs/REDUNDANCY_AUDIT.md` | `cpp-port/REDUNDANCY_AUDIT.md` |
| `research/docs/REGULAR_MISSIONS_20HZ.md` | `missions/all-runs/REGULAR_MISSIONS_20HZ.md` |
| `research/docs/RELOG_PERSISTENCE.md` | `networking-and-protocol/RELOG_PERSISTENCE.md` |
| `research/docs/RESIDUAL_WARP.md` | `combat-movement-and-enemies/RESIDUAL_WARP.md` |
| `research/docs/RESUME_HERE.md` | `00-start-here/RESUME_HERE.md` |
| `research/docs/ROOM_BUILD_TIME.md` | `missions/all-runs/ROOM_BUILD_TIME.md` |
| `research/docs/ROOM_PROCESSES_DESIGN.md` | `missions/all-runs/ROOM_PROCESSES_DESIGN.md` |
| `research/docs/RUN_SEEDS_2026-11-16.md` | `missions/all-runs/RUN_SEEDS_2026-11-16.md` |
| `research/docs/SANTA_SHOP.md` | `items-loot-and-shops/SANTA_SHOP.md` |
| `research/docs/SAVES.md` | `server-hosting-and-performance/SAVES.md` |
| `research/docs/SBPE_CAMERA_AND_PICKUPS.md` | `networking-and-protocol/SBPE_CAMERA_AND_PICKUPS.md` |
| `research/docs/SBPE_CLIENT_MODEL.md` | `networking-and-protocol/SBPE_CLIENT_MODEL.md` |
| `research/docs/SBPE_SIMULATOR_GUARD.md` | `networking-and-protocol/SBPE_SIMULATOR_GUARD.md` |
| `research/docs/SC_ARENA_20HZ.md` | `missions/star-cathedral/SC_ARENA_20HZ.md` |
| `research/docs/SC_BOSS.md` | `missions/star-cathedral/SC_BOSS.md` |
| `research/docs/SC_BOSS_FINAL_LINE_2026-11-13.md` | `missions/star-cathedral/SC_BOSS_FINAL_LINE_2026-11-13.md` |
| `research/docs/SC_BOSS_MEASURED.md` | `missions/star-cathedral/SC_BOSS_MEASURED.md` |
| `research/docs/SC_BOSS_RECORDER.md` | `missions/star-cathedral/SC_BOSS_RECORDER.md` |
| `research/docs/SC_BOSS_VIDEO_2026-11-09.md` | `missions/star-cathedral/SC_BOSS_VIDEO_2026-11-09.md` |
| `research/docs/SC_REFERENCE_PARITY.md` | `missions/star-cathedral/SC_REFERENCE_PARITY.md` |
| `research/docs/SC_RUN_LAYOUT_2026-11-10.md` | `missions/star-cathedral/SC_RUN_LAYOUT_2026-11-10.md` |
| `research/docs/SC_SERVER_LAG.md` | `missions/star-cathedral/SC_SERVER_LAG.md` |
| `research/docs/SC_THREE_DOOR_2026-11-12.md` | `missions/star-cathedral/SC_THREE_DOOR_2026-11-12.md` |
| `research/docs/SECRETS_2026-11-21.md` | `missions/all-runs/SECRETS_2026-11-21.md` |
| `research/docs/SERVER_FRAME_PERF.md` | `server-hosting-and-performance/SERVER_FRAME_PERF.md` |
| `research/docs/SERVER_RUNTIME_LAG.md` | `server-hosting-and-performance/SERVER_RUNTIME_LAG.md` |
| `research/docs/SETTINGS_MENU_CAPTURE.md` | `clients-web-and-installers/SETTINGS_MENU_CAPTURE.md` |
| `research/docs/SHOTGUN_BLAST_RECONSTRUCTION.md` | `combat-movement-and-enemies/SHOTGUN_BLAST_RECONSTRUCTION.md` |
| `research/docs/SKIN_SHOP.md` | `items-loot-and-shops/SKIN_SHOP.md` |
| `research/docs/BARSTEAK_HANDOFF.md` | `00-start-here/BARSTEAK_HANDOFF.md` |
| `research/docs/START_NEW_CONVERSATION_PROMPT.md` | `00-start-here/START_NEW_CONVERSATION_PROMPT.md` |
| `research/docs/ST_RUN_2026-11-21.md` | `missions/strands/ST_RUN_2026-11-21.md` |
| `research/docs/SUPERIOR_IMPLANTS.md` | `items-loot-and-shops/SUPERIOR_IMPLANTS.md` |
| `research/docs/SUPERIOR_IMPLANT_TEXTURES_2026-11-11.md` | `items-loot-and-shops/SUPERIOR_IMPLANT_TEXTURES_2026-11-11.md` |
| `research/docs/TITLE_SCREEN.md` | `clients-web-and-installers/TITLE_SCREEN.md` |
| `research/docs/TL_RUN_2026-11-21.md` | `missions/lab/TL_RUN_2026-11-21.md` |
| `research/docs/TOASTER_ANCIENT_SHELLS.md` | `items-loot-and-shops/TOASTER_ANCIENT_SHELLS.md` |
| `research/docs/TODO_2026-11-10.md` | `00-start-here/TODO_2026-11-10.md` |
| `research/docs/TOOLTIP_MODIFIERS.md` | `items-loot-and-shops/TOOLTIP_MODIFIERS.md` |
| `research/docs/TRAP_TRIGGERS_2026-11-21.md` | `missions/all-runs/TRAP_TRIGGERS_2026-11-21.md` |
| `research/docs/UB_RUN_2026-11-21.md` | `missions/underground-bunker/UB_RUN_2026-11-21.md` |
| `research/docs/UI_CAPTURE.md` | `clients-web-and-installers/UI_CAPTURE.md` |
| `research/docs/VQ_RUN_2026-11-21.md` | `missions/vanquished/VQ_RUN_2026-11-21.md` |
| `research/docs/WARP_VARIANTS_CAPTURE.md` | `combat-movement-and-enemies/WARP_VARIANTS_CAPTURE.md` |
| `research/docs/WEB_ACCOUNT_STORAGE.md` | `clients-web-and-installers/WEB_ACCOUNT_STORAGE.md` |
| `research/docs/WEB_EXPORT.md` | `clients-web-and-installers/WEB_EXPORT.md` |
| `research/docs/WEB_MULTIPLAYER.md` | `clients-web-and-installers/WEB_MULTIPLAYER.md` |
| `research/docs/WINDOWS_CLIENT_PORT.md` | `clients-web-and-installers/WINDOWS_CLIENT_PORT.md` |
| `research/docs/WINDOWS_DEFENDER_FALSE_POSITIVE.md` | `clients-web-and-installers/WINDOWS_DEFENDER_FALSE_POSITIVE.md` |
| `research/docs/WINDOWS_REGULAR_MAP_RECORDER.md` | `clients-web-and-installers/WINDOWS_REGULAR_MAP_RECORDER.md` |
| `research/docs/WORLD_HZ_20.md` | `networking-and-protocol/WORLD_HZ_20.md` |
| `research/docs/eschaton_hitboxes.png` | `eschaton-hub-and-home/eschaton_hitboxes.png` |
| `research/docs/eschaton_map.png` | `eschaton-hub-and-home/eschaton_map.png` |
| `research/docs/hive_room_plate.png` | `missions/graveyard/hive_room_plate.png` |
| `research/docs/references` | `reference-data/references` |
| `research/docs/starbreak_reference_data.json` | `reference-data/starbreak_reference_data.json` |
| `research/scripts_commented` | `decompiled-scripts-annotated` |

2026-11-29: the annotated GDScript copies in `decompiled-scripts-annotated/` (69 `.gd`, 49 `.uid`)
were removed with the rest of the Godot code, as in BarSteak (USER-REQUESTED: "for barsteak
source remove all the godot shit plz"). The git history keeps them (commit 2273858f).
