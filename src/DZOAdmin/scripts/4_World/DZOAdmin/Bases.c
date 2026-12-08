// SPDX-FileCopyrightText: 2026 Bernd Zeimetz <bernd@bzed.de>
// SPDX-License-Identifier: AGPL-3.0-or-later

// The actions on a territory flag: charge the batteries of its codelocks, delete everything inside its radius,
// and, with DayZ Expansion, edit the members of its territory. Every command names a flag by the id dzo has
// for it (DZOAdminFlags.FlagId), so they all start with FindFlag. The radius is Expansion's TerritorySize for a
// flag that holds a territory, else the vanilla refresher radius; only the member kinds need a territory.

// One destroy that runs. It holds the objects it still has to delete, in the order it deletes them, and
// takes DESTROY_BATCH of them every DESTROY_INTERVAL_MS from the game's call queue: a base of a thousand
// objects does not stop the server for a second, and a dzo restart does not stop the destroy. A server
// restart in the middle does stop it; the flag goes last, so it still stands and the admin can run it again.
class DZOAdminDestroyJob
{
	static const int DESTROY_BATCH = 20;
	static const int DESTROY_INTERVAL_MS = 1000;

	protected string m_FlagId;
	protected string m_Name;
	protected vector m_Pos;
	protected ref array<Object> m_Targets = new array<Object>;
	// m_Next is the index of the next target, so what is left is Count() - m_Next.
	protected int m_Next;
	protected int m_Deleted;

	void DZOAdminDestroyJob(string flagId, string name, vector pos)
	{
		m_FlagId = flagId;
		m_Name = name;
		m_Pos = pos;
	}

	string FlagId()
	{
		return m_FlagId;
	}

	string Name()
	{
		return m_Name;
	}

	vector Pos()
	{
		return m_Pos;
	}

	void Add(Object o)
	{
		if (o)
			m_Targets.Insert(o);
	}

	int Total()
	{
		return m_Targets.Count();
	}

	int Deleted()
	{
		return m_Deleted;
	}

	int Remaining()
	{
		return m_Targets.Count() - m_Next;
	}

	void Start()
	{
		GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).CallLater(this.Tick, DESTROY_INTERVAL_MS, true);
	}

	void Stop()
	{
		GetGame().GetCallQueue(CALL_CATEGORY_SYSTEM).Remove(this.Tick);
	}

	// Tick deletes the next batch. Every target is checked again before it goes: one that no longer exists,
	// a vehicle that got crew inside (a delete crashes the 1.30 server, DZG-3111) or a body that got an
	// identity meanwhile is skipped, and the job goes on with the next one.
	protected void Tick()
	{
		int tried = 0;
		while (tried < DESTROY_BATCH && m_Next < m_Targets.Count())
		{
			Object o = m_Targets.Get(m_Next);
			m_Next++;
			tried++;
			if (!DZOAdminBases.Destroyable(o))
				continue;
			DZOAdminBases.Remove(o);
			m_Deleted++;
		}
		if (m_Next < m_Targets.Count())
			return;
		Stop();
		DZOAdminBases.Finished(this);
	}
}

class DZOAdminBases
{
	// The destroys that run, by the id of their flag. They live in RAM only: a restart forgets them, and the
	// flag is still there to run the destroy again.
	protected static ref array<ref DZOAdminDestroyJob> s_Jobs = new array<ref DZOAdminDestroyJob>;

	// TargetsInRadius collects every object within radius metres of the flag, measured on the ground (x and
	// z): GetObjectsAtPosition3D is a sphere, and a base on a slope is not one.
	static void TargetsInRadius(TerritoryFlag f, float radius, out array<Object> objs)
	{
		objs = new array<Object>;
		array<Object> found = new array<Object>;
		array<CargoBase> cargos = new array<CargoBase>;
		GetGame().GetObjectsAtPosition3D(f.GetPosition(), radius, found, cargos);
		vector p = f.GetPosition();
		foreach (Object o : found)
		{
			if (!o || o == f)
				continue;
			vector q = o.GetPosition();
			float dx = q[0] - p[0];
			float dz = q[2] - p[2];
			if (Math.Sqrt(dx * dx + dz * dz) > radius)
				continue;
			objs.Insert(o);
		}
	}

	// Radius of the charge and of the destroy: the size of the territory the flag holds, else the refresher
	// radius the game itself uses for a flag (GameConstants.REFRESHER_RADIUS, 60 m).
	static float Radius(TerritoryFlag f)
	{
#ifdef EXPANSIONMODBASEBUILDING
		if (f && f.HasExpansionTerritoryInformation() && f.GetTerritory())
			return GetExpansionSettings().GetTerritory().TerritorySize;
#endif
		return GameConstants.REFRESHER_RADIUS;
	}

#ifdef EXPANSIONMODBASEBUILDING
	// Territory is the territory of the flag, or null when it has none.
	static ExpansionTerritory Territory(TerritoryFlag f)
	{
		if (!f.HasExpansionTerritoryInformation())
			return null;
		return f.GetTerritory();
	}

	// UpdateClients tells the online players of a territory that its members changed. Expansion's own
	// Send_UpdateClient is private, but UpdateClient(int, PlayerIdentity) is not and sends the same RPC. A
	// player who was just removed is told too, so that their client shows the new member list.
	protected static void UpdateClients(ExpansionTerritory t, string extra)
	{
		ExpansionTerritoryModule module = ExpansionTerritoryModule.s_Instance;
		if (!module || !t)
			return;
		int id = t.GetTerritoryID();
		array<ref ExpansionTerritoryMember> members = t.GetTerritoryMembers();
		array<string> ids = new array<string>;
		for (int i = 0; i < members.Count(); i++)
		{
			if (members[i] && members[i].GetID() != "")
				ids.Insert(members[i].GetID());
		}
		if (extra != "" && ids.Find(extra) == -1)
			ids.Insert(extra);
		foreach (string uid : ids)
		{
			PlayerBase p = PlayerBase.GetPlayerByUID(uid);
			if (p && p.GetIdentity())
				module.UpdateClient(id, p.GetIdentity());
		}
	}

#endif

	// PlayerLock reports whether a codelock is one a player placed. The lock of a bunker of the map
	// (DigitalCodeLock_Bunker) is a DigitalCodeLock too, but it is part of the map: the charge and the destroy
	// leave it alone.
	static bool PlayerLock(DigitalCodeLock lock)
	{
		return lock && !DigitalCodeLock_Bunker.Cast(lock);
	}

	// ChargeLock fills the battery of one lock and reports whether the lock had one.
	protected static bool ChargeLock(DigitalCodeLock lock)
	{
		Battery9V battery = lock.GetBattery();
		if (!battery)
			return false;
		battery.GetCompEM().SetEnergy0To1(1);
		battery.SetSynchDirty();
		// A lock whose battery ran empty switched its own energy manager off; it does not come back by a full
		// battery alone.
		if (!lock.GetCompEM().IsWorking())
			lock.GetCompEM().SwitchOn();
		lock.UpdateVisuals();
		lock.SetSynchDirty();
		return true;
	}

	// Charge fills the battery of every vanilla DigitalCodeLock inside the radius of the flag and reports how
	// many it filled: one that lies there on its own, and one that is attached to what stands there. A lock
	// without a battery stays without one and is counted; only the vanilla lock has a battery slot, an
	// ExpansionCodeLock has none and is not touched. It works on every flag, with and without Expansion. The
	// count is a success message, not an error: it goes out as the command's result message with ok.
	static string Charge(DZOAdminCommand c, out string info)
	{
		TerritoryFlag f = DZOAdminFlags.FindFlag(c.flag);
		if (!f)
			return "flag not found";
		array<Object> objs;
		TargetsInRadius(f, Radius(f), objs);
		int charged = 0;
		int empty = 0;
		foreach (Object o : objs)
		{
			// A lock that lies in the radius on its own, or one that is attached to something there: a fence
			// part, a gate, the door of a map building.
			DigitalCodeLock own = DigitalCodeLock.Cast(o);
			if (own)
			{
				if (!PlayerLock(own))
					continue;
				if (ChargeLock(own))
					charged++;
				else
					empty++;
				continue;
			}
			EntityAI holder = EntityAI.Cast(o);
			if (!holder)
				continue;
			GameInventory inv = holder.GetInventory();
			if (!inv)
				continue;
			int count = inv.AttachmentCount();
			for (int i = 0; i < count; i++)
			{
				DigitalCodeLock lock = DigitalCodeLock.Cast(inv.GetAttachmentFromIndex(i));
				if (!lock || !PlayerLock(lock))
					continue;
				if (ChargeLock(lock))
					charged++;
				else
					empty++;
			}
		}
		info = "charged " + charged.ToString() + " batteries; " + empty.ToString() + " codelocks without battery";
		return "";
	}

#ifdef EXPANSIONMODBASEBUILDING
	// MemberAdd adds a player to the territory as a plain member. c.text is the name dzo wants the member to
	// have (the player's name, or their Steam ID when dzo does not know it).
	static string MemberAdd(DZOAdminCommand c)
	{
		TerritoryFlag f = DZOAdminFlags.FindFlag(c.flag);
		if (!f)
			return "flag not found";
		ExpansionTerritory t = Territory(f);
		if (!t)
			return "flag has no territory";
		if (t.IsMember(c.guid))
			return "already a member";
		t.AddMember(c.guid, c.text);
		UpdateClients(t, c.guid);
		return "";
	}

	// MemberRemove removes a member of the territory. The owner (rank ADMIN) cannot be removed: a territory
	// without an owner is not what the game can handle.
	static string MemberRemove(DZOAdminCommand c)
	{
		TerritoryFlag f = DZOAdminFlags.FindFlag(c.flag);
		if (!f)
			return "flag not found";
		ExpansionTerritory t = Territory(f);
		if (!t)
			return "flag has no territory";
		ExpansionTerritoryMember member = t.GetMember(c.guid);
		if (!member)
			return "not a member";
		if (member.GetRank() == ExpansionTerritoryRank.ADMIN)
			return "the owner cannot be removed";
		t.RemoveMember(member);
		UpdateClients(t, c.guid);
		return "";
	}
#endif

	// Remaining is how many objects the running destroy of a flag still has to delete, or -1 when none runs.
	// The flag marker reports it as the prop `destroying`.
	static int Remaining(string flagId)
	{
		DZOAdminDestroyJob job = Job(flagId);
		if (!job)
			return -1;
		return job.Remaining();
	}

	// Job is the destroy of a flag, or null when none runs.
	protected static DZOAdminDestroyJob Job(string flagId)
	{
		if (!s_Jobs)
			return null;
		for (int i = 0; i < s_Jobs.Count(); i++)
		{
			if (s_Jobs[i] && s_Jobs[i].FlagId() == flagId)
				return s_Jobs[i];
		}
		return null;
	}

	// Finished drops a job that has deleted its last object and reports the end as a feed event, so that dzo
	// says the base is gone instead of only that the flag disappeared.
	static void Finished(DZOAdminDestroyJob job)
	{
		if (!job)
			return;
		if (s_Jobs)
			s_Jobs.RemoveItem(job);
		DZOAdminFeed.BaseDestroyed(job.Name(), job.Deleted(), job.Pos());
	}

	// Destroyable reports whether a target still qualifies for the destroy: it has to exist, a vehicle has to
	// be without crew (a delete with crew inside crashes the 1.30 server, DZG-3111), and a dead player's body
	// has to be without an identity (a player who is still connected keeps their body until they respawn).
	static bool Destroyable(Object o)
	{
		if (!o)
			return false;
		EntityAI e = EntityAI.Cast(o);
		if (!e)
			return false;
		Transport t = Transport.Cast(e);
		if (t)
			return !t.HasCrew();
		PlayerBase p = PlayerBase.Cast(e);
		if (p)
			return !p.IsAlive() && !p.GetIdentity();
		DayZCreature c = DayZCreature.Cast(e);
		if (c)
			return !c.IsAlive();
		// An item a player picked up (or put into a vehicle or a container) after the destroy started is no
		// longer in the world on its own: it is not deleted out of their hands. A codelock on the door of a map
		// building is the one attachment the destroy takes.
		// A map building is never deleted; a rebuildable house qualifies while players left something on it.
		BuildingBase house = BuildingBase.Cast(e);
		if (house)
			return PlayerBuilt(house);
		EntityAI parent = e.GetHierarchyParent();
		if (!parent)
			return true;
		DigitalCodeLock lock = DigitalCodeLock.Cast(e);
		if (lock && BuildingBase.Cast(parent))
			return PlayerLock(lock);
		return false;
	}

	// HouseParts returns the names of the parts players built on a rebuildable house (1.30): its doors,
	// barricades, walls and windows. Cleared rubble (ConstructionPartRebuildRubble) and inverted parts
	// (ConstructionPartRebuildInverted), which hide what the map has there, are no structure of a player: a
	// destroy does not bring the rubble back. Returns null for a building without rebuilding parts.
	protected static array<string> HouseParts(BuildingBase house)
	{
		if (!house || !house.HasRebuildingConstructionParts())
			return null;
		Rebuilding rebuilding = Rebuilding.Cast(house.GetConstructionBasic());
		if (!rebuilding)
			return null;
		array<string> names = new array<string>;
		map<string, ref ConstructionPart> parts = rebuilding.GetConstructionParts();
		if (!parts)
			return names;
		foreach (string name, ConstructionPart part : parts)
		{
			if (!part || !part.IsBuilt())
				continue;
			if (ConstructionPartRebuildRubble.Cast(part) || ConstructionPartRebuildInverted.Cast(part))
				continue;
			names.Insert(name);
		}
		return names;
	}

	// HouseAttachments returns what players attached to a rebuildable house: codelocks and combination locks
	// on its doors and the building materials in its slots. The bunker lock is not among them. Returns null for
	// a building without rebuilding parts.
	protected static array<EntityAI> HouseAttachments(BuildingBase house)
	{
		if (!house || !house.HasRebuildingConstructionParts())
			return null;
		array<EntityAI> list = new array<EntityAI>;
		GameInventory inv = house.GetInventory();
		if (!inv)
			return list;
		int count = inv.AttachmentCount();
		for (int i = 0; i < count; i++)
		{
			EntityAI att = inv.GetAttachmentFromIndex(i);
			if (!att || !ItemBase.Cast(att))
				continue;
			DigitalCodeLock lock = DigitalCodeLock.Cast(att);
			if (lock && !PlayerLock(lock))
				continue;
			list.Insert(att);
		}
		return list;
	}

	// PlayerBuilt reports whether a rebuildable house still carries a part or an attachment of a player.
	static bool PlayerBuilt(BuildingBase house)
	{
		array<string> parts = HouseParts(house);
		array<EntityAI> atts = HouseAttachments(house);
		return (parts && parts.Count() > 0) || (atts && atts.Count() > 0);
	}

	// ClearHouse takes off a rebuildable house what players left on it, and keeps the house. The attachments go
	// first: a codelock that leaves unlocks its door (BuildingBase.EEItemDetached), and with the materials and
	// the locks gone, tearing down a part drops nothing to the ground. Then every part a player built is
	// destroyed the way the game destroys one (Rebuilding.DestroyPartServer, with no player, as vanilla does for
	// the parts that rest on a destroyed one); a part that went down with another one is skipped.
	protected static void ClearHouse(BuildingBase house)
	{
		array<EntityAI> atts = HouseAttachments(house);
		if (atts)
		{
			foreach (EntityAI att : atts)
			{
				DigitalCodeLock lock = DigitalCodeLock.Cast(att);
				if (lock)
					lock.UnlockOnServer(house);
				GetGame().ObjectDelete(att);
			}
		}
		Rebuilding rebuilding = Rebuilding.Cast(house.GetConstructionBasic());
		array<string> parts = HouseParts(house);
		if (!rebuilding || !parts)
			return;
		foreach (string name : parts)
		{
			if (rebuilding.IsPartConstructed(name))
				rebuilding.DestroyPartServer(null, name, AT_DESTROY_PART);
		}
		house.SetSynchDirty();
	}

	// Remove deletes one target. A codelock on the door of a map building is unlocked and dropped first, so
	// that the door works afterwards; the dropped item goes with the same call.
	static void Remove(Object o)
	{
		// A map building is never deleted: a rebuildable house loses what players left on it, and stays.
		BuildingBase house = BuildingBase.Cast(o);
		if (house)
		{
			ClearHouse(house);
			return;
		}
		DigitalCodeLock lock = DigitalCodeLock.Cast(o);
		if (lock)
		{
			EntityAI parent = lock.GetHierarchyParent();
			if (parent && BuildingBase.Cast(parent))
				lock.UnlockOnServer(parent);
		}
		GetGame().ObjectDelete(o);
	}

	protected static void AddAll(DZOAdminDestroyJob job, array<Object> list)
	{
		foreach (Object o : list)
			job.Add(o);
	}

	// Sort fills the job with the targets in the order the destroy deletes them: the loose items and
	// containers first, then the bodies, the vehicles, the parts of the base, and then the rebuildable houses
	// and the codelocks on the doors of other map buildings. The flag goes last, and deleting it deletes the Expansion territory
	// (TerritoryFlag.EEDelete calls ExpansionTerritoryModule.Exec_DeleteTerritoryAdmin).
	protected static void Sort(DZOAdminDestroyJob job, TerritoryFlag f, array<Object> objs)
	{
		array<Object> items = new array<Object>;
		array<Object> bodies = new array<Object>;
		array<Object> vehicles = new array<Object>;
		array<Object> parts = new array<Object>;
		foreach (Object o : objs)
		{
			EntityAI e = EntityAI.Cast(o);
			if (!e)
				continue;
			Transport tr = Transport.Cast(e);
			if (tr)
			{
				vehicles.Insert(o);
				continue;
			}
			PlayerBase p = PlayerBase.Cast(e);
			if (p)
			{
				if (Destroyable(p))
					bodies.Insert(o);
				continue;
			}
			DayZCreature cr = DayZCreature.Cast(e);
			if (cr)
			{
				if (Destroyable(cr))
					bodies.Insert(o);
				continue;
			}
			ItemBase it = ItemBase.Cast(e);
			if (!it)
				continue; // a map object or a building: kept
			if (it.GetHierarchyParent() != null)
				continue; // inside an inventory or attached: it goes with its root
			if (BaseBuildingBase.Cast(it))
				parts.Insert(it);
			else
				items.Insert(it);
		}
		AddAll(job, items);
		AddAll(job, bodies);
		AddAll(job, vehicles);
		AddAll(job, parts);
		// A rebuildable house (1.30) is a target of its own: Remove takes off what players attached to it and
		// tears down the parts they built, and keeps the house. On any other map building, a codelock on a
		// door is an attachment of that building; the building is kept, so the lock is collected on its own
		// (Remove unlocks and drops it before it goes). The bunker lock stays.
		foreach (Object obj : objs)
		{
			BuildingBase building = BuildingBase.Cast(obj);
			if (!building)
				continue;
			if (building.HasRebuildingConstructionParts())
			{
				if (PlayerBuilt(building))
					job.Add(building);
				continue;
			}
			GameInventory inv = building.GetInventory();
			if (!inv)
				continue;
			int count = inv.AttachmentCount();
			for (int i = 0; i < count; i++)
			{
				DigitalCodeLock lock = DigitalCodeLock.Cast(inv.GetAttachmentFromIndex(i));
				if (lock && PlayerLock(lock))
					job.Add(lock);
			}
		}
		job.Add(f);
	}

	// Destroy deletes everything in scope inside the territory radius, in batches, and answers at once with
	// how many objects it took on. The territory name has to be given as c.text: a typo must not destroy the
	// wrong base.
	static string Destroy(DZOAdminCommand c, out string info)
	{
		TerritoryFlag f = DZOAdminFlags.FindFlag(c.flag);
		if (!f)
			return "flag not found";
		// The confirmation is the name of the territory, or the id of a flag without one: a typo must not
		// destroy the wrong base, so one of the two has to match exactly.
		string name = DZOAdminFlags.FlagId(f);
#ifdef EXPANSIONMODBASEBUILDING
		ExpansionTerritory t = Territory(f);
		if (t && t.GetTerritoryName() != "")
			name = t.GetTerritoryName();
#endif
		if (c.text != name)
			return "confirmation does not match";
		if (Job(c.flag))
			return "already being destroyed";
		array<Object> objs;
		TargetsInRadius(f, Radius(f), objs);
		DZOAdminDestroyJob job = new DZOAdminDestroyJob(c.flag, name, f.GetPosition());
		Sort(job, f, objs);
		if (!s_Jobs)
			s_Jobs = new array<ref DZOAdminDestroyJob>;
		s_Jobs.Insert(job);
		job.Start();
		info = "destroying " + job.Total().ToString() + " objects";
		return "";
	}
}
