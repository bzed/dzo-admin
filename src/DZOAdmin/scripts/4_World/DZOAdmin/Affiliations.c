// SPDX-FileCopyrightText: 2026 Bernd Zeimetz <bernd@bzed.de>
// SPDX-License-Identifier: AGPL-3.0-or-later

// What DayZ Expansion knows about who belongs together: the groups (parties) with their members, and the AI
// faction of a player. Every method exists only when the Expansion module is loaded; Service.c and World.c guard
// their calls with the same defines.
class DZOAdminAffiliations
{
#ifdef EXPANSIONMODGROUPS
	// Parties lists every group with its owner and members. The GUIDs are the BI GUIDs Expansion stores
	// (PlayerIdentity.GetId()), the same ones the territory members use.
	static void Parties(out array<ref DZOAdminParty> list)
	{
		list = new array<ref DZOAdminParty>;
		ExpansionPartyModule module;
		if (!CF_Modules<ExpansionPartyModule>.Get(module) || !module)
			return;
		map<int, ref ExpansionPartyData> all = module.GetAllParties();
		if (!all)
			return;
		// dzo refuses a whole sync with more than 1024 parties or 256 members in one party, so cap both here.
		foreach (int key, ExpansionPartyData data : all)
		{
			if (list.Count() >= 1024)
				break;
			if (!data)
				continue;
			DZOAdminParty party = new DZOAdminParty();
			party.id = data.GetPartyID();
			party.name = data.GetPartyName();
			party.owner = data.GetOwnerUID();
			party.members = new array<ref DZOAdminPartyMember>;
			array<ref ExpansionPartyPlayerData> players = data.GetPlayers();
			if (players)
			{
				foreach (ExpansionPartyPlayerData player : players)
				{
					if (!player)
						continue;
					if (party.members.Count() >= 256)
						break;
					DZOAdminPartyMember member = new DZOAdminPartyMember();
					member.guid = player.GetID();
					member.name = player.GetName();
					party.members.Insert(member);
				}
			}
			list.Insert(party);
		}
	}

	// GroupSet moves the player into the Expansion group c.group_id (-1 = no group). It refuses before it
	// writes anything: the player must be online, in the group dzo saw (c.expect, the id as text), must not own
	// their group, and the target must exist and have room. The writes follow COT's group tool: leave the old
	// group, join the new one, save both and tell the clients.
	static string GroupSet(DZOAdminCommand c)
	{
		PlayerBase p = DZOAdminWorld.FindPlayer(c.steam_id);
		if (!p || !p.GetIdentity())
			return "player not online";
		if (c.expect != "" + p.Expansion_GetPartyID())
			return "group changed meanwhile";
		if (c.group_id == p.Expansion_GetPartyID())
			return "no change";
		string uid = p.GetIdentity().GetId();
		ExpansionPartyModule module;
		if (!CF_Modules<ExpansionPartyModule>.Get(module) || !module)
			return "group not found";
		ExpansionPartyData oldParty = p.Expansion_GetParty();
		if (oldParty && oldParty.GetOwnerUID() == uid)
			return "the player owns their group";
		ExpansionPartyData newParty;
		if (c.group_id != -1)
		{
			newParty = module.GetPartyByID(c.group_id);
			if (!newParty)
				return "group not found";
			int max = GetExpansionSettings().GetParty().MaxMembersInParty;
			if (max >= 1 && newParty.GetPlayers().Count() >= max)
				return "group is full";
		}
		if (oldParty)
		{
			oldParty.RemoveMember(uid);
			oldParty.Save();
			module.UpdatePartyMembersServer(oldParty.GetPartyID());
		}
		if (newParty)
		{
			newParty.AddPlayer(p, false);
			newParty.Save();
			module.UpdatePartyMembersServer(newParty.GetPartyID());
		}
		module.UpdatePlayerServer(newParty, p.GetIdentity());
		return "";
	}
#endif

#ifdef EXPANSIONMODAI
	// FactionName turns a faction class into the name dzo shows: "eAIFactionWest" is "West".
	protected static string FactionName(typename type)
	{
		string name = type.ToString();
		string prefix = "eAIFaction";
		if (name.IndexOf(prefix) == 0)
			name = name.Substring(prefix.Length(), name.Length() - prefix.Length());
		return name;
	}

	// Faction sets name to the AI faction of the player ("" when they have none) and returns true: the mod knows.
	static bool Faction(PlayerBase p, out string name)
	{
		name = "";
		if (!p)
			return false;
		int id = p.eAI_GetFactionTypeID();
		if (id == -1)
			return true;
		typename type = eAIFaction.GetTypeByID(id);
		if (type)
			name = FactionName(type);
		return true;
	}

	// Factions lists the names of every registered faction, sorted.
	static void Factions(out array<string> names)
	{
		names = new array<string>;
		foreach (int id, typename type : eAIRegisterFaction.s_FactionTypes)
		{
			if (type)
				names.Insert(FactionName(type));
		}
		names.Sort();
	}
	// FactionSet sets the AI faction of the player ("" = none), as COT's player tool does. It refuses before it
	// writes: the player must be online and still have the faction dzo saw (c.expect), the name must be a
	// registered faction, and a player who leads other group members cannot lose the faction, because that
	// would dissolve their group.
	static string FactionSet(DZOAdminCommand c)
	{
		PlayerBase p = DZOAdminWorld.FindPlayer(c.steam_id);
		if (!p)
			return "player not online";
		string cur;
		Faction(p, cur);
		if (c.expect != cur)
			return "faction changed meanwhile";
		if (c.faction == cur)
			return "no change";
		if (c.faction != "")
		{
			typename type = eAIFaction.GetType(c.faction);
			if (!type || !eAIRegisterFaction.s_FactionIDs.Contains(type))
				return "unknown faction";
		}
		else
		{
			eAIGroup own = p.GetGroup();
			if (own && own.Count() > 1)
				return "the player leads other group members";
		}
		if (c.faction == "")
		{
			p.SetGroup(null);
			return "";
		}
		eAIFaction f = eAIFaction.Create(c.faction);
		if (!f)
			return "unknown faction";
		eAIGroup g = p.GetGroup();
		if (g)
			g.SetFaction(f);
		else
			eAIGroup.GetGroupByLeader(p, true, f);
		return "";
	}
#endif

#ifdef EXPANSIONMODBASEBUILDING
	// OwnerSet makes the player c.guid the owner of the territory of flag c.flag. Only the new owner must be
	// online. It refuses before it writes: the flag needs a territory, whose owner must still be c.expect.
	// The old owner stays a member with rank MEMBER, the new owner becomes a member (when not yet) with rank
	// ADMIN, which is what Expansion calls the owner.
	static string OwnerSet(DZOAdminCommand c)
	{
		TerritoryFlag f = DZOAdminFlags.FindFlag(c.flag);
		if (!f)
			return "flag not found";
		ExpansionTerritory t = DZOAdminBases.Territory(f);
		if (!t)
			return "flag has no territory";
		string oldOwner = t.GetOwnerID();
		if (c.expect != oldOwner)
			return "owner changed meanwhile";
		if (c.guid == oldOwner)
			return "no change";
		PlayerBase p = PlayerBase.GetPlayerByUID(c.guid);
		if (!p || !p.GetIdentity())
			return "new owner not online";
		if (!t.IsMember(c.guid))
			t.AddMember(c.guid, p.GetIdentity().GetName());
		ExpansionTerritoryMember old = t.GetMember(oldOwner);
		if (old)
			old.SetRank(ExpansionTerritoryRank.MEMBER);
		ExpansionTerritoryMember added = t.GetMember(c.guid);
		if (added)
			added.SetRank(ExpansionTerritoryRank.ADMIN);
		t.DZOAdmin_SetOwnerID(c.guid);
		f.SetOwnerID(c.guid);
		f.SetSynchDirty();
		DZOAdminBases.UpdateClients(t, oldOwner);
		return "";
	}
#endif
}

#ifdef EXPANSIONMODBASEBUILDING
modded class ExpansionTerritory
{
	// DZOAdmin_SetOwnerID changes the owner GUID of the territory. The field is protected and has no setter.
	void DZOAdmin_SetOwnerID(string id)
	{
		TerritoryOwnerID = id;
	}
}
#endif
