// SPDX-FileCopyrightText: 2026 Bernd Zeimetz <bernd@bzed.de>
// SPDX-License-Identifier: AGPL-3.0-or-later

// What the event feed reports about bases: building, repairing, dismantling and destroying parts, flags and
// stashes. The hooks call super first and report afterwards, so a part that could not be built is not reported;
// only the stash hooks read the target before, because the action moves it.
class DZOAdminFeedHooks
{
	// A raid destroys the part and, right after, the parts that hang on it, all in one call without a
	// player. Those dependent parts are not events of their own.
	protected static Object s_RaidBase;
	protected static float s_RaidTime;

	protected static DZOAdminFeedEvent Build(string kind, Object at, Man player, string part)
	{
		DZOAdminFeedEvent e = DZOAdminFeed.New(kind);
		DZOAdminFeed.Actor(e, PlayerBase.Cast(player));
		DZOAdminFeed.Pos(e, at.GetPosition());
		e.object = part;
		e.text = at.GetType();
		return e;
	}

	static void Part(string kind, BaseBuildingBase base, Man player, string part)
	{
		if (!DZOAdminFeed.On() || !base)
			return;
		DZOAdminFeedEvent e = Build(kind, base, player, part);
		// The flag's marker id, so dzo can put the builder next to the flag on the map and on its bases page.
		TerritoryFlag flag = TerritoryFlag.Cast(base);
		if (flag)
			e.oid = DZOAdminFlags.FlagId(flag);
		DZOAdminFeed.Add(e);
	}

	// A rebuilt house: a map building whose construction is a Rebuilding (`Land_House_*`, a well, a tunnel
	// entrance). A fence or a watchtower is a BaseBuildingBase with a Construction of its own; it has no record
	// of who built it, so it gets no id either.
	protected static BuildingBase Rebuilt(Object at)
	{
		BuildingBase b = BuildingBase.Cast(at);
		if (!b || DZOAdminRegistry.s_Rebuildables.Find(b) == -1)
			return null;
		if (!Rebuilding.Cast(b.GetConstructionBasic()))
			return null;
		return b;
	}

	// A part of a rebuilt house was built. Its construction is a Rebuilding, not a BaseBuildingBase, so
	// OnPartBuiltServer of BaseBuildingBase never sees it.
	static void RebuiltPart(string kind, BuildingBase b, Man player, string part)
	{
		if (!DZOAdminFeed.On() || !b)
			return;
		DZOAdminFeedEvent e = Build(kind, b, player, part);
		e.oid = DZOAdminRebuilt.BuildingId(b);
		DZOAdminFeed.Add(e);
	}

	// A player repaired a part. Only a flag and a rebuilt house have a record whose id the event can carry;
	// a fence, a watchtower or a tent is reported without one.
	static void Repaired(EntityAI ent, Man player, string part)
	{
		if (!DZOAdminFeed.On() || !ent || part == "")
			return;
		DZOAdminFeedEvent e = Build("repair", ent, player, part);
		TerritoryFlag flag = TerritoryFlag.Cast(ent);
		if (flag)
			e.oid = DZOAdminFlags.FlagId(flag);
		else
		{
			BuildingBase b = Rebuilt(ent);
			if (b)
				e.oid = DZOAdminRebuilt.BuildingId(b);
		}
		DZOAdminFeed.Add(e);
	}

	// The part of a construction a component of the target belongs to, read the way ActionRepairPart reads it:
	// the first component name that is a constructed part of the target's construction.
	static string RepairPart(EntityAI ent, int component)
	{
		if (!ent)
			return "";
		ConstructionBase con = ConstructionBase.Cast(ent.GetConstructionBasic());
		if (!con)
			return "";
		array<string> names = new array<string>();
		ent.GetActionComponentNameList(component, names);
		foreach (string name : names)
		{
			if (con.IsPartConstructed(name))
				return name;
		}
		return "";
	}

	static void Destroyed(BaseBuildingBase base, Man player, string part, bool byConnectedPart)
	{
		if (!DZOAdminFeed.On() || !base || byConnectedPart)
			return;
		float now = GetGame().GetTickTime();
		if (player)
		{
			s_RaidBase = base;
			s_RaidTime = now;
		}
		else if (s_RaidBase == base && Math.AbsFloat(now - s_RaidTime) < 0.1)
		{
			return;
		}
		DZOAdminFeed.Add(Build("destroy", base, player, part));
	}

	static void LockCut(PlayerBase player, Fence fence, ItemBase tool)
	{
		DZOAdminFeedEvent e = DZOAdminFeed.New("lock_cut");
		DZOAdminFeed.Actor(e, player);
		DZOAdminFeed.Pos(e, fence.GetPosition());
		e.text = fence.GetType();
		if (tool)
			e.weapon = tool.GetDisplayName();
		DZOAdminFeed.Add(e);
	}

	static void Flag(string kind, TerritoryFlag flag, PlayerBase player)
	{
		if (!DZOAdminFeed.On() || !flag)
			return;
		DZOAdminFeedEvent e = DZOAdminFeed.New(kind);
		DZOAdminFeed.Actor(e, player);
		DZOAdminFeed.Pos(e, flag.GetPosition());
		e.object = flag.GetType();
		EntityAI cloth = flag.FindAttachmentBySlotName("Material_FPole_Flag");
		if (cloth)
			e.text = cloth.GetType();
		DZOAdminFeed.Add(e);
	}

	static void Stash(string kind, PlayerBase player, vector at, string item)
	{
		DZOAdminFeedEvent e = DZOAdminFeed.New(kind);
		DZOAdminFeed.Actor(e, player);
		DZOAdminFeed.Pos(e, at);
		e.object = item;
		DZOAdminFeed.Add(e);
	}
}

modded class BaseBuildingBase
{
	override void OnPartBuiltServer(notnull Man player, string part_name, int action_id)
	{
		super.OnPartBuiltServer(player, part_name, action_id);
		DZOAdminFeedHooks.Part("build", this, player, part_name);
	}

	override void OnPartDismantledServer(notnull Man player, string part_name, int action_id)
	{
		super.OnPartDismantledServer(player, part_name, action_id);
		DZOAdminFeedHooks.Part("dismantle", this, player, part_name);
	}

	override void OnPartDestroyedServer(Man player, string part_name, int action_id, bool destroyed_by_connected_part = false)
	{
		super.OnPartDestroyedServer(player, part_name, action_id, destroyed_by_connected_part);
		DZOAdminFeedHooks.Destroyed(this, player, part_name, destroyed_by_connected_part);
	}
}

// A part built on a rebuilt map house (the 1.30 rebuilding). Its construction is a Rebuilding, so the
// BaseBuildingBase hook above never runs for it; the build ends in ConstructionBase.ProcessOnPartBuiltServer.
modded class Rebuilding
{
	override void BuildPartServerEx(Man player, string part_name, int action_id)
	{
		super.BuildPartServerEx(player, part_name, action_id);
		if (!DZOAdminFeed.On())
			return;
		ConstructionPart part = GetConstructionPart(part_name);
		if (!part || part.IsUtilityPart())
			return;
		BuildingBase b = BuildingBase.Cast(m_EntityParent);
		if (!b)
			return;
		DZOAdminFeedHooks.RebuiltPart("build", b, player, part_name);
	}
}

// A part repaired by a player: of a house, a flag, a fence or a watchtower. The part is read before the repair,
// the way the vanilla action reads it, from the components of the target under the cursor.
modded class ActionRepairPart
{
	override void OnFinishProgressServer(ActionData action_data)
	{
		EntityAI ent;
		string part = "";
		if (action_data.m_Target)
		{
			ent = EntityAI.Cast(action_data.m_Target.GetObject());
			part = DZOAdminFeedHooks.RepairPart(ent, action_data.m_Target.GetComponentIndex());
		}
		super.OnFinishProgressServer(action_data);
		if (!ent || part == "" || !action_data.m_Player)
			return;
		DZOAdminFeedHooks.Repaired(ent, action_data.m_Player, part);
	}
}

// The flag's own raising and lowering by a player (vanilla calls this only with a player; dzo's flag_raise
// has none and is in the audit log).
modded class TerritoryFlag
{
	// The mast's phase is inverted: 0 is at the top.
	override protected void LogAnimateFlag(float newPhase, notnull PlayerBase player)
	{
		super.LogAnimateFlag(newPhase, player);
		if (newPhase == 0)
			DZOAdminFeedHooks.Flag("flag_raised", this, player);
		else if (newPhase == 1)
			DZOAdminFeedHooks.Flag("flag_lowered", this, player);
	}
}

// Cutting the combination lock of a fence with a saw. The class is deprecated in 1.30 and no item offers
// it; where a mod brings the action back it is reported.
modded class ActionDestroyCombinationLock
{
	override void OnFinishProgressServer(ActionData action_data)
	{
		Fence fence = Fence.Cast(action_data.m_Target.GetObject());
		CombinationLock combo;
		if (fence)
			combo = fence.GetCombinationLock();
		super.OnFinishProgressServer(action_data);
		if (DZOAdminFeed.On() && fence && combo && combo.IsDamageDestroyed())
			DZOAdminFeedHooks.LockCut(action_data.m_Player, fence, action_data.m_MainItem);
	}
}

modded class ActionDigInStash
{
	override void OnFinishProgressServer(ActionData action_data)
	{
		EntityAI item = EntityAI.Cast(action_data.m_Target.GetObject());
		string type;
		vector at;
		if (item)
		{
			type = item.GetType();
			at = item.GetPosition();
		}
		super.OnFinishProgressServer(action_data);
		// The item is in the stash now; a failed dig leaves it where it was.
		if (DZOAdminFeed.On() && item && UndergroundStash.Cast(item.GetHierarchyParent()))
			DZOAdminFeedHooks.Stash("stash_buried", action_data.m_Player, at, type);
	}
}

modded class ActionDigOutStash
{
	override void OnFinishProgressServer(ActionData action_data)
	{
		UndergroundStash stash = UndergroundStash.Cast(action_data.m_Target.GetObject());
		string type;
		vector at;
		if (stash)
		{
			at = stash.GetPosition();
			ItemBase stashed = stash.GetStashedItem();
			if (stashed)
				type = stashed.GetType();
		}
		super.OnFinishProgressServer(action_data);
		if (DZOAdminFeed.On() && type != "")
			DZOAdminFeedHooks.Stash("stash_dug_up", action_data.m_Player, at, type);
	}
}
