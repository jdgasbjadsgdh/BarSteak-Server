# Item inventory, 2026-11-11

Every row of the live item catalogue (`game/runtime/sc_reference.zip`
`data/catalogue/item_descriptions.jsonl`, 232 rows, MEASURED) against BarSteak:
`game/scripts/item_database.gd` (with `R4Gear`, the Fabricator reference and
live files) and the original-client server's mapping (`RetailCharacter._item_type`:
the item's native type by its name, id or loot art). Made with
`game/tools/item_inventory_dump.tscn` (every Godot item and its native type) and
the catalogue decoded with the reference's own `pb_layout`. See
[NEW_ITEMS_2026-11-11.md](NEW_ITEMS_2026-11-11.md) for what was added and why.

Status: **had** = defined before today; **ADDED** = added today; **FIXED** = defined
before as a placeholder, now the live row; **pickup** = not gear: a drop handled by
`EgyPickup` (`egy_pickup.gd`: health, ammo, stat boosts, EC, UC, keys, the implant
slot); **cosmetic** = a hat the Santa hat shop sells natively (`native/src/hat_shop.cpp`).

| type | name | class / sub | slot | shells | tier | status | BarSteak id |
|---:|---|---|---|---|---:|---|---|
| 1 | Aesc | 4 / - | second | DW | 0 | had | `aesc` |
| 5 | Arblast | 3 / - | main | WF | 1 | had | `arblast` |
| 14 | Jerkin | - / - | body | WF | 1 | had | `jerkin` |
| 15 | Trackers | - / - | mobility | WF/DW | 1 | had | `equipoise`, `trackers` |
| 16 | Empyreals | - / - | mobility | WF/DW | 2 | had | `empyreal`, `empyreals` |
| 18 | Health Boost 1 | - / - | - | - | - | pickup | - |
| 19 | Max Health Boost 1 | - / - | - | - | - | pickup | - |
| 21 | Ammo Boost | - / - | - | - | - | pickup | - |
| 22 | Max Ammo Boost 1 | - / - | - | - | - | pickup | - |
| 31 | Kantikoy Repeater | 3 / - | main | WF | 1 | had | `kantikoy_repeater` |
| 32 | Relentless Mantlet | 19 / - | special | IC | 1 | had | `relentless_mantlet` |
| 33 | Plating | - / - | body | IC | 1 | had | `plating` |
| 34 | Hyrst | - / - | body | WF/DW | 1 | had | `hyrst` |
| 35 | Nacre Skein | 2 / - | main | DW | 1 | had | `nacre_skein` |
| 36 | Cruel Sledge | 6 / - | main | IC | 1 | had | `cruel_sledge` |
| 38 | Improved Frag | 5 / - | second | WF | 1 | had | `improved_frag` |
| 39 | Cluster | 5 / - | second | WF | 2 | had | `cluster` |
| 40 | Swarm Cluster | 5 / - | second | WF | 3 | had | `swarm_cluster` |
| 41 | Biting Aesc | 4 / - | second | DW | 1 | had | `biting_aesc` |
| 42 | Acrotic Warp | 10 / - | special | DW | 1 | had | `acrotic_warp` |
| 43 | Sabatons | - / - | mobility | IC | 1 | had | `sabatons` |
| 44 | Irascent Kyeser | 7 / - | second | IC | 1 | had | `irascent_kyeser` |
| 45 | Swarmer | 7 / - | second | IC | 3 | had | `swarmer` |
| 46 | Polychrome Skein | 2 / - | main | DW | 2 | had | `polychrome_skein` |
| 47 | Adjudicator | 6 / - | main | IC | 2 | ADDED | `adjudicator` |
| 48 | Protracted Macron | 12 / - | special | FB | 1 | had | `protracted_macron` |
| 49 | 1 EC | - / - | - | - | - | pickup | - |
| 50 | 10 EC | - / - | - | - | - | pickup | - |
| 51 | Implant Slot 1 | - / - | - | - | - | pickup | - |
| 54 | Antiphon | 14 / - | second | FB | 0 | had | `antiphon` |
| 55 | Durable Jerkin | - / - | body | WF | 2 | had | `brigandine`, `durable_jerkin` |
| 58 | Deepfire Dancer | 13 / - | main | FB | 1 | had | `deepfire_dancer` |
| 59 | Defiant Antiphon | 14 / - | second | FB | 1 | had | `defiant_antiphon` |
| 60 | Woven | - / - | body | FB | 1 | had | `woven` |
| 61 | Valenki | - / - | mobility | FB | 1 | had | `valenki` |
| 66 | Trinity | 13 / - | main | FB | 2 | had | `trinity` |
| 67 | Whispered Antiphon | 14 / - | second | FB | 4 | had | `whispered_antiphon` |
| 69 | Empowered Blast | 16 / - | special | WF | 1 | had | `empowered_blast` |
| 70 | Forceful Blast | 16 / - | special | WF | 3 | had | `forceful_blast` |
| 71 | Scattered Blast | 16 / - | special | WF | 4 | had | `scattered_blast` |
| 72 | Gnawing Aesc | 4 / 1 | second | DW | 3 | had | `gnawing_aesc` |
| 73 | Inferior Bellites | - / - | implant | - | 3 | had | `inferior_bellites` |
| 76 | Inferior Salites | - / - | implant | - | 3 | had | `inferior_salites` |
| 77 | Salites | - / - | implant | - | 5 | had | `salites` |
| 80 | Delites | - / - | implant | - | 5 | had | `delites` |
| 85 | Inferior Armites | - / - | implant | - | 3 | had | `inferior_armites` |
| 86 | Armites | - / - | implant | - | 5 | had | `armites` |
| 88 | Exites | - / - | implant | - | 5 | had | `exites` |
| 89 | Inferior Emites | - / - | implant | - | 3 | had | `inferior_emites` |
| 92 | Max Health Boost 3 | - / - | - | - | - | pickup | - |
| 93 | Max Health Boost 4 | - / - | - | - | - | pickup | - |
| 94 | Max Ammo Boost 3 | - / - | - | - | - | pickup | - |
| 95 | Max Ammo Boost 4 | - / - | - | - | - | pickup | - |
| 96 | 5 EC | - / - | - | - | - | pickup | - |
| 97 | 25 EC | - / - | - | - | - | pickup | - |
| 98 | Abiding Warp | 10 / - | special | DW | 4 | had | `abiding_warp` |
| 102 | Durable Plating | - / - | body | IC | 2 | had | `durable_plating` |
| 103 | Durable Hyrst | - / - | body | DW/WF | 2 | had | `durable_hyrst` |
| 104 | Durable Woven | - / - | body | FB | 2 | had | `durable_woven` |
| 105 | Gliders | 21 / - | mobility | IC/FB | 2 | ADDED | `gliders` |
| 106 | Volatile Gliders | 21 / - | mobility | IC/FB | 4 | had | `volatile_gliders` |
| 108 | Soidal Repeater | 3 / - | main | WF | 3 | had | `soidal_repeater` |
| 109 | Bolt Thrower | 3 / - | main | WF | 4 | had | `bolt_thrower` |
| 110 | Proxies | 5 / - | second | WF | 4 | had | `proxies` |
| 111 | Kulbeda | 4 / 2 | second | DW | 2 | had | `kulbeda` |
| 113 | Gavotte | 13 / - | main | FB | 3 | had | `gavotte` |
| 114 | Quickstep | 13 / 1 | main | FB | 4 | had | `quickstep` |
| 115 | Burner | 7 / - | second | IC | 4 | had | `burner` |
| 116 | Balefire Skein | 2 / - | main | DW | 3 | had | `balefire_skein` |
| 117 | Baetyl | 3 / - | main | DW | 4 | had | `baetyl` |
| 118 | Preceptor | 6 / 1 | main | IC | 4 | had | `preceptor` |
| 119 | Baculus | 6 / 2 | main | IC | 3 | had | `baculus` |
| 120 | Armor Boost 1 | - / - | - | - | - | pickup | - |
| 121 | Armor Boost 2 | - / - | - | - | - | pickup | - |
| 122 | Armor Boost 3 | - / - | - | - | - | pickup | - |
| 123 | Armor Boost 4 | - / - | - | - | - | pickup | - |
| 124 | Movement Speed Boost 1 | - / - | - | - | - | pickup | - |
| 126 | Movement Speed Boost 3 | - / - | - | - | - | pickup | - |
| 127 | Movement Speed Boost 4 | - / - | - | - | - | pickup | - |
| 128 | Jump Height Boost 1 | - / - | - | - | - | pickup | - |
| 129 | Jump Height Boost 2 | - / - | - | - | - | pickup | - |
| 130 | Jump Height Boost 3 | - / - | - | - | - | pickup | - |
| 131 | Jump Height Boost 4 | - / - | - | - | - | pickup | - |
| 132 | Damage Boost 1 | - / - | - | - | - | pickup | - |
| 133 | Damage Boost 2 | - / - | - | - | - | pickup | - |
| 134 | Damage Boost 3 | - / - | - | - | - | pickup | - |
| 135 | Damage Boost 4 | - / - | - | - | - | pickup | - |
| 136 | Crit Chance Boost 1 | - / - | - | - | - | pickup | - |
| 138 | Crit Chance Boost 3 | - / - | - | - | - | pickup | - |
| 139 | Crit Chance Boost 4 | - / - | - | - | - | pickup | - |
| 140 | Crit Damage Boost 1 | - / - | - | - | - | pickup | - |
| 142 | Crit Damage Boost 3 | - / - | - | - | - | pickup | - |
| 143 | Crit Damage Boost 4 | - / - | - | - | - | pickup | - |
| 144 | Stonebow | 3 / - | main | WF/DW | 4 | had | `stonebow` |
| 145 | Temple of the Lost Key | - / - | - | - | - | pickup | - |
| 146 | Lightfoot | - / - | mobility | FB | 4 | had | `lightfoot` |
| 147 | Compound Repeater | 3 / - | main | WF | 2 | had | `compound_repeater` |
| 148 | Redshift Repeater | 3 / - | main | WF | 3 | had | `redshift_repeater` |
| 149 | Tektite Repeater | 3 / - | main | WF | 4 | had | `tektite_repeater` |
| 150 | Dragoon | 3 / - | main | WF | 3 | had | `dragoon` |
| 151 | Contrived Frag | 5 / - | second | WF | 2 | had | `contrived_frag` |
| 152 | Synthetic Frag | 5 / - | second | WF | 3 | had | `synthetic_frag` |
| 153 | Reforged Frag | 5 / - | second | WF | 4 | had | `reforged_frag` |
| 154 | Withering Blast | 16 / - | special | WF | 2 | had | `withering_blast` |
| 155 | Voracious Blast | 16 / - | special | WF | 3 | had | `voracious_blast` |
| 157 | Cobalt Skein | 2 / - | main | DW | 2 | had | `cobalt_skein` |
| 158 | Sapphire Skein | 2 / - | main | DW | 3 | had | `sapphire_skein` |
| 159 | Berylblade Skein | 2 / - | main | DW | 4 | had | `berylblade_skein` |
| 160 | Falcate Aesc | 4 / - | second | DW | 2 | had | `falcate_aesc` |
| 161 | Keen Aesc | 4 / - | second | DW | 3 | had | `keen_aesc` |
| 162 | Violet Aesc | 4 / - | second | DW | 4 | had | `violet_aesc` |
| 163 | Beloid Warp | 10 / - | special | DW | 2 | had | `beloid_warp` |
| 164 | Daedal Warp | 10 / - | special | DW | 3 | had | `daedal_warp` |
| 165 | Aeon Warp | 10 / - | special | DW | 4 | had | `aeon_warp` |
| 166 | Vengeful Sledge | 6 / - | main | IC | 2 | had | `vengeful_sledge` |
| 167 | Sinful Sledge | 6 / - | main | IC | 3 | had | `sinful_sledge` |
| 168 | Baleful Sledge | 6 / - | main | IC | 4 | had | `baleful_sledge` |
| 169 | Caustic Kyeser | 7 / - | second | IC | 2 | had | `caustic_kyeser` |
| 170 | Insidious Kyeser | 7 / - | second | IC | 3 | had | `insidious_kyeser` |
| 171 | Nefarious Kyeser | 7 / - | second | IC | 4 | had | `nefarious_kyeser` |
| 172 | Fortified Mantlet | 19 / - | special | IC | 2 | had | `fortified_mantlet` |
| 173 | Banded Mantlet | 19 / - | special | IC | 3 | had | `banded_mantlet` |
| 174 | Annealed Mantlet | 19 / - | special | IC | 4 | had | `annealed_mantlet` |
| 175 | Everdawn Dancer | 13 / - | main | FB | 2 | had | `everdawn_dancer` |
| 176 | Fellwhip Dancer | 13 / - | main | FB | 3 | had | `fellwhip_dancer` |
| 177 | Darkstar Dancer | 13 / - | main | FB | 4 | had | `darkstar_dancer` |
| 178 | Invidious Antiphon | 14 / - | second | FB | 2 | had | `invidious_antiphon` |
| 179 | Mocking Antiphon | 14 / - | second | FB | 3 | had | `mocking_antiphon` |
| 180 | Profane Antiphon | 14 / - | second | FB | 4 | had | `profane_antiphon` |
| 181 | Recalcitant Macron | 12 / - | special | FB | 2 | had | `recalcitant_macron` |
| 182 | Inveterate Macron | 12 / - | special | FB | 3 | had | `inveterate_macron` |
| 183 | Composite Macron | 12 / - | special | FB | 4 | had | `composite_macron` |
| 184 | Augmented Trackers | - / - | mobility | DW | 3 | had | `augmented_trackers` |
| 185 | Augmented Sabatons | - / - | mobility | IC | 3 | had | `augmented_sabatons` |
| 186 | Augmented Valenki | - / - | mobility | FB | 3 | had | `augmented_valenki` |
| 187 | Stompers | - / - | mobility | IC | 3 | ADDED | `stompers` |
| 188 | Bandolier | - / - | body | WF/DW/IC | 2 | had | `bandolier` |
| 189 | Double Bandolier | - / - | body | WF/DW/IC | 4 | had | `double_bandolier` |
| 190 | Berserker | - / - | body | WF/DW/IC | 3 | had | `berserker` |
| 191 | Blockers | 20 / 0 | body | FB | 2 | had | `blockers` |
| 192 | Enraged Blockers | 20 / 0 | body | FB | 4 | had | `enraged_blockers` |
| 194 | Tripwire | 5 / - | second | WF | 2 | had | `tripwires` |
| 195 | Haunting Aesc | 4 / 1 | second | DW | 1 | ADDED | `haunting_aesc` |
| 196 | Residual Warp | 10 / - | special | DW | 2 | had | `residual_warp` |
| 197 | Lancet | 6 / 2 | main | IC | 1 | ADDED | `lancet` |
| 198 | Hotfoot | 7 / - | second | IC | 2 | ADDED | `hotfoot` |
| 199 | Telson | 13 / 0 | main | FB | 1 | had | `telson` |
| 200 | Mangonel | 14 / 1 | second | FB | 2 | ADDED | `mangonel` |
| 205 | Unknown Key | - / - | - | - | - | pickup | - |
| 206 | Mysterious Key | - / - | - | - | - | pickup | - |
| 207 | Aerolith Repeater | 3 / - | main | WF | 5 | had | `aerolith_repeater` |
| 208 | Bombard | 3 / - | main | WF | 5 | had | `bombard` |
| 209 | Jansky Repeater | 3 / - | main | WF | 1 | had | `jansky_repeater` |
| 210 | Unstable Frag | 5 / - | second | WF | 5 | had | `unstable_frag` |
| 212 | Hydra | 5 / - | second | WF | 5 | had | `hydra` |
| 213 | Furious Blast | 16 / - | special | WF | 5 | had | `furious_blast` |
| 214 | Fireform | 16 / - | special | WF | 5 | had | `fireform` |
| 215 | Vitreous Skein | 2 / - | main | DW | 5 | had | `vitreous_skein` |
| 216 | Motley | 2 / - | main | DW | 5 | had | `motley` |
| 217 | Skyfire Skein | 2 / - | main | DW | 1 | ADDED | `skyfire_skein` |
| 218 | Radiant Aesc | 4 / - | second | DW | 5 | had | `radiant_aesc` |
| 219 | Kunai | 4 / 2 | second | DW | 5 | had | `kunai` |
| 221 | Tacent Warp | 10 / - | special | DW | 5 | had | `tacent_warp` |
| 222 | Mimic | 10 / 1 | special | DW | 5 | had | `mimic` |
| 223 | Corrupt Sledge | 6 / - | main | IC | 5 | had | `corrupt_sledge` |
| 224 | Quaestor | 6 / - | main | IC | 5 | had | `quaestor` |
| 226 | Diabolical Kyeser | 7 / - | second | IC | 5 | had | `diabolical_kyeser` |
| 227 | Locust | 7 / - | second | IC | 5 | had | `locust` |
| 228 | Eternal Mantlet | 19 / - | special | IC | 5 | had | `eternal_mantlet` |
| 229 | Direfall Dancer | 13 / - | main | FB | 5 | had | `direfall_dancer` |
| 230 | Volta | 13 / - | main | FB | 5 | had | `volta` |
| 232 | Blasphemous Antiphon | 14 / - | second | FB | 5 | had | `blasphemous_antiphon` |
| 233 | Scorpion | 14 / 1 | second | FB | 5 | had | `scorpion` |
| 234 | Devoted Macron | 12 / - | special | FB | 5 | had | `devoted_macron` |
| 235 | Skiff | 12 / - | special | FB | 4 | had | `skiff` |
| 236 | Max Health Boost 5 | - / - | - | - | - | pickup | - |
| 237 | Max Ammo Boost 5 | - / - | - | - | - | pickup | - |
| 238 | Armor Boost 5 | - / - | - | - | - | pickup | - |
| 239 | Movement Speed Boost 5 | - / - | - | - | - | pickup | - |
| 240 | Jump Height Boost 5 | - / - | - | - | - | pickup | - |
| 241 | Damage Boost 5 | - / - | - | - | - | pickup | - |
| 242 | Crit Chance Boost 5 | - / - | - | - | - | pickup | - |
| 243 | Crit Damage Boost 5 | - / - | - | - | - | pickup | - |
| 244 | Augmented Plating | - / - | body | IC | 3 | had | `augmented_plating` |
| 246 | Resilient Plating | - / - | body | IC | 5 | had | `resilient_plating` |
| 247 | Augmented Jerkin | - / - | body | WF | 3 | had | `augmented_jerkin` |
| 248 | Reinforced Jerkin | - / - | body | WF | 4 | had | `reinforced_jerkin` |
| 249 | Resilient Jerkin | - / - | body | WF | 5 | had | `resilient_jerkin` |
| 250 | Augmented Hyrst | - / - | body | DW | 3 | had | `augmented_hyrst` |
| 251 | Reinforced Hyrst | - / - | body | DW | 4 | had | `reinforced_hyrst` |
| 252 | Resilient Hyrst | - / - | body | DW | 5 | had | `resilient_hyrst` |
| 253 | Augmented Woven | - / - | body | FB | 3 | had | `augmented_woven` |
| 254 | Reinforced Woven | - / - | body | FB | 4 | had | `reinforced_woven` |
| 255 | Resilient Woven | - / - | body | FB | 5 | had | `resilient_woven` |
| 256 | Frenzied Berserker | - / - | body | WF/DW/IC | 5 | had | `frenzied_berserker` |
| 257 | Enlarged Blockers | 20 / 0 | body | FB | 5 | had | `enlarged_blockers` |
| 258 | Durable Trackers | - / - | mobility | WF/DW | 2 | had | `durable_trackers` |
| 259 | Reinforced Trackers | - / - | mobility | DW | 4 | had | `reinforced_trackers` |
| 260 | Resilient Trackers | - / - | mobility | DW | 5 | had | `resilient_trackers` |
| 261 | Talons | - / - | mobility | WF | 1 | had | `talons` |
| 262 | Durable Talons | - / - | mobility | WF | 2 | had | `durable_talons` |
| 263 | Augmented Talons | - / - | mobility | WF | 3 | had | `augmented_talons` |
| 264 | Reinforced Talons | - / - | mobility | WF | 4 | had | `reinforced_talons` |
| 265 | Resilient Talons | - / - | mobility | WF | 5 | had | `resilient_talons` |
| 266 | Aeonic Empyreals | - / - | mobility | WF/DW | 5 | had | `aeonic_empyreals` |
| 267 | Durable Sabatons | - / - | mobility | IC | 2 | had | `durable_sabatons` |
| 268 | Reinforced Sabatons | - / - | mobility | IC | 4 | had | `reinforced_sabatons` |
| 269 | Resilient Sabatons | - / - | mobility | IC | 5 | had | `resilient_sabatons` |
| 270 | Spiked Stompers | - / - | mobility | IC | 5 | had | `spiked_stompers` |
| 271 | Durable Valenki | - / - | mobility | FB | 2 | had | `durable_valenki` |
| 272 | Reinforced Valenki | - / - | mobility | FB | 4 | had | `reinforced_valenki` |
| 273 | Resilient Valenki | - / - | mobility | FB | 5 | had | `resilient_valenki` |
| 274 | Overloaded Boosters | 21 / - | mobility | IC/FB | 5 | had | `overloaded_boosters` |
| 277 | Boosters | 21 / - | mobility | IC/FB | 5 | FIXED | `boosters` |
| 278 | Repurposed Helmet | - / - | - | WF | - | cosmetic | - |
| 279 | Silver Headguard | - / - | - | WF/DW/FB | - | cosmetic | - |
| 280 | Red Beret | - / - | - | WF/DW/FB | - | cosmetic | - |
| 281 | Bunny Mask | - / - | - | WF/DW/FB | - | cosmetic | - |
| 283 | The Goggles | - / - | - | WF/DW/FB | - | cosmetic | - |
| 286 | Cloth Plate | - / - | - | IC | - | cosmetic | - |
| 287 | Fox Plate | - / - | - | IC | - | cosmetic | - |
| 290 | Blue Paisley Bandana | - / - | - | FB | - | cosmetic | - |
| 291 | 1 UC | - / - | - | - | - | pickup | - |
| 292 | 5 UC | - / - | - | - | - | pickup | - |
| 299 | Inferior Velites | - / - | implant | - | 3 | had | `inferior_velites` |
| 302 | Inferior Firites | - / - | implant | - | 3 | had | `inferior_firites` |
| 303 | Firites | - / - | implant | - | 5 | had | `firites` |
| 305 | Blink | 12 / 1 | special | FB | 5 | had | `blink` |
| 308 | Inferior Ultrites | - / - | implant | - | 3 | had | `inferior_ultrites` |
| 309 | Ultrites | - / - | implant | - | 5 | had | `ultrites` |
| 311 | Silent Antiphon | 14 / - | second | FB | 1 | ADDED | `silent_antiphon` |
| 312 | Triad | 7 / - | second | IC | 1 | ADDED | `triad` |

Totals: ADDED 10, FIXED 1, cosmetic 8, had 166, pickup 47.

Several BarSteak items share a live type (`equipoise` and `trackers` are 15,
`empyreal` and `empyreals` 16, `brigandine` and `durable_jerkin` 55); a saved type
reads back as one of them. Not changed here.

BarSteak items with no live row (simulator types 10001+, built by
`RetailCatalogue.FAMILIES` on their family's row): `shotgun`, `repeater`, `needlebow`, `frag`, `blast`, `zealous_blast`, `skein`, `sledge`, `kyeser`, `warp`, `mirrored_warp`, `mantlet`, `dancer`, `macron`, `reinforced_plating`, `bellites`, `calites`, `inferior_calites`, `inferior_delites`, `emites`, `velites`.
