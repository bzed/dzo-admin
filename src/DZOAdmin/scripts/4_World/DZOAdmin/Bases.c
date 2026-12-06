// SPDX-FileCopyrightText: 2026 Bernd Zeimetz <bernd@bzed.de>
// SPDX-License-Identifier: AGPL-3.0-or-later

// The actions on a DayZ Expansion territory: charge the batteries of its codelocks, add and remove members.
// Every command names a flag by the id dzo has for it (DZOAdminFlags.FlagId), so they all start with
// FindFlag, and every one of them needs an Expansion territory: only that defines a radius.
#ifdef EXPANSIONMODBASEBUILDING
class DZOAdminBases
{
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

	// Radius is the size of the territory the flag holds.
	static float Radius(TerritoryFlag f)
	{
		return GetExpansionSettings().GetTerritory().TerritorySize;
	}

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

	// Charge fills the battery of every vanilla DigitalCodeLock in the territory and reports how many it
	// filled. A lock without a battery stays without one and is counted: only the vanilla lock has a battery
	// slot, an ExpansionCodeLock has none and is not touched. The count is a success message, not an error:
	// it goes out as the command's result message with ok.
	static string Charge(DZOAdminCommand c, out string info)
	{
		TerritoryFlag f = DZOAdminFlags.FindFlag(c.flag);
		if (!f)
			return "flag not found";
		if (!Territory(f))
			return "flag has no territory";
		array<Object> objs;
		TargetsInRadius(f, Radius(f), objs);
		int charged = 0;
		int empty = 0;
		foreach (Object o : objs)
		{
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
				if (!lock)
					continue;
				Battery9V battery = lock.GetBattery();
				if (!battery)
				{
					empty++;
					continue;
				}
				battery.GetCompEM().SetEnergy0To1(1);
				battery.SetSynchDirty();
				// A lock whose battery ran empty switched its own energy manager off; it does not come back
				// by a full battery alone.
				if (!lock.GetCompEM().IsWorking())
					lock.GetCompEM().SwitchOn();
				lock.UpdateVisuals();
				lock.SetSynchDirty();
				charged++;
			}
		}
		info = "charged " + charged.ToString() + " batteries; " + empty.ToString() + " codelocks without battery";
		return "";
	}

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
}
#endif
