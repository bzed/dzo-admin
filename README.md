<!--
SPDX-FileCopyrightText: 2026 Bernd Zeimetz <bernd@bzed.de>
SPDX-License-Identifier: AGPL-3.0-or-later
-->

# dzo-admin

Server-side DayZ admin mod for [dayz-server-operator](https://github.com/bzed/dayz-server-operator)
(`dzo`). It is a **servermod** (never sent to clients, no signing needed), and
is built into a PBO by the `dzo` repository, which carries this repository as
a submodule at `servermods/dzo-admin`.

Layout: `src/DZOAdmin/` is the PBO root (`$PBOPREFIX$` = `DZOAdmin`).

| Script module | File | Purpose |
|---|---|---|
| `3_Game` | `Proto.c` | wire types (JSON) |
| | `Config.c` | `$profile:dzo/admin/config.json` |
| | `Transport.c` | outbound `RestApi` POST with backoff |
| | `Map.c` | `DZOAdmin_Map`, the marker API for other mods |
| `4_World` | `Hooks.c` | vehicle/effect-area registries, class watch rules |
| | `Drivers.c` | the last driver of each vehicle (`driver`, `driver_name`, `driven_ago`; hello feature `driver`) |
| | `Garage.c` | the vehicles stored in the Expansion virtual garage (`stored`, `stored_by`, `territory_id`, `owners`, `broken`; hello feature `garage`) |
| | `Keys.c` | the locks, keys and covers of the Expansion vehicles (`locked`, `keyed`; commands `vehicle_uncover`, `vehicle_unlock`, `vehicle_unregister_key`; hello feature `vehicle_keys`) |
| | `Flags.c` | territory flags and Expansion territories as markers, with the class of the flag, the territory owner and one prop per member as props |
| | `Bases.c` | the base actions of a flag: codelock batteries, the batched base destroy, and the Expansion territory members (hello feature `base_actions`) |
| | `Rebuilt.c` | rebuilt houses and wells (layers `Rebuilt houses`, `Rebuilt wells`, with the decay time as ttl, and the class of the building as a prop) and the tunnel entrances (layer `Tunnel entrances`, another colour with a usable ladder) |
| | `Sandstorm.c` | an active sandstorm, sampled as light and heavy rectangles on the layer `Sandstorm` plus a centre marker |
| | `Feed.c` | the event feed: buffer, kills and deaths, joins and leaves |
| | `FeedHooks.c` | the event feed: base building, part repairs, raids, flags, stashes |
| | `World.c` | state readers and the admin actions |
| `5_Mission` | `Service.c` | the sync loop, started from `MissionServer.OnInit` |

## Protocol (version 1)

The mod only connects outbound. Every `sync_ms` it sends
`POST <endpoint>mod/v1/sync` with a JSON body (the engine's `RestContext` can
only set `Content-Type`, so the instance token is a body field, not a header):

```json
{"token": "…", "protocol": 1, "mod_version": "0.1.0", "seq": 7, "hello": 0, "has": ["players", "vehicles"],
 "players": [...], "vehicles": [...], "markers": [...], "layers": [...],
 "events": [...], "types": {"hash": "…", "offset": 0, "total": 5000, "names": [...]},
 "results": [{"id": "c1", "ok": true, "message": ""}]}
```

State fields are only present when due (players every `players_s`, vehicles
every `vehicles_s`, markers every `markers_s`, events every `events_s`); the
first sync after a start has `"hello": true` and carries everything. The reply
is `{"ok": true, "protocol": 1, "commands": [...]}`. Commands: `message`,
`teleport`, `spawn_item`, `spawn_vehicle`, `vehicle_repair`, `vehicle_flip`, `vehicle_move`, `vehicle_delete`,
`vehicle_uncover`, `vehicle_unlock`, `vehicle_unregister_key`, `storedvehicle_retrieve`, `storedvehicle_move`, `flag_raise`, `flag_charge`, `territory_member_add`,
`territory_member_remove`; the field list is `DZOAdminCommand` in `Proto.c`. A command id the mod has already executed is
answered from memory, not executed again.

Vehicles stored in DayZ Expansion's virtual garage (hello feature `garage`)
are reported in the vehicles part with `stored` (true; the vehicle is not in
the world), `stored_by` (the BI GUID of the player whose garage holds it: the
hashed Steam ID `PlayerIdentity.GetId()` reports, which is what Expansion
stores - not the plain Steam ID), `territory_id` (the territory of the
garage, 0 = none), `owners` (the BI GUIDs that may retrieve it) and `broken`
(its entity-storage file is missing, it can never come back). Two commands
act on them, both with the fields `vehicle`
(the stored vehicle's id), `x` and `z`: `storedvehicle_retrieve` takes it out
of the garage and puts it standing on the ground at `x`/`z` (it keeps its
content and damage, the owners are notified), `storedvehicle_move` moves its
spawn point to `x`/`z` (where it stands when an owner retrieves it; refused
while the spawn point is blocked). Both place the vehicle at the height it
stands at there and tell the clients where it now is
(`Transport.Synchronize`): a restore spawns a vehicle exactly at the height
its entry keeps, without snapping it to the surface, so the height has to be
the ground's, and a move of a vehicle nobody sits in does not reach the
clients by itself.

DayZ Expansion vehicles with the Vehicles module (hello feature `vehicle_keys`)
report two more fields in the vehicles part: `locked` (the vehicle is locked,
forced locks included) and `keyed` (a key is paired to it). Both are false for
a vehicle without an Expansion lock, and for covered and stored vehicles. Three
commands act on them, all with the field `vehicle` (the vehicle's id); without
Expansion Vehicles they answer `unknown command kind`:

- `vehicle_unlock` opens a locked vehicle. The key still locks it again.
  Errors: `vehicle not found`, `the vehicle has no Expansion lock`,
  `the vehicle is not locked`.
- `vehicle_unregister_key` unpairs the key: the key no longer opens the
  vehicle, the lock goes and the owner is reset. Errors: `vehicle not found`,
  `the vehicle has no Expansion lock`, `the vehicle has no key`.
- `vehicle_uncover` takes the cover off a covered vehicle (`vehicle` is the id
  the cover has in the vehicles part). The vehicle appears at the place of the
  cover with a new id, and the result message is `uncovered as <new id>`.
  Errors: `the vehicle is not covered`, `the cover could not be restored` (the
  entity-storage file is missing, or the vehicle's mod is not loaded; the cover
  stays).

## Event feed

The mod reports what happens in the game as an optional part `feed` of the sync (`has` lists `"feed"`; the
protocol stays 1). Events are buffered and go out with the next sync, numbered by `seq` (from 1 for each start of
the server), so a batch that is sent again because the reply was lost is counted once by dzo. At most 256
events wait while dzo cannot be reached; older ones are replaced by one `dropped` event with their count.
Every event has the fields of `DZOAdminFeedEvent` (`Proto.c`); the ones a kind does not use stay empty:

| kind | actor (`steam_id`, `name`, `ai`) | other fields |
|---|---|---|
| `kill` | the killer, an Expansion AI has `ai` and the name `AI "Frida" (faction)` (its own name and faction, each when it has one) | target = the victim (`target_*`), `weapon` (display name; `fists`; the vehicle for a road kill), `distance` in metres (0 for melee and vehicles), position of the victim |
| `death` | none | target = the victim, `cause`: `self` (starved, bled, drowned, suicide), `infected`, `animal`, `explosion`, `vehicle` (no driver), `other`; `object` = class of the killer object |
| `connect`, `disconnect` | the player, position of the player | |
| `build`, `repair`, `dismantle`, `destroy` | the player (none when nothing player-driven destroyed the part) | `object` = part, `text` = class of the base object, position of the object, `oid` = the id the object has on the map (a territory flag and a rebuilt house have one, a fence does not). A raid is one `destroy`; the parts that fall with it are not reported |
| `lock_cut` | the player | `weapon` = tool, `text` = the fence. The vanilla action is deprecated in 1.30 and no item offers it; mods that bring it back are reported |
| `flag_raised`, `flag_lowered` | the player | `object` = the flag pole class, `text` = the flag cloth class. dzo's own `flag_raise` is in dzo's audit log instead |
| `stash_buried`, `stash_dug_up` | the player | `object` = the stashed item's class |
| `dropped` | | `text` = number of events lost |

Chat is not reported by the mod: the 1.30 server scripts get no chat event. dzo reads it from BattlEye RCon.

## Map markers for other mods

See `examples/marker-demo`. Three ways: class watch rules in the config (no
code), the `DZOAdmin_Map` API behind `#ifdef DZO_ADMIN`, or JSON files in
`$profile:dzo/admin/markers/` (read by dzo directly).

## Base actions (hello feature `base_actions`, 0.10.0)

Every territory flag offers four commands. All four name the flag by the id of its marker (`flag`) and answer
`flag not found` for an id no flag has. `flag_charge` and `base_destroy` work on every flag; the two member
kinds need a DayZ Expansion territory and answer `flag has no territory` without one (`Territory` in
`Bases.c`). Every command with a `guid` field carries a BI GUID, the hashed Steam ID Expansion keys a member by
(dzo derives it from the plain Steam ID).

| command | fields | result |
|---|---|---|
| `flag_charge` | `flag` | `charged N batteries; M codelocks without battery` |
| `territory_member_add` | `flag`, `guid`, `text` = the member's name | empty; `already a member` when the GUID is one |
| `territory_member_remove` | `flag`, `guid` | empty; `not a member`, `the owner cannot be removed` (rank ADMIN) |
| `base_destroy` | `flag`, `text` = the territory name, or the flag id when the flag has no territory | `destroying N objects`; `confirmation does not match`, `already being destroyed` |

A result with `ok` carries the command's own report in `message` (how many batteries it charged, how many
objects a destroy took on); `ok` false means the command refused and `message` says why.

The radius of the charge and of the destroy is `DZOAdminBases.Radius(f)`: the `TerritorySize` of Expansion when
the flag holds a territory, else `GameConstants.REFRESHER_RADIUS` (60 m), the radius the game itself uses for a
flag.

`flag_charge` fills the battery of every vanilla `DigitalCodeLock` in that radius: the energy of the `Battery9V`
in its `BatteryD` slot is set to full and its energy manager is switched on again. A lock without a battery
stays without one and is counted (`M`). An `ExpansionCodeLock` has no battery and is not touched.

`territory_member_add` adds the player as rank `MEMBER`; `territory_member_remove` removes any member but the
owner. Both then tell the online players of the territory (and a just removed one) the new member list through
`ExpansionTerritoryModule.UpdateClient(int, PlayerIdentity)`: Expansion's own `Send_UpdateClient` is private.

`base_destroy` deletes everything in scope inside the radius and the flag last (deleting the flag of a territory
deletes the Expansion territory). `text` has to be the name of the territory, or the id of the flag when it has
no territory: a typo must not destroy the wrong base, so it is checked here, in dzo and in the dialog. It
answers before it starts: the job collects its targets once and then deletes `DESTROY_BATCH` (20) of them every
`DESTROY_INTERVAL_MS` (1000 ms) from the game's call queue, so a big base does not stop the server for a second.
Each tick checks a target again and skips it when it no longer qualifies. Deleted: every `ItemBase` that lies in
the world (`GetHierarchyParent() == null`; base parts, tents, barrels, crates, stashes, loose loot), dead bodies
(`DayZCreature`, `ZombieBase`, and a `PlayerBase` without an identity), vehicles without crew (`CarScript`,
`MotorbikeScript`, `BoatScript`) and the `DigitalCodeLock`s on the doors of map buildings (unlocked and dropped
first through `UnlockOnServer`, so the door works). Kept: map objects and buildings, everything alive, anything
inside an inventory (it goes with its root), and a vehicle with crew inside (DZG-3111). The end is a feed event
`base_destroyed` (`text` = the name that confirmed the destroy, `object` = the number of objects deleted,
`has_pos`). A server restart in the middle stops the job; the flag went last, so it is still there and the
destroy can be run again.

The flag marker carries the props `radius` (the radius above, in metres) and, while a destroy runs, `destroying`
(how many objects it still has to delete). The flag of an Expansion territory adds `territory_id` (the
`GetTerritoryID()` of the territory), one `member` prop per member (`"<BI GUID> <rank int> <name>"`; `0` member,
`1` moderator, `2` owner, and the GUID and the rank have no space, so the name is the rest and may have spaces),
and keeps `owner_id`/`owner_name` as before.

## Status

Tested on DayZ 1.30 against the real dzo
endpoint, with a real DayZ client (`scripts/test-client.sh` in the dzo
repository): it compiles, loads and syncs; the players state, messages in all
three styles, teleport, `spawn_item` (inventory, hands, ground), the refusals,
class watch rules on items, the crew of a vehicle, and vehicle repair/delete
work. Motorbikes (`MotorbikeScript`, which is not a `CarScript`) are reported as vehicles
of `kind` `"motorbike"` (cars are `"car"`) and can be repaired (fuel only) and deleted; boats (`BoatScript`, also not a `CarScript`) are reported as `"boat"` the same way, and so are the boats of DayZ
Expansion (`ExpansionBoatScript` is a `CarScript`); a boat that is spawned or moved is put on the water surface (1 m above it, speed and spin kept).

Since 0.13.0 the mod reports the airdrops of DayZ Expansion (missions module) on the map: the layer `Airdrop
targets` holds the place where the crate of a plane comes down, with the icon and the colour of the flare of the
airdrops of Deer Isle, for as long as the plane has not dropped it. Expansion keeps the planes only on the clients
of the animated plane, so the mod keeps the planes of the server itself and takes a plane out of its list when the
plane is deleted. The plane, the flare and the crates themselves need nothing here: dzo's class watch rules show
them. The marker and the layer of that place are for operators, as dzo's rules for the airdrop layers are; a site
rule for the layer with another visibility decides it.

Since 0.13.0 `spawn_vehicle` raises a short lifetime: types.xml gives most vehicle classes a few seconds, and the
economy deletes such an object once its cleanup runs, which needs a connected player, so a vehicle that an admin
spawned was gone a few seconds later while players were online. A class whose lifetime in types.xml is shorter than
a day (86400 seconds) now gets that day; a longer lifetime stays as it is, so a server that gives its vehicles 45
days keeps them.

Since 0.13.0 a repair of the scope `parts` or `all` also fills every battery that the vehicle carries to full, after
it repaired the health of the battery: the game lowers the energy a battery stores with its damage, so the charge
comes last. The scope `wheels` leaves the batteries as they are, because a battery is no wheel. Every battery of a
vehicle is a `VehicleBattery` (`CarBattery`, `TruckBattery`, `AircraftBattery`, and the batteries of the Expansion
vehicles), and no other attachment of a vehicle carries energy.
The mod finds them with `VehicleBattery.Cast`, not with `IsKindOf("VehicleBattery")`: the config has no class of that
name, only the scripts have one, so `IsKindOf` is false for every battery.

Since 0.13.1 every vehicle of the vehicles part reports `underground` (true when the vehicle sits more than 0.5 m
below the ground at its x/z; false for a vehicle on the ground, under a bridge or under a roof, which is below the
road above it but not below the terrain). dzo uses it to warn about vehicles that are under the map.

Since 0.13.1 `vehicle_flip` keeps a vehicle under a bridge or a roof where it is: only a vehicle that is under the
map (`underground`, more than 0.5 m below the terrain) is lifted to the highest surface over its x/z (`TopY`: ground,
water, road, rock or roof), and any other vehicle checks the roadway directly beneath it (`SurfaceRoadY3D` with
`RoadSurfaceDetection.UNDER`) instead. Before that, a flip lifted every vehicle to the highest surface, which put a
vehicle parked under a bridge onto the bridge. (`vehicle_move` still places on `TopY` at the target x/z.) A boat is
now lifted to the water surface it floats on (`RestY` + 1 m, not just the seabed `SurfaceY` under it), which also
stopped the vanilla `Boat_01` from vanishing after a flip in client tests. The lift of a vehicle now clamps its bottom
offset at 0: wheeled vehicles (ATVs, bicycles, motorbikes, cars) have their origin at the wheel contact plane while
their chassis collision box starts above 0, and an unclamped negative offset subtracted from the drop clearance.

Since 0.13.1 a motorbike or a bicycle that `vehicle_flip` or `vehicle_move` stands up while nobody sits on it is put
on its kickstand. Setting the pose alone was not enough: the game kept the fallen state (`Motorbike.IsFallen()`), and a
light bicycle such as `Old_Bike` lay down again. A fallen bike is therefore picked up (`Motorbike.PickUp()`, which
clears the state), its velocity and angular velocity are cleared again after that pick-up, and the kickstand is set
(`SetKickstand(1.0)`). A bike with crew inside is left alone. A light bicycle that a move or a flip sets down on a
hillside can still lie down while it settles (the kickstand is set before it touches the ground), so the mod looks at
the bike again 2 seconds later (`BIKE_SETTLE_MS`) and picks it up then.

Since 0.11.1 `spawn_vehicle` (not boats), `vehicle_move` and `vehicle_flip` put a car, truck, motorbike or Expansion
helicopter upright with the underside of its collision box 0.3 m above the highest surface (ground, water, road or
roof), keeping its heading, with its linear and angular velocity cleared (move and flip). A flip keeps the vehicle's
own height when that is already above that point. A vehicle without a collision box goes 1 m above the surface.
A freshly spawned vehicle has no persistent id yet: its id is `n<low>.<high>` (network id) until the game assigns one,
then `v<b1>.<b2>.<b3>.<b4>`; commands accept both. Known issue: in test runs a vanilla boat vanished a few seconds
after a flip, and a `Truck_01` 10 to 20 s after one, with a player near; the cause is unknown.

Since 0.11.2 `player_heal` fills food and water, cures the heatstroke and stops the bleeding. After
`GetPlayerStats().ResetAllStats()` it sets `GetStatWater()` and `GetStatEnergy()` to their maximum (5000); that call
puts both back to their initial 600, so keeping the old values is not enough. It does not put the thermal bias back
either, so the heatstroke stays cured: `HeatStrokePhase1..4Mdfr` activate on a bias above 0, and the bias starts
again at its initial 0. Every other disease activates from an agent, so the healed player loses those with the
agents. The heat buffer, the heat comfort and the blood type are still kept, and the stomach is not touched.

A heal also drops a bolt that is stuck in the player to the ground, where it stays as a normal item. Vanilla drops
the bolts only when the last bleeding source goes, so a bolt in a player who does not bleed (a bandaged wound) used
to stay stuck. Health, blood, shock, bones, bleeding, stamina and unconsciousness are restored as before.

Never delete a vehicle with crew inside (0.9.1): DayZ 1.30 crashes the server a few seconds after the deletion of
a vehicle that a player sits in. Bohemia tracks the crash as https://report.bistudio.com/issues/DZG-3111, and it
must be fixed in DayZ. So `vehicle_delete` answers `vehicle has crew inside` and deletes nothing while
the car, motorbike or boat has crew. The `force` field of the command stays in the protocol for older dzo
versions and is ignored.

Since 0.13.2 `vehicle_flip`, `vehicle_move` and `spawn_vehicle` wake the physics of the vehicle before they place it,
call `Transport.Synchronize` right after the new pose, and repeat that every 0.5 s until the vehicle is at rest (at
least 2 s, at most 10 s; with someone at the wheel it stops after 2 s). Before that, a parked vehicle was moved in its
sleep and synchronized once, and the clients near it could keep it at the old place. A spawned `BoatScript` boat is not
part of this: it is created on the water and not placed a second time. The boats of Expansion are cars for the game and
are placed like cars.

Since 0.13.2 the vehicles part goes out with the result of every vehicle command that worked, and once more 5 s later,
not only every `vehicles_s`. Vehicles and covers that are being deleted are left out of it.

Last driver (0.8.0, hello feature `driver`): the mod remembers, in RAM only, who last took the driver's seat of each
car, motorbike and boat (`OnDriverEnter`; passengers do not count) and reports it in each vehicle as `driver` (Steam ID),
`driver_name` and `driven_ago` (seconds; 0 while that player sits there). Nothing is stored on the vehicles, so their
persistence is unchanged, and the memory is empty after a server restart (dzo keeps the record). See the dzo README,
"Status".

Builders and repairs (0.9.0, hello feature `builders`): the mod reports the parts a player builds and repairs, and
the object they belong to, so that dzo can keep who built a base and who last worked on it.

- A part built on a rebuilt map house or well (the 1.30 rebuilding) is a `build` event. The building's construction
  is a `Rebuilding`, not a `BaseBuildingBase`, so `BaseBuildingBase.OnPartBuiltServer` does not see it; the hook is
  `Rebuilding.BuildPartServerEx`. Utility parts are skipped, as the game does. This needs no player ahead of the
  build: the hook reports what the game built.
- A part a player repairs is the new kind `repair`, from `ActionRepairPart.OnFinishProgressServer`. It covers a
  house, a flag, a fence and a watchtower; the part is read the way the vanilla action reads it, from the
  components of the target under the cursor.
- A `build` and a `repair` carry `oid`, the id the object has on the map: the id of its marker, `f` and the
  persistent id of a flag or `r` and the persistent id of a building. A flag or a building without a persistent
  id gets its class and place instead (`fTerritoryFlag@7320,7412`), the way the markers do it. A fence, a
  watchtower and a tent carry no `oid`.

The flag marker of an Expansion territory also carries the owner of the territory: `owner_id` is the BI GUID of
that player (the hashed Steam ID `PlayerIdentity.GetId()` reports) and `owner_name` the name of that member,
when the territory has such a member. A flag marker carries the class of its flag in the prop `type`
(`DayZed_TerritoryFlag` for a flag of a subclass), and a rebuilt house marker the class of the building.

Enforce Script reminders from the boot: `proto` and `out` are reserved words
(even as field or parameter names), `EntityAI` is an engine class and cannot be
modded (use `ItemBase`, `CarScript`, ...), and `JsonSerializer` writes bool as
0/1, a null array as `[]` and a null object as `{}`; the sync body therefore
lists the parts it includes in `has`.

## Affiliations (hello features `expansion_groups`, `expansion_factions`, `territory_owner`, 0.11.0)

The mod reports the Expansion groups and AI factions and changes them. The protocol version stays 1. Each
feature is set only when its module is loaded (`Affiliations.c`):

| feature | define | adds |
|---|---|---|
| `expansion_groups` | `EXPANSIONMODGROUPS` | the sync part `parties` (in `has`, sent with every sync: `id`, `name`, `owner`, `members` with `guid` and `name`), `player_group_set` |
| `expansion_factions` | `EXPANSIONMODAI` | `faction` and `faction_set` on every player, `factions` in the hello (the registered names, sorted), `player_faction_set` |
| `territory_owner` | `EXPANSIONMODBASEBUILDING` | `territory_owner_set` |

Every command compares `expect` with the current value and runs all its checks before its first write. The
checks run in the order below, and the first failure is the result message.

| command | fields | refusals, in order |
|---|---|---|
| `player_group_set` | `steam_id`, `group_id` (-1 = none), `expect` (current group id as text, `-1` = none) | `player not online`, `group changed meanwhile`, `no change`, `group not found`, `the player owns their group`, `group is full` |
| `player_faction_set` | `steam_id`, `faction` ("" = none), `expect` (current faction or "") | `player not online`, `faction changed meanwhile`, `no change`, `unknown faction`, `the player leads other group members` |
| `territory_owner_set` | `flag`, `guid` (new owner), `expect` (current owner GUID) | `flag not found`, `flag has no territory`, `owner changed meanwhile`, `no change`, `new owner not online` |

`player_group_set` removes the player from the old group, adds the player to the new one as a plain member, saves
both and tells the clients. `player_faction_set` follows COT: none calls `SetGroup(null)`, a faction sets it on
the AI group of the player, or creates that group. For a player who leads an AI group with followers, this
changes the faction of the whole group, as Expansion and COT do; only none is refused then. Expansion saves the faction with the character, and with
Hardline faction persistence it swaps the reputation of the player. `territory_owner_set` adds the new owner as
a member when needed, gives the rank ADMIN (owner), sets the old owner to MEMBER, and changes the owner of the
territory (`DZOAdmin_SetOwnerID`) and of the flag. The territory is stored with the next save of the world.
