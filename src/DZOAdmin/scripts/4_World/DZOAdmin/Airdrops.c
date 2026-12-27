// SPDX-FileCopyrightText: 2026 Bernd Zeimetz <bernd@bzed.de>
// SPDX-License-Identifier: AGPL-3.0-or-later

#ifdef EXPANSIONMODMISSIONS
// The airdrops of DayZ Expansion on the map. The plane is a building, so a class watch rule of dzo shows it and
// follows it while it flies. The place where its crate comes down is a field of the plane and no object of the
// world: this file reports one marker per plane whose crate is not out yet, on the layer of the flare that the
// airdrop of Deer Isle puts at the next drop position (the same icon, the same colour).
//
// Only DayZ Expansion is referenced here. The airdrop of Deer Isle needs nothing in this mod: its flare, its
// plane and its crates are objects of the world, and dzo's watch rules show all three.
//
// The marker and the layer are for operators ("operator"), as the watch rule of dzo for these layers is: a crate
// brings the best loot of the map. A site that gives the layer another visibility in a rule of its own decides it
// for this marker too; without a rule (vanilla_events: false) this one stays as it is.

// The planes that the server has. Expansion keeps its own map of them for the clients of the animated plane
// (EXPANSION_MISSIONS_PLANE_CLIENT): on a server that map stays empty, so the mod keeps the planes here.
class DZOAdminAirdrops
{
	static const string LAYER_TARGETS = "Airdrop targets";
	static const string ICON = "bullseye";
	static const string COLOR = "#ef2d56";

	static ref array<ExpansionAirdropPlaneBase> s_Planes = new array<ExpansionAirdropPlaneBase>;

	static void Added(ExpansionAirdropPlaneBase plane)
	{
		if (plane && s_Planes.Find(plane) < 0)
			s_Planes.Insert(plane);
	}

	static void Removed(ExpansionAirdropPlaneBase plane)
	{
		s_Planes.RemoveItem(plane);
	}

	// Layer defines the layer once per call, so that /layers lists it for the roles that see its markers.
	protected static void Layer(array<ref DZOAdminLayer> layers)
	{
		foreach (DZOAdminLayer have : layers)
		{
			if (have.name == LAYER_TARGETS)
				return;
		}
		DZOAdminLayer l = new DZOAdminLayer();
		l.name = LAYER_TARGETS;
		l.icon = ICON;
		l.color = COLOR;
		l.visibility = "operator";
		layers.Insert(l);
	}

	// Collect reports the place where the crate of a plane comes down, as long as the plane has not dropped it.
	// A plane without a drop position has none yet, and a plane that is gone takes its marker with it.
	static void Collect(array<ref DZOAdminMarker> result, array<ref DZOAdminLayer> layers)
	{
		for (int i = s_Planes.Count() - 1; i >= 0; i--)
		{
			ExpansionAirdropPlaneBase plane = s_Planes.Get(i);
			if (!plane)
			{
				s_Planes.Remove(i);
				continue;
			}
			if (plane.Expansion_AirdropCreated())
				continue; // the crate is out: the crate has a marker of its own now
			vector p = plane.DZOAdminAirdropTarget();
			if (p[0] == 0 && p[2] == 0)
				continue; // the plane has no drop position yet
			Layer(layers);
			DZOAdminMarker m = new DZOAdminMarker();
			m.layer = LAYER_TARGETS;
			m.id = "p" + plane.GetID().ToString();
			m.shape = "point";
			m.x = p[0];
			m.y = GetGame().SurfaceY(p[0], p[2]);
			m.z = p[2];
			m.icon = ICON;
			m.color = COLOR;
			m.label = "Airdrop target";
			m.visibility = "operator";
			m.source = "airdrops";
			result.Insert(m);
		}
	}
}

modded class ExpansionAirdropPlaneBase
{
	override void EEInit()
	{
		super.EEInit();
		if (GetGame().IsServer())
			DZOAdminAirdrops.Added(this);
	}

	override void EEDelete(EntityAI parent)
	{
		DZOAdminAirdrops.Removed(this);
		super.EEDelete(parent);
	}

	// DZOAdminAirdropTarget is the place where the crate of this plane comes down, the zero vector while the
	// plane has none. Expansion keeps it in a protected field and has no getter for it.
	vector DZOAdminAirdropTarget()
	{
		return m_Expansion_AirdropPosition;
	}
}
#endif
