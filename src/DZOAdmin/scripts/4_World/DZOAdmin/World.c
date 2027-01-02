// SPDX-FileCopyrightText: 2026 Bernd Zeimetz <bernd@bzed.de>
// SPDX-License-Identifier: AGPL-3.0-or-later

// Reads the game state for the map and carries out the admin actions. All
// engine calls are server-side; every accessor is null-checked.
class DZOAdminWorld
{
	// The id of the vehicle as the game stores it: "v" and the persistent id. A freshly spawned entity has the
	// persistent id 0.0.0.0 until the game assigns one, and all fresh vehicles would share that id; such a vehicle
	// gets "n" and its network id instead, which is unique and stable for the server session. The id of a
	// vehicle therefore changes once, from the "n" to the "v" form (HasVehicleId accepts both).
	static string VehicleId(EntityAI e)
	{
		int b1;
		int b2;
		int b3;
		int b4;
		e.GetPersistentID(b1, b2, b3, b4);
		if (b1 != 0 || b2 != 0 || b3 != 0 || b4 != 0)
		{
			// The "v" keeps ids that start with a minus sign from looking like command line flags.
			return "v" + b1.ToString() + "." + b2.ToString() + "." + b3.ToString() + "." + b4.ToString();
		}
		return NetworkVehicleId(e);
	}

	static string NetworkVehicleId(EntityAI e)
	{
		int low;
		int high;
		e.GetNetworkID(low, high);
		return "n" + low.ToString() + "." + high.ToString();
	}

	// True when id names e: its current id, or its network id (an id dzo got before the persistent id arrived).
	static bool HasVehicleId(EntityAI e, string id)
	{
		if (!e || id == "")
			return false;
		return id == VehicleId(e) || id == NetworkVehicleId(e);
	}

	static PlayerBase FindPlayer(string steamId)
	{
		if (steamId == "")
			return null;
		array<Man> men = new array<Man>;
		GetGame().GetPlayers(men);
		foreach (Man m : men)
		{
			PlayerBase p = PlayerBase.Cast(m);
			if (p && p.GetIdentity() && p.GetIdentity().GetPlainId() == steamId)
				return p;
		}
		return null;
	}

	static CarScript FindVehicle(string id)
	{
		foreach (CarScript c : DZOAdminRegistry.s_Cars)
		{
			if (c && HasVehicleId(c, id))
				return c;
		}
		return null;
	}

	static void CollectPlayers(array<ref DZOAdminPlayer> list)
	{
		array<Man> men = new array<Man>;
		GetGame().GetPlayers(men);
		foreach (Man m : men)
		{
			PlayerBase p = PlayerBase.Cast(m);
			if (!p)
				continue;
			PlayerIdentity id = p.GetIdentity();
			if (!id)
				continue;
			DZOAdminPlayer d = new DZOAdminPlayer();
			d.steam_id = id.GetPlainId();
			d.name = id.GetName();
			d.slot = id.GetPlayerId();
			d.ping = id.GetPingAvg();
			vector pos = p.GetPosition();
			d.x = pos[0];
			d.y = pos[1];
			d.z = pos[2];
			d.yaw = p.GetOrientation()[0];
			d.health = p.GetHealth("GlobalHealth", "Health");
			d.blood = p.GetHealth("GlobalHealth", "Blood");
			d.shock = p.GetHealth("GlobalHealth", "Shock");
			d.alive = p.IsAlive();
			d.unconscious = p.IsUnconscious();
#ifdef EXPANSIONMODAI
			d.faction_set = DZOAdminAffiliations.Faction(p, d.faction);
#endif
			list.Insert(d);
		}
	}

	static void CollectVehicles(array<ref DZOAdminVehicle> list)
	{
		foreach (CarScript c : DZOAdminRegistry.s_Cars)
		{
			// A deleted vehicle stays in the registry until the end of the frame.
			if (!c || c.IsSetForDeletion())
				continue;
			DZOAdminVehicle v = new DZOAdminVehicle();
			v.id = VehicleId(c);
			v.kind = "car";
#ifdef EXPANSIONMODVEHICLE
			if (ExpansionBoatScript.Cast(c))
				v.kind = "boat";
#endif
			v.type = c.GetType();
			vector pos = c.GetPosition();
			v.x = pos[0];
			v.y = pos[1];
			v.z = pos[2];
			v.yaw = c.GetOrientation()[0];
			v.health = c.GetHealth01("", "");
			v.fuel = c.GetFluidFraction(CarFluid.FUEL);
			v.ruined = c.IsRuined();
			v.engine = c.EngineIsOn();
			v.underground = IsUnderground(c);
			v.occupants = new array<string>;
			for (int i = 0; i < c.CrewSize(); i++)
			{
				PlayerBase crew = PlayerBase.Cast(c.CrewMember(i));
				if (crew && crew.GetIdentity())
					v.occupants.Insert(crew.GetIdentity().GetPlainId());
			}
#ifdef EXPANSIONMODVEHICLE
			ExpansionVehicle ev = c.GetExpansionVehicle();
			if (ev)
				v.owner = ev.GetOwnerName();
			DZOAdminKeys.Fill(c, v);
#endif
			DZOAdminDrivers.Fill(c, v);
			list.Insert(v);
		}
#ifdef EXPANSIONMODVEHICLE
		CollectCovers(list);
#endif
		DZOAdminBikes.Collect(list);
		DZOAdminBoats.Collect(list);
	}

#ifdef EXPANSIONMODVEHICLE
	// DayZ Expansion stores a covered vehicle in a file and leaves an ExpansionVehicleCover in the
	// world, which is no CarScript. The cover is reported as the vehicle it holds (its class is the
	// first entry of the cover's netsync data), without health, fuel or crew.
	static void CollectCovers(array<ref DZOAdminVehicle> list)
	{
		foreach (ExpansionEntityStoragePlaceholder p : ExpansionEntityStoragePlaceholder.s_Expansion_AllPlaceholders)
		{
			ExpansionVehicleCover cover = ExpansionVehicleCover.Cast(p);
			if (!cover || cover.IsSetForDeletion() || !cover.m_Expansion_NetsyncData)
				continue;
			string type;
			if (!cover.m_Expansion_NetsyncData.Get(0, type) || type == "")
				continue;
			DZOAdminVehicle v = new DZOAdminVehicle();
			v.id = VehicleId(cover);
			v.kind = "car";
			v.type = type;
			vector pos = cover.GetPosition();
			v.x = pos[0];
			v.y = pos[1];
			v.z = pos[2];
			v.yaw = cover.GetOrientation()[0];
			v.occupants = new array<string>;
			v.owner = cover.Expansion_GetOwnerName();
			v.covered = true;
			list.Insert(v);
		}
	}
#endif

	static void CollectEvents(array<ref DZOAdminEvent> list)
	{
		foreach (EffectArea a : DZOAdminRegistry.s_Areas)
		{
			if (!a)
				continue;
			DZOAdminEvent e = new DZOAdminEvent();
			e.id = "area" + a.GetID();
			e.name = a.GetType();
			e.category = "effect_area";
			vector pos = a.GetPosition();
			e.x = pos[0];
			e.y = pos[1];
			e.z = pos[2];
			e.radius = a.m_Radius;
			e.source = "effect_area";
			list.Insert(e);
		}
	}

	// SpawnableTypes lists the item classes of every loaded mod that are safe to spawn, for dzo's
	// item picker: public (scope 2) classes that can live in an inventory or on the ground, without
	// the ones that crash the server or raise script errors when they are created. Those were
	// found by creating every class on a server, see scripts/test-spawnable.sh (game 1.30). A mod's
	// own broken classes are not known here: run that script for a server with mods.
	static void SpawnableTypes(array<string> list)
	{
		TStringArray roots = {"CfgVehicles", "CfgWeapons", "CfgMagazines"};
		TStringArray unsafe = {
			// crash the server
			"PVCBow", "QuickieBow", "RecurveBow", "GP25", "GP25_Standalone", "M203", "M203_Standalone", "DartGun",
			// script errors
			"Ammo_40mm_Smoke_Black", "Fence", "Groza", "LargeTentBackPack", "LAW", "M249", "RPG7", "Shockpistol",
			"Shockpistol_Black", "TerritoryFlag", "Trumpet", "Watchtower"};
		foreach (string root : roots)
		{
			int n = GetGame().ConfigGetChildrenCount(root);
			for (int i = 0; i < n; i++)
			{
				string name;
				GetGame().ConfigGetChildName(root, i, name);
				if (GetGame().ConfigGetInt(root + " " + name + " scope") != 2)
					continue;
				// Only things that can live in an inventory or on the ground.
				if (root == "CfgVehicles" && !GetGame().IsKindOf(name, "Inventory_Base") && !GetGame().IsKindOf(name, "Clothing_Base"))
					continue;
				if (unsafe.Find(name) > -1)
					continue;
				list.Insert(name);
			}
		}
	}

	// SpawnableVehicles lists the vehicle classes (public cars, boats and helicopters, of every loaded
	// mod) for the vehicle picker of the map.
	static void SpawnableVehicles(array<string> list)
	{
		int n = GetGame().ConfigGetChildrenCount("CfgVehicles");
		for (int i = 0; i < n; i++)
		{
			string name;
			GetGame().ConfigGetChildName("CfgVehicles", i, name);
			if (GetGame().ConfigGetInt("CfgVehicles " + name + " scope") == 2 && GetGame().IsKindOf(name, "Transport"))
				list.Insert(name);
		}
	}

	// ---- actions; each returns "" on success or an error text ----

	static string Message(DZOAdminCommand c)
	{
		string style = "colorAction";
		if (c.style == "blue")
			style = "colorStatusChannel";
		else if (c.style == "important")
			style = "colorImportant";
		else if (c.style == "friendly")
			style = "colorFriendly";
		array<Man> men = new array<Man>;
		if (c.steam_id == "")
		{
			GetGame().GetPlayers(men);
		}
		else
		{
			PlayerBase one = FindPlayer(c.steam_id);
			if (!one)
				return "player not online";
			men.Insert(one);
		}
		int sent = 0;
		foreach (Man m : men)
		{
			PlayerBase p = PlayerBase.Cast(m);
			if (!p || !p.GetIdentity())
				continue;
			if (c.style == "notification")
				NotificationSystem.SendNotificationToPlayerIdentityExtended(p.GetIdentity(), Seconds(c), Title(c), c.text, "");
			else if (c.style == "expansion")
			{
				string failed = SendExpansion(p.GetIdentity(), c);
				if (failed != "")
					return failed;
			}
			else
				p.Message(c.text, style);
			sent++;
		}
		if (sent == 0)
			return "nobody to deliver to";
		return "";
	}

	// An older dzo sends no title or duration: the mod then uses these.
	static string Title(DZOAdminCommand c)
	{
		if (c.title == "")
			return "Server";
		return c.title;
	}

	static int Seconds(DZOAdminCommand c)
	{
		if (c.seconds <= 0)
			return 10;
		return c.seconds;
	}

	// The Expansion notification of the type c.notify_type, or an error text when Expansion is not loaded.
	static string SendExpansion(PlayerIdentity id, DZOAdminCommand c)
	{
#ifdef EXPANSIONMODCORE
		ExpansionNotificationType type = ExpansionNotificationType.TOAST;
		switch (c.notify_type)
		{
		case "baguette": type = ExpansionNotificationType.BAGUETTE; break;
		case "activity": type = ExpansionNotificationType.ACTIVITY; break;
		case "killfeed": type = ExpansionNotificationType.KILLFEED; break;
		case "market": type = ExpansionNotificationType.MARKET; break;
		case "garage": type = ExpansionNotificationType.GARAGE; break;
		}
		ExpansionNotification(Title(c), c.text, "", ARGB(255, 52, 152, 219), Seconds(c), type).Create(id);
		return "";
#else
		return "expansion notifications are not available";
#endif
	}

	static string Teleport(DZOAdminCommand c)
	{
		PlayerBase p = FindPlayer(c.steam_id);
		if (!p)
			return "player not online";
		if (!p.IsAlive())
			return "player is dead";
		if (p.IsInTransport())
			return "player is in a vehicle";
		vector pos;
		if (c.to_steam_id != "")
		{
			PlayerBase to = FindPlayer(c.to_steam_id);
			if (!to)
				return "target player not online";
			pos = to.GetPosition();
		}
		else
		{
			pos[0] = c.x;
			pos[2] = c.z;
			if (c.has_y)
				pos[1] = c.y;
			else
				pos[1] = GetGame().SurfaceY(c.x, c.z);
		}
		p.SetPosition(pos);
		return "";
	}

	static string PlayerKill(DZOAdminCommand c)
	{
		PlayerBase p = FindPlayer(c.steam_id);
		if (!p)
			return "player not online";
		if (!p.IsAlive())
			return "player is already dead";
		p.SetHealth("", "", -1); // what the game's own kill command does
		return "";
	}

	static string PlayerHeal(DZOAdminCommand c)
	{
		PlayerBase p = FindPlayer(c.steam_id);
		if (!p)
			return "player not online";
		if (!p.IsAlive())
			return "player is dead";
		p.DZOAdminHeal();
		return "";
	}

	// Repairs everything the player carries and wears, the parts of an item as well.
	static string PlayerFixGear(DZOAdminCommand c)
	{
		PlayerBase p = FindPlayer(c.steam_id);
		if (!p)
			return "player not online";
		if (!p.IsAlive())
			return "player is dead";
		p.FixAllInventoryItems(); // health, wetness, temperature and frost of every item
		array<EntityAI> items = new array<EntityAI>;
		p.GetInventory().EnumerateInventory(InventoryTraversalType.INORDER, items);
		foreach (EntityAI item : items)
			RepairEntity(item); // and the damage zones
		return "";
	}

	// The most stacks one spawn makes: a quantity of 20 bricks is as many stacks as the stack size needs.
	static const int MAX_STACKS = 50;

	// The height of the ground at x/z, or of the water above it: where a boat floats.
	static float RestY(float x, float z)
	{
		float y = GetGame().SurfaceY(x, z);
		float depth = GetGame().GetWaterDepth(Vector(x, y, z));
		if (depth > 0)
			y += depth;
		return y;
	}

	// The highest surface at x/z: the ground or the water, or a road, rock or roof on top of it. A vehicle put below
	// that is inside the object: the physics throws it out, or drops it through the world, where the game deletes it.
	static float TopY(float x, float z)
	{
		return Math.Max(RestY(x, z), GetGame().SurfaceRoadY(x, z));
	}

	// How far below the surface a vehicle has to sit before it counts as under the map. The origin of a vehicle
	// standing on the ground is within a few centimetres of the surface, and one parked under a bridge or a roof is
	// below the road above it but not below the ground: the plain surface decides, not TopY.
	static const float UNDERGROUND_MARGIN = 0.5;

	static bool IsUnderground(EntityAI e)
	{
		if (!e)
			return false;
		vector pos = e.GetPosition();
		return pos[1] < GetGame().SurfaceY(pos[0], pos[2]) - UNDERGROUND_MARGIN;
	}

	// The distance from the origin of a vehicle to the underside of its collision box, upright: the origin sits this
	// far above the surface when the box rests on it. The origin of a car is at the centre of the body, a
	// helicopter's is somewhere else, so a fixed lift is not right for all. 1 m when the vehicle has no box. A box
	// that reaches to the origin or above it (a flipped vehicle reports one) gives no lift: a negative offset would
	// put the vehicle into the ground, so it is clamped at 0 like the lock offset in Keys.c.
	static float BottomOffset(EntityAI e)
	{
		vector minMax[2];
		if (!e || !e.GetCollisionBox(minMax))
			return 1.0;
		return Math.Max(0.0, -minMax[0][1]);
	}

	// How far above the resting height a vehicle is dropped: it settles on its suspension from there.
	static const float DROP_CLEARANCE = 0.3;

	// The point on the ground at x/z.
	static vector GroundAt(float x, float z)
	{
		return Vector(x, GetGame().SurfaceY(x, z), z);
	}

	// Spawns an item for a player (target inventory, hands or ground), or on the ground at x/z when no
	// player is named. A quantity above what a stack holds makes more stacks, up to MAX_STACKS.
	static string SpawnItem(DZOAdminCommand c, DZOAdminConfig cfg)
	{
		if (!cfg.SpawnAllowed(c.type))
			return "class not allowed";
		if (!GetGame().ConfigIsExisting("CfgVehicles " + c.type) && !GetGame().ConfigIsExisting("CfgWeapons " + c.type) && !GetGame().ConfigIsExisting("CfgMagazines " + c.type))
			return "unknown class";
		PlayerBase p = null;
		vector pos;
		string target = c.target;
		if (c.steam_id != "")
		{
			p = FindPlayer(c.steam_id);
			if (!p)
				return "player not online";
			if (!p.IsAlive())
				return "player is dead";
			pos = p.GetPosition();
		}
		else
		{
			pos = GroundAt(c.x, c.z);
			target = "ground";
		}
		// quantity: -1 = leave what the game makes, -2 = one full stack (the class's own maximum), 0 or more is
		// passed to SetQuantity (0 makes the item empty; a class that cannot exist empty is deleted by the game).
		bool fill = c.quantity == -2;
		bool keep = c.quantity < 0 && !fill;
		float left = c.quantity;
		int made = 0;
		while (true)
		{
			EntityAI item = null;
			if (p && target == "hands" && made == 0)
			{
				item = p.GetHumanInventory().CreateInHands(c.type);
			}
			else if (p && target != "ground")
			{
				item = p.GetInventory().CreateInInventory(c.type);
			}
			// Full inventory or "ground": drop it at the player's feet.
			if (!item)
				item = EntityAI.Cast(GetGame().CreateObjectEx(c.type, pos, ECE_PLACE_ON_SURFACE));
			if (!item)
			{
				if (made == 0)
					return "could not create the item";
				return "made " + made.ToString() + " stacks, then the world refused more";
			}
			made++;
			ItemBase ib = ItemBase.Cast(item);
			float max = 0;
			if (ib)
				max = ib.GetQuantityMax();
			if (ib && fill)
			{
				if (max > 0)
					ib.SetQuantity(max);
				left = 0;
			}
			else if (ib && !keep)
			{
				if (made == 1 && max > 0 && Math.Ceil(left / max) > MAX_STACKS)
				{
					GetGame().ObjectDelete(item);
					return "that quantity needs more than " + MAX_STACKS.ToString() + " stacks of " + max.ToString();
				}
				float q = left;
				if (max > 0 && q > max)
					q = max;
				ib.SetQuantity(q);
				left = left - q;
			}
			if (c.health > 0 && c.health <= 1)
				item.SetHealth01("", "", c.health);
			// The game's own debug spawn: every item class that needs parts to be usable knows them. When
			// that leaves the item bare, fit the parts found in the configs (DZOAdminKits).
			if (c.attachments)
			{
				item.OnDebugSpawn();
				if (item.GetInventory().AttachmentCount() == 0)
					DZOAdminKits.Fit(item, 0);
			}
			if (left <= 0 || max <= 0)
				return "";
		}
		return "";
	}

	// Spawns a vehicle on the ground at x/z, the way the game's debug spawn makes it: with its parts, fuel
	// and the tools to repair it. A boat is created on the water. Any other vehicle is created above the
	// surface and then set down by its collision box (PlaceVehicle, as a move does): the origin of a truck is
	// far above the bottom of its box, so an origin height alone puts its underside into the road, and the
	// game deletes a vehicle that falls through the world.
	static string SpawnVehicle(DZOAdminCommand c, DZOAdminConfig cfg)
	{
		if (!cfg.SpawnAllowed(c.type))
			return "class not allowed";
		if (!GetGame().ConfigIsExisting("CfgVehicles " + c.type) || !GetGame().IsKindOf(c.type, "Transport"))
			return "not a vehicle class";
		EntityAI v;
		if (GetGame().IsKindOf(c.type, "BoatScript"))
			v = EntityAI.Cast(GetGame().CreateObjectEx(c.type, Vector(c.x, RestY(c.x, c.z), c.z), ECE_PLACE_ON_SURFACE | ECE_CREATEPHYSICS | ECE_UPDATEPATHGRAPH));
		else
			v = EntityAI.Cast(GetGame().CreateObjectEx(c.type, Vector(c.x, TopY(c.x, c.z) + 0.5, c.z), ECE_CREATEPHYSICS | ECE_UPDATEPATHGRAPH));
		if (!v)
			return "could not create the vehicle";
		if (!GetGame().IsKindOf(c.type, "BoatScript"))
			PlaceVehicle(v, c.x, c.z);
		v.OnDebugSpawn();
		// A vehicle that an admin spawns is no loot of the economy: types.xml gives most classes a few seconds of
		// lifetime, and the economy deletes such an object once its cleanup runs, which needs a connected player.
		// The lifetime of the class comes from types.xml (EntityAI.GetLifetimeMax: "default is from DB") and the
		// object has it already. Only a shorter one is raised to a day: a server that gives its vehicles a longer
		// lifetime keeps that one.
		if (v.GetLifetimeMax() < 86400)
		{
			v.SetLifetimeMax(86400);
			v.SetLifetime(86400);
		}
		return "";
	}

	static void RepairEntity(EntityAI e)
	{
		TStringArray zones = new TStringArray;
		e.GetDamageZones(zones);
		e.SetHealthMax("", "");
		foreach (string z : zones)
			e.SetHealthMax(z, "");
	}

	// ChargeBattery fills one battery of a vehicle to full, as ChargeLock (Bases.c) does with the battery of a
	// codelock. It must run after RepairEntity: the game lowers the energy a battery stores with its damage, so
	// a charge before the repair would stay below full. Only a VehicleBattery carries the energy of a vehicle:
	// CarBattery, TruckBattery, AircraftBattery, and the vehicles of DayZ Expansion carry the vanilla ones.
	// The cast decides, not IsKindOf: the config has no class named VehicleBattery, only the scripts have one,
	// so IsKindOf("VehicleBattery") is false for every battery.
	protected static void ChargeBattery(EntityAI part)
	{
		VehicleBattery battery = VehicleBattery.Cast(part);
		if (!battery)
			return;
		ComponentEnergyManager em = battery.GetCompEM();
		if (!em)
			return;
		em.SetEnergy0To1(1);
		battery.SetSynchDirty();
	}

	// RepairParts repairs the attached parts of a vehicle that the scope names, and fills the batteries among
	// them afterwards. The scopes are those of VehicleRepair: all, parts (everything but a wheel) and wheels.
	static void RepairParts(EntityAI vehicle, string scope)
	{
		GameInventory inv = vehicle.GetInventory();
		for (int i = 0; inv && i < inv.AttachmentCount(); i++)
		{
			EntityAI part = inv.GetAttachmentFromIndex(i);
			if (!part)
				continue;
			bool wheel = part.IsKindOf("CarWheel");
			if (!(scope == "all" || (scope == "wheels" && wheel) || (scope == "parts" && !wheel)))
				continue;
			RepairEntity(part);
			ChargeBattery(part);
		}
	}

	// Fits parts into the slots that are empty. A vehicle of the same class is created out of sight and
	// given its debug-spawn parts (what vanilla's own admin tools do); whatever it carries in a slot
	// that is empty on the real vehicle is created there as well, then the donor is deleted again.
	static void AddMissingParts(EntityAI e)
	{
		vector pos = e.GetPosition();
		pos[1] = pos[1] + 500;
		EntityAI donor = EntityAI.Cast(GetGame().CreateObjectEx(e.GetType(), pos, ECE_NONE));
		if (!donor)
			return;
		donor.OnDebugSpawn();
		GameInventory src = donor.GetInventory();
		GameInventory dst = e.GetInventory();
		for (int i = 0; src && dst && i < src.AttachmentCount(); i++)
		{
			EntityAI part = src.GetAttachmentFromIndex(i);
			if (!part)
				continue;
			// The slot the donor fits the part into, not the first slot the part could go into: a
			// headlight fits two slots and a car has one of each.
			InventoryLocation loc = new InventoryLocation();
			if (!part.GetInventory().GetCurrentInventoryLocation(loc) || loc.GetType() != InventoryLocationType.ATTACHMENT)
				continue;
			int slot = loc.GetSlot();
			if (!dst.FindAttachment(slot))
				dst.CreateAttachmentEx(part.GetType(), slot);
		}
		FillWheelSlots(e, donor);
		GetGame().ObjectDelete(donor);
	}

	// Every wheel slot the vehicle's config lists (the four wheels and the spare, where it has them)
	// gets a wheel: the debug spawn may leave one out. The wheel class comes from the wheels the
	// vehicle or the donor carries; each is tried in the empty slot until one fits.
	protected static void FillWheelSlots(EntityAI e, EntityAI donor)
	{
		TStringArray types = new TStringArray;
		GameInventory src = donor.GetInventory();
		GameInventory dst = e.GetInventory();
		for (int i = 0; i < dst.AttachmentCount(); i++)
		{
			EntityAI w = dst.GetAttachmentFromIndex(i);
			if (w && w.IsKindOf("CarWheel") && types.Find(w.GetType()) < 0)
				types.Insert(w.GetType());
		}
		for (int j = 0; j < src.AttachmentCount(); j++)
		{
			EntityAI dw = src.GetAttachmentFromIndex(j);
			if (dw && dw.IsKindOf("CarWheel") && types.Find(dw.GetType()) < 0)
				types.Insert(dw.GetType());
		}
		if (types.Count() == 0)
			return;
		TStringArray names = new TStringArray;
		GetGame().ConfigGetTextArray("CfgVehicles " + e.GetType() + " attachments", names);
		foreach (string name : names)
		{
			if (!name.Contains("Wheel"))
				continue;
			int slot = InventorySlots.GetSlotIdFromString(name);
			if (slot == InventorySlots.INVALID || dst.FindAttachment(slot))
				continue;
			foreach (string type : types)
			{
				if (dst.CreateAttachmentEx(type, slot))
					break;
			}
		}
	}

	// Stands a vehicle upright where it is, keeping its heading, at rest. It keeps its own height
	// when that is above the surface (a vehicle under a roof or on a bridge stays there), and is lifted to
	// DROP_CLEARANCE above the resting height of its collision box when it is below (anything else stands on the
	// highest surface). A vehicle that is under the map is lifted to the plain ground under it, not to a road that
	// another object puts above that spot. A boat keeps the lift it always had (1 m above the water it floats on, no
	// velocity reset, as the game's own boat flip): the collision box of a boat does not give its floating height.
	static void FlipEntity(EntityAI e)
	{
		vector pos = e.GetPosition();
		bool boat = BoatScript.Cast(e) != null;
		if (boat)
		{
			pos[1] = Math.Max(pos[1], RestY(pos[0], pos[2])) + 1.0;
		}
		else
		{
			float surface;
			if (IsUnderground(e))
			{
				surface = TopY(pos[0], pos[2]);
			}
			else
			{
				// A vehicle that settled a little below the terrain has an object above it: its height above the
				// ground is where a road surface over it is looked for (UNDER: the underside of a bridge or a roof).
				float from = Math.Max(pos[1], GetGame().SurfaceY(pos[0], pos[2])) + 0.5;
				surface = Math.Max(RestY(pos[0], pos[2]), GetGame().SurfaceRoadY3D(pos[0], from, pos[2], RoadSurfaceDetection.UNDER));
			}
			pos[1] = Math.Max(pos[1], surface + BottomOffset(e) + DROP_CLEARANCE);
		}
		float yaw = e.GetOrientation()[0];
		WakeVehicle(e);
		e.SetPosition(pos);
		e.SetOrientation(Vector(yaw, 0, 0));
		SyncVehicle(e);
		Physics ph = e.GetPhysics();
		if (ph && !boat)
			ph.SetVelocity("0 0 0");
		if (!boat)
			dBodySetAngularVelocity(e, "0 0 0");
		dBodyActive(e, ActiveState.ACTIVE);
		SettleBike(e);
		SyncUntilRest(e);
	}

	// Puts an unoccupied motorbike or bicycle on its kickstand so that it stays where a flip or a move put it. A bike
	// on its side keeps its fallen state when only its pose is set (Motorbike.IsFallen stays true, and a light
	// bicycle simply lies down again), so a fallen one is picked up first, which clears that state. Picking up a light
	// bicycle can leave it spinning: the velocities are cleared again afterwards. A bike someone sits on is left
	// alone: the kickstand of a bike with crew is the rider's business.
	protected static void StandBike(EntityAI e)
	{
		Motorbike bike = Motorbike.Cast(e);
		if (!bike || bike.HasCrew())
			return;
		if (bike.IsFallen())
		{
			bike.PickUp();
			Physics ph = bike.GetPhysics();
			if (ph)
				ph.SetVelocity("0 0 0");
			dBodySetAngularVelocity(bike, "0 0 0");
		}
		bike.SetKickstand(1.0);
	}

	// How long after a placement a bike is looked at again: it settles on its suspension for a moment, and on a slope
	// a light bicycle can end up lying on its side while it does (the probe saw one lie down after a move and stay
	// down), which the kickstand set at the moment of the placement cannot prevent.
	static const int BIKE_SETTLE_MS = 2000;

	// SettleBike stands a bike up now and comes back to it once it has settled: the second look picks up a bike that
	// fell over in between. Any other vehicle, and a bike with crew, is left alone (later).
	protected static void SettleBike(EntityAI e)
	{
		if (!Motorbike.Cast(e))
			return;
		StandBike(e);
		GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(DZOAdminWorld.StandBikeLater, BIKE_SETTLE_MS, false, e);
	}

	// StandBike after the settle time, from the game's call queue: the vehicle may be deleted by then.
	static void StandBikeLater(EntityAI e)
	{
		if (!e)
			return;
		StandBike(e);
		SyncVehicle(e);
	}

	protected static void FillFluid(CarScript car, CarFluid fluid)
	{
		float missing = car.GetFluidCapacity(fluid) * (1 - car.GetFluidFraction(fluid));
		if (missing > 0)
			car.Fill(fluid, missing);
	}

	static string VehicleRepair(DZOAdminCommand c)
	{
		string scope = c.scope;
		if (scope == "")
			scope = "all";
		CarScript car = FindVehicle(c.vehicle);
		if (!car)
		{
			MotorbikeScript bike = DZOAdminBikes.Find(c.vehicle);
			if (bike)
				return DZOAdminBikes.Repair(bike, scope);
			BoatScript boat = DZOAdminBoats.Find(c.vehicle);
			if (boat)
				return DZOAdminBoats.Repair(boat, scope);
			return "vehicle not found";
		}
		if (scope == "all" || scope == "missing")
			AddMissingParts(car);
		if (scope == "all" || scope == "engine")
			RepairEntity(car);
		if (scope == "all" || scope == "parts" || scope == "wheels")
			RepairParts(car, scope);
		if (scope == "all" || scope == "fluids")
		{
			FillFluid(car, CarFluid.FUEL);
			FillFluid(car, CarFluid.OIL);
			FillFluid(car, CarFluid.BRAKE);
			FillFluid(car, CarFluid.COOLANT);
		}
		return "";
	}

	static string VehicleFlip(DZOAdminCommand c)
	{
		CarScript car = FindVehicle(c.vehicle);
		if (car)
		{
			FlipEntity(car);
			return "";
		}
		MotorbikeScript bike = DZOAdminBikes.Find(c.vehicle);
		if (bike)
		{
			FlipEntity(bike);
			return "";
		}
		BoatScript boat = DZOAdminBoats.Find(c.vehicle);
		if (boat)
		{
			FlipEntity(boat);
			return "";
		}
		return "vehicle not found";
	}

	// How long the crew and the vehicle take no damage after a move with players inside: the landing and
	// the physics settling can hurt them otherwise.
	static const int MOVE_PROTECT_MS = 3000;

	// Wakes the physics of a vehicle before the server moves it. Measured with a 1.30 client: a parked (sleeping) car
	// that was moved and synchronized once reached the client after 30 m, but not after 60 m or more; the client then
	// kept it at the old place for good. An awake car arrived. So a vehicle is woken, placed and synchronized, as COT
	// does it, and synchronized again until it is at rest (SyncUntilRest).
	protected static void WakeVehicle(EntityAI e)
	{
		if (!dBodyIsActive(e))
			dBodyActive(e, ActiveState.ACTIVE);
	}

	// How often and for how long a placed vehicle is synchronized again (SyncUntilRest): every SYNC_MS, at least
	// SYNC_MIN times (it needs a moment to start dropping) and at most SYNC_MAX times.
	static const int SYNC_MS = 500;
	static const int SYNC_MIN = 4;
	static const int SYNC_MAX = 20;
	// Slower than this (m/s) a vehicle is at rest.
	static const float SYNC_REST_SPEED = 0.05;

	// Keeps telling the clients where a placed vehicle is while it drops onto the surface and settles, the last
	// time when it is at rest. The vehicle itself is not touched, so this is safe with players inside.
	protected static void SyncUntilRest(EntityAI e)
	{
		GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(DZOAdminWorld.SyncStep, SYNC_MS, false, e, 1);
	}

	// One step of SyncUntilRest, from the game's call queue: the vehicle may be deleted by then. Someone at the
	// wheel may drive off, and the simulation of a driven vehicle reaches the clients by itself.
	static void SyncStep(EntityAI e, int step)
	{
		Transport t = Transport.Cast(e);
		if (!t || t.IsSetForDeletion())
			return;
		t.Synchronize();
		if (step >= SYNC_MAX)
			return;
		if (step >= SYNC_MIN && (t.CrewDriver() || !dBodyIsActive(t) || GetVelocity(t).Length() < SYNC_REST_SPEED))
			return;
		GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(DZOAdminWorld.SyncStep, SYNC_MS, false, e, step + 1);
	}

	// Tells the clients where a vehicle the server has moved now is: the simulation of a vehicle
	// nobody sits in does not run, so a move of it reaches the clients only through this
	// (Transport.Synchronize), not by itself.
	static void SyncVehicle(EntityAI e)
	{
		Transport t;
		if (Class.CastTo(t, e))
			t.Synchronize();
	}

	// Puts a vehicle upright on the ground at x/z, at rest, keeping its heading, with the underside of its collision
	// box DROP_CLEARANCE above the surface (TopY, the highest surface). A boat keeps its old placement, 1 m above
	// RestY (it floats, also under a bridge): the collision box of a boat does not give its floating height.
	// Used by SpawnVehicle and VehicleMove.
	static void PlaceVehicle(EntityAI e, float x, float z)
	{
		vector pos;
		if (BoatScript.Cast(e))
			pos = Vector(x, RestY(x, z) + 1.0, z);
		else
			pos = Vector(x, TopY(x, z) + BottomOffset(e) + DROP_CLEARANCE, z);
		float yaw = e.GetOrientation()[0];
		WakeVehicle(e);
		e.SetPosition(pos);
		e.SetOrientation(Vector(yaw, 0, 0));
		SyncVehicle(e);
		Physics ph = e.GetPhysics();
		if (ph)
			ph.SetVelocity("0 0 0");
		dBodySetAngularVelocity(e, "0 0 0");
		dBodyActive(e, ActiveState.ACTIVE);
		SettleBike(e);
		SyncUntilRest(e);
	}

	// Puts a vehicle on the ground at x/z, upright, at rest, keeping its heading. A vehicle with players
	// inside goes at most move_occupied_max metres (they stay seated and the client keeps its terrain), and
	// the crew and the vehicle take no damage for MOVE_PROTECT_MS.
	static string VehicleMove(DZOAdminCommand c, DZOAdminConfig cfg)
	{
		EntityAI e;
		array<PlayerBase> crew = new array<PlayerBase>;
		CarScript car = FindVehicle(c.vehicle);
		if (car)
		{
			e = car;
			for (int i = 0; i < car.CrewSize(); i++)
			{
				PlayerBase p = PlayerBase.Cast(car.CrewMember(i));
				if (p)
					crew.Insert(p);
			}
		}
		else
		{
			MotorbikeScript bike = DZOAdminBikes.Find(c.vehicle);
			if (bike)
			{
				e = bike;
				for (int j = 0; j < bike.CrewSize(); j++)
				{
					PlayerBase bp = PlayerBase.Cast(bike.CrewMember(j));
					if (bp)
						crew.Insert(bp);
				}
			}
			else
			{
				BoatScript boat = DZOAdminBoats.Find(c.vehicle);
				if (boat)
				{
					e = boat;
					for (int k = 0; k < boat.CrewSize(); k++)
					{
						PlayerBase wp = PlayerBase.Cast(boat.CrewMember(k));
						if (wp)
							crew.Insert(wp);
					}
				}
			}
		}
		if (!e)
			return "vehicle not found";
		float size = GetGame().GetWorld().GetWorldSize();
		if (c.x < 0 || c.z < 0 || c.x > size || c.z > size)
			return "position is outside the world";
		vector from = e.GetPosition();
		if (crew.Count() > 0)
		{
			if (cfg.move_occupied_max <= 0)
				return "vehicle has players inside and moving those is switched off";
			if (vector.Distance(Vector(from[0], 0, from[2]), Vector(c.x, 0, c.z)) > cfg.move_occupied_max)
				return "too far with players inside (at most " + cfg.move_occupied_max.ToString() + " m)";
		}

		// Damage off first, so nothing between the move and the end of the protection counts.
		array<PlayerBase> restore = new array<PlayerBase>;
		foreach (PlayerBase m : crew)
		{
			if (m.GetAllowDamage())
			{
				m.SetAllowDamage(false);
				restore.Insert(m);
			}
		}
		bool restoreVehicle = e.GetAllowDamage();
		if (restoreVehicle)
			e.SetAllowDamage(false);

		PlaceVehicle(e, c.x, c.z);

		if (restore.Count() > 0 || restoreVehicle)
			GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(DZOAdminWorld.EndMoveProtection, MOVE_PROTECT_MS, false, e, restore, restoreVehicle);
		return "";
	}

	// Switches the damage on again for whoever VehicleMove switched it off. The objects may be gone by now.
	static void EndMoveProtection(EntityAI vehicle, array<PlayerBase> crew, bool restoreVehicle)
	{
		if (restoreVehicle && vehicle)
			vehicle.SetAllowDamage(true);
		foreach (PlayerBase p : crew)
		{
			if (p)
				p.SetAllowDamage(true);
		}
	}

	// DayZ 1.30 crashes the server about 19 seconds after the ObjectDelete of a vehicle a player sits in
	// (reproduced twice on a stable 1.30 server; Bohemia tracks the crash as
	// https://report.bistudio.com/issues/DZG-3111, and it must be fixed in DayZ). A vehicle with crew
	// inside is therefore never deleted, whatever the command asks for.
	static string VehicleDelete(DZOAdminCommand c)
	{
		CarScript car = FindVehicle(c.vehicle);
		if (!car)
		{
			MotorbikeScript bike = DZOAdminBikes.Find(c.vehicle);
			if (bike)
			{
				if (bike.HasCrew())
					return "vehicle has crew inside";
				GetGame().ObjectDelete(bike);
				return "";
			}
			BoatScript boat = DZOAdminBoats.Find(c.vehicle);
			if (boat)
			{
				if (boat.HasCrew())
					return "vehicle has crew inside";
				GetGame().ObjectDelete(boat);
				return "";
			}
			return "vehicle not found";
		}
		if (car.HasCrew())
			return "vehicle has crew inside";
		GetGame().ObjectDelete(car);
		return "";
	}
}
