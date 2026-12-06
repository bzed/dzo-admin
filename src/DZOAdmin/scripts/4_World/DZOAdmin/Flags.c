// SPDX-FileCopyrightText: 2026 Bernd Zeimetz <bernd@bzed.de>
// SPDX-License-Identifier: AGPL-3.0-or-later

// Territory flags on the map: one marker per flag on the layer "Flags", whose ttl is the refresher
// time the flag has left, and, with DayZ Expansion, a circle per territory on the layer "Territories".
// Operators and admins see them (a flag is a base).
class DZOAdminFlags
{
	static const string LAYER_FLAGS = "Flags";
	static const string LAYER_TERRITORIES = "Territories";

	protected static void Prop(DZOAdminMarker m, string k, string v)
	{
		DZOAdminKV kv = new DZOAdminKV();
		kv.k = k;
		kv.v = v;
		m.props.Insert(kv);
	}

	// The id of a flag is its persistent id, so it stays the same over a restart of the server. A flag that a
	// player has just built has none yet (all four parts 0); until the server saves it, its id is its type and
	// place, the way DZOAdminRebuilt.BuildingId does it for a house: a flagpole does not move.
	static string FlagId(TerritoryFlag f)
	{
		int b1;
		int b2;
		int b3;
		int b4;
		f.GetPersistentID(b1, b2, b3, b4);
		if (b1 != 0 || b2 != 0 || b3 != 0 || b4 != 0)
			return "f" + b1.ToString() + "." + b2.ToString() + "." + b3.ToString() + "." + b4.ToString();
		vector p = f.GetPosition();
		int x = Math.Round(p[0]);
		int z = Math.Round(p[2]);
		return "f" + f.GetType() + "@" + x.ToString() + "," + z.ToString();
	}

	// FindFlag is the flag dzo names by its marker id (FlagId), or null.
	static TerritoryFlag FindFlag(string id)
	{
		if (id == "")
			return null;
		foreach (TerritoryFlag f : DZOAdminRegistry.s_Flags)
		{
			if (f && FlagId(f) == id)
				return f;
		}
		return null;
	}

	// Raise puts the flag to the top of its pole and fills its refresher time, as a player does with a new flag.
	static string Raise(DZOAdminCommand c)
	{
		TerritoryFlag f = FindFlag(c.flag);
		if (!f)
			return "flag not found";
		f.AddRefresherTime01(1);
		f.AnimateFlag(1 - f.GetRefresherTime01());
		return "";
	}

	// Layer defines a layer once per call, so that /layers lists it for the roles that see its markers.
	protected static void Layer(array<ref DZOAdminLayer> layers, string name, string icon, string color)
	{
		foreach (DZOAdminLayer have : layers)
		{
			if (have.name == name)
				return;
		}
		DZOAdminLayer l = new DZOAdminLayer();
		l.name = name;
		l.icon = icon;
		l.color = color;
		l.visibility = "operator";
		layers.Insert(l);
	}

	static void Collect(array<ref DZOAdminMarker> result, array<ref DZOAdminLayer> layers)
	{
		foreach (TerritoryFlag f : DZOAdminRegistry.s_Flags)
		{
			if (!f)
				continue;
			vector p = f.GetPosition();
			DZOAdminMarker m = new DZOAdminMarker();
			Layer(layers, LAYER_FLAGS, "flag", "#c0392b");
			m.layer = LAYER_FLAGS;
			m.id = FlagId(f);
			m.shape = "point";
			m.x = p[0];
			m.y = p[1];
			m.z = p[2];
			m.icon = "flag";
			m.color = "#c0392b";
			m.label = "Flag";
			m.props = new array<ref DZOAdminKV>;
			m.visibility = "operator";
			m.source = "flags";
			// The class of the flag, so that dzo finds the flag's record again when its id changes: a flag of a
			// subclass (DayZed_TerritoryFlag) is not a plain TerritoryFlag.
			Prop(m, "type", f.GetType());
			// A ttl of 0 means "no expiry" on the wire, so an expired refresher is a prop.
			if (f.m_RefresherTimeRemaining > 0)
				m.ttl = f.m_RefresherTimeRemaining;
			else
				Prop(m, "refresher", "expired");
			// The radius of the flag's base actions (a territory's size, else the refresher radius) and how
			// many objects a running base_destroy still has to delete (absent when none runs).
			Prop(m, "radius", "" + Math.Round(DZOAdminBases.Radius(f)));
			int left = DZOAdminBases.Remaining(FlagId(f));
			if (left >= 0)
				Prop(m, "destroying", "" + left);
#ifdef EXPANSIONMODBASEBUILDING
			if (f.HasExpansionTerritoryInformation() && f.GetTerritory() && f.GetTerritory().GetTerritoryName() != "")
			{
				ExpansionTerritory territory = f.GetTerritory();
				string name = territory.GetTerritoryName();
				Prop(m, "territory", name);
				Prop(m, "territory_id", "" + territory.GetTerritoryID());
				// One prop per member: the BI GUID and the rank (neither has a space), then the name. dzo shows
				// them in the base panel and edits them with territory_member_add/remove.
				foreach (ExpansionTerritoryMember member : territory.GetTerritoryMembers())
				{
					if (!member)
						continue;
					Prop(m, "member", member.GetID() + " " + member.GetRank() + " " + member.GetName());
				}
				// The owner of the territory: the BI GUID of that player (the hashed Steam ID, as the garage
				// reports it) and the name of that member. dzo shows the owner instead of the builder.
				string ownerID = territory.GetOwnerID();
				if (ownerID != "")
				{
					Prop(m, "owner_id", ownerID);
					ExpansionTerritoryMember owner = territory.GetMember(ownerID);
					if (owner && owner.GetName() != "")
						Prop(m, "owner_name", owner.GetName());
				}
				DZOAdminMarker t = new DZOAdminMarker();
				Layer(layers, LAYER_TERRITORIES, "", "#2f6fb5");
				t.layer = LAYER_TERRITORIES;
				t.id = "t" + FlagId(f);
				t.shape = "circle";
				t.x = p[0];
				t.y = p[1];
				t.z = p[2];
				t.radius = GetExpansionSettings().GetTerritory().TerritorySize;
				t.color = "#2f6fb5";
				t.label = name;
				t.props = new array<ref DZOAdminKV>;
				t.visibility = "operator";
				t.source = "territory";
				result.Insert(t);
			}
#endif
			result.Insert(m);
		}
	}
}
