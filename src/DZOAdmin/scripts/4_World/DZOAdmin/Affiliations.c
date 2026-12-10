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
		foreach (int key, ExpansionPartyData data : all)
		{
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
					DZOAdminPartyMember member = new DZOAdminPartyMember();
					member.guid = player.GetID();
					member.name = player.GetName();
					party.members.Insert(member);
				}
			}
			list.Insert(party);
		}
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
#endif
}
