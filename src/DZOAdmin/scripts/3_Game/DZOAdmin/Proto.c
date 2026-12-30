// SPDX-FileCopyrightText: 2026 Bernd Zeimetz <bernd@bzed.de>
// SPDX-License-Identifier: AGPL-3.0-or-later

// Wire types of the dzo <-> dzo-admin protocol. They are serialised with
// JsonSerializer, so every public field is a JSON key with the same name.
// Positions are plain x/y/z floats (no vector) to keep the JSON flat. The Go
// side (internal/admin/proto.go) mirrors these classes field by field.

class DZOAdminPlayer
{
	string steam_id;
	string name;
	int slot;
	int ping;
	float x;
	float y;
	float z;
	float yaw;
	float health;
	float blood;
	float shock;
	bool alive;
	bool unconscious;
	string faction;      // DayZ Expansion AI: the faction name, "" when none
	bool faction_set;    // true when the mod reports a faction (Expansion AI is loaded)
}

class DZOAdminPartyMember
{
	string guid;         // BI GUID (PlayerIdentity.GetId())
	string name;
}

// A DayZ Expansion group (party).
class DZOAdminParty
{
	int id;
	string name;
	string owner;        // BI GUID of the owner
	ref array<ref DZOAdminPartyMember> members;
}

class DZOAdminVehicle
{
	string id;
	string kind;       // car, motorbike, boat
	string type;
	float x;
	float y;
	float z;
	float yaw;
	float health;
	float fuel;
	bool ruined;
	bool engine;
	ref array<string> occupants;
	string owner;      // DayZ Expansion: the name on the key chain, when it is loaded
	bool covered;      // DayZ Expansion: stored under a cover, only its class and place are known
	bool underground;         // the vehicle is more than DZOAdminWorld.UNDERGROUND_MARGIN below the ground at its x/z
	bool stored;              // DayZ Expansion: stored in the virtual garage, not in the world
	string stored_by;         // DayZ Expansion: the BI GUID (the hashed Steam ID, PlayerIdentity.GetId()) of the player whose garage holds it
	int territory_id;         // DayZ Expansion: the territory of the garage (0 = none)
	ref array<string> owners; // DayZ Expansion: the BI GUIDs of the players that may retrieve it
	bool broken;              // DayZ Expansion: a missing entity-storage file (it can never come back)
	bool locked;              // DayZ Expansion (feature vehicle_keys): the vehicle is locked (also forced locked)
	bool keyed;               // DayZ Expansion (feature vehicle_keys): a key is paired to the vehicle
	string driver;       // Steam ID of the last player in the driver's seat since the mod started, "" when none
	string driver_name;  // that player's name when they sat down
	float driven_ago;    // seconds since then; 0 while they sit there
}

class DZOAdminKV
{
	string k;
	string v;
}

class DZOAdminPoint
{
	float x;
	float z;
}

class DZOAdminMarker
{
	string layer;
	string id;
	string shape;
	float x;
	float y;
	float z;
	float radius;
	ref array<ref DZOAdminPoint> points;
	string icon;
	string color;
	string label;
	ref array<ref DZOAdminKV> props;
	int ttl;
	string visibility;
	string source;
}

class DZOAdminLayer
{
	string name;
	string icon;
	string color;
	string visibility;
}

class DZOAdminEvent
{
	string id;
	string name;
	string category;
	float x;
	float y;
	float z;
	float radius;
	string source;
}

class DZOAdminTypes
{
	string hash;
	int offset;
	int total;
	ref array<string> names;
}

class DZOAdminResult
{
	string id;
	bool ok;
	string message;
}

// One class for every command so the reply parses with a single type. dzo
// sends all fields; the ones a kind does not use stay at their zero value.
class DZOAdminCommand
{
	string id;
	string kind;       // message, teleport, player_kill, player_heal, player_fixgear, spawn_item, spawn_vehicle, vehicle_repair, vehicle_flip, vehicle_move, vehicle_delete, vehicle_uncover, vehicle_unlock, vehicle_unregister_key, flag_raise, flag_charge, territory_member_add, territory_member_remove, base_destroy, player_group_set, player_faction_set, territory_owner_set
	string steam_id;   // target player, "" = everyone (message), the ground at x/z (spawn_item)
	string to_steam_id; // teleport to this player
	string text;
	string style;      // message: chat (yellow), action (the same), blue, important (red), friendly (green), notification, expansion
	string notify_type; // message, style expansion: toast, baguette, activity, killfeed, market, garage
	string title;      // message, notification and expansion: the heading
	int seconds;       // message, notification and expansion: how long it stays on screen
	string type;       // spawn_item, spawn_vehicle: class name
	float quantity;    // spawn_item: 0 = as the game makes it, below 0 = max (a full stack)
	bool attachments;
	float health;      // 0..1, 0 = default
	string target;     // spawn_item: inventory, hands, ground
	float x;
	float y;
	float z;
	bool has_y;
	string vehicle;    // vehicle id (vehicle_move: x/z is where it goes)
	string flag;       // flag_raise, flag_charge, territory_member_add/remove, base_destroy: the id of the flag (the id of its marker)
	string guid;       // territory_member_add/remove: the BI GUID of the member (the hashed Steam ID Expansion keys a member by); territory_owner_set: the BI GUID of the new owner
	string scope;      // vehicle_repair: all, engine, parts, wheels, fluids, missing
	bool force;        // vehicle_delete: ignored since 0.9.1, a vehicle with crew inside is never deleted
	int group_id;      // player_group_set: the Expansion group to put the player in, -1 = none
	string faction;    // player_faction_set: the AI faction name (West, Raiders, ...), "" = none
	string expect;     // player_group_set, player_faction_set, territory_owner_set: the value dzo saw (group id as text, faction name, owner GUID); a different current value refuses the change
}

// One thing that happened in the game (kills, deaths, joins, building, ...). The mod numbers them with
// seq, so a batch that is sent again because the reply was lost is not counted twice. The actor is the
// player who did it (steam_id, name, ai), the target the one it happened to; a position is only valid
// with has_pos. Which fields a kind fills is in the README.
class DZOAdminFeedEvent
{
	int seq;
	string kind;       // kill, death, connect, disconnect, build, repair, dismantle, destroy, lock_cut, flag_raised, flag_lowered, stash_buried, stash_dug_up, base_destroyed, dropped
	string steam_id;
	string name;
	bool ai;           // the actor is a DayZ Expansion AI
	string target_steam_id;
	string target_name;
	bool target_ai;
	bool has_pos;
	float x;
	float y;
	float z;
	string weapon;     // display name of the weapon, the vehicle or the tool
	float distance;    // metres from the shooter to the victim; 0 for melee and vehicles
	string object;     // the class of the killer object, the part built or repaired, the stashed item, the count of a base_destroyed
	string cause;      // death: self, infected, animal, explosion, vehicle, other
	string text;       // the class of the base object or flag; for dropped the number of events lost
	// The id of the base object a build or repair happened on: the id of its map marker, the same one dzo joins
	// its structure records by. Only a build and a repair of a territory flag or a rebuilt house carry one.
	string oid;
}

class DZOAdminSync
{
	string token;
	int protocol;
	string mod_version;
	string world;
	int seq;
	bool hello;
	// With the hello: what the mod can do beyond the basics, "expansion" when Expansion is loaded.
	ref array<string> features;
	// The in-game time of day in minutes since midnight; sent with every request, listed in `has` as "clock".
	int clock;
	// The JSON writer turns a null array into [], so the parts that are
	// really included are listed here: players, vehicles, markers, events.
	ref array<string> has;
	// The game events since the last successful sync; "feed" is in `has` when there are any.
	ref array<ref DZOAdminFeedEvent> feed;
	ref array<ref DZOAdminPlayer> players;
	// DayZ Expansion groups, with every sync when Expansion Groups is loaded; "parties" is in `has`.
	ref array<ref DZOAdminParty> parties;
	// With the hello: the names of the registered Expansion AI factions.
	ref array<string> factions;
	ref array<ref DZOAdminVehicle> vehicles;
	ref array<ref DZOAdminMarker> markers;
	ref array<ref DZOAdminLayer> layers;
	ref array<ref DZOAdminEvent> events;
	ref DZOAdminTypes types;
	ref DZOAdminTypes vehicle_types;
	ref array<ref DZOAdminResult> results;
}

class DZOAdminReply
{
	bool ok;
	string error;
	int protocol;
	ref array<ref DZOAdminCommand> commands;
	// dzo asks for the hello (with the world name) again, e.g. after dzo serve restarted.
	bool hello;
	// dzo lost a part of the class list and wants it again from the start.
	bool resend_types;
}
