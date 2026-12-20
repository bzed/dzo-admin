// SPDX-FileCopyrightText: 2026 Bernd Zeimetz <bernd@bzed.de>
// SPDX-License-Identifier: AGPL-3.0-or-later

// The locks, the keys and the covers of the DayZ Expansion vehicles: what the map reports of them and
// the admin actions that unlock a vehicle, unpair its key or take its cover off. Everything needs
// Expansion Vehicles. All accessors are null-checked.
#ifdef EXPANSIONMODVEHICLE
class DZOAdminKeys
{
	// Fills the lock fields of v from c. A vehicle without an Expansion vehicle part (a vanilla car)
	// keeps both fields false.
	static void Fill(CarScript c, DZOAdminVehicle v)
	{
		ExpansionVehicle ev = c.GetExpansionVehicle();
		if (!ev)
			return;
		v.locked = ev.IsLocked();
		v.keyed = ev.HasKey();
	}

	// The Expansion part of the vehicle with this id, or "" and the reason in err.
	protected static string FindExpansion(string id, out ExpansionVehicle ev)
	{
		ev = null;
		CarScript c = DZOAdminWorld.FindVehicle(id);
		if (!c)
			return "vehicle not found";
		ev = c.GetExpansionVehicle();
		if (!ev)
			return "the vehicle has no Expansion lock";
		return "";
	}

	// Opens a locked vehicle. Expansion's Unlock only checks the pairing when it gets a key; without a
	// key it sets the state to unlocked and tells the vehicle (OnUnlocked), as the unlock of a key does.
	// The key still locks the vehicle again afterwards.
	static string Unlock(DZOAdminCommand c)
	{
		ExpansionVehicle ev;
		string err = FindExpansion(c.vehicle, ev);
		if (err != "")
			return err;
		if (!ev.IsLocked())
			return "the vehicle is not locked";
		ev.Unlock(null);
		return "";
	}

	// Takes the key pairing away: the key no longer opens the vehicle, the lock goes and the owner is
	// reset (Expansion's own "unpair key" admin action does the same call).
	static string UnregisterKey(DZOAdminCommand c)
	{
		ExpansionVehicle ev;
		string err = FindExpansion(c.vehicle, ev);
		if (err != "")
			return err;
		if (!ev.HasKey())
			return "the vehicle has no key";
		ev.ResetKeyPairing();
		return "";
	}

	// The cover with this vehicle id, or null.
	protected static ExpansionVehicleCover FindCover(string id)
	{
		foreach (ExpansionEntityStoragePlaceholder p : ExpansionEntityStoragePlaceholder.s_Expansion_AllPlaceholders)
		{
			ExpansionVehicleCover cover = ExpansionVehicleCover.Cast(p);
			if (cover && DZOAdminWorld.HasVehicleId(cover, id))
				return cover;
		}
		return null;
	}

	// Takes the cover off a vehicle. The cover disappears and the vehicle appears with a new id; info
	// names it. This follows ExpansionActionRestoreEntity.Expansion_OnFinishProgressServer and
	// ExpansionActionUncoverVehicle.OnFinishProgressServer, without a player: the placeholder goes to
	// 0 0 0 while the vehicle is restored (so the two do not collide), the vehicle takes the place of
	// the cover, and the cover goes. When the restore fails the cover goes back and stays.
	static string Uncover(DZOAdminCommand c, out string info)
	{
		info = "";
		ExpansionVehicleCover cover = FindCover(c.vehicle);
		if (!cover)
			return "the vehicle is not covered";
		// The vehicle class of a cover from a mod that is not loaded any more cannot be created.
		if (!cover.Expansion_HasStoredEntity() || !GetGame().ConfigIsExisting("CfgVehicles " + cover.Expansion_GetStoredEntityType()))
			return "the cover could not be restored";

		vector position = cover.GetPosition();
		vector coverPosition = position;
		vector orientation = cover.GetOrientation();
		cover.SetPosition("0 0 0");
		EntityAI entity;
		if (!ExpansionEntityStorageModule.RestoreFromFile(cover.Expansion_GetEntityStorageFileName(), entity, cover) || !entity)
		{
			cover.SetPosition(position);
			return "the cover could not be restored";
		}

		// The vehicle stands where the cover stood: the lowest point of the vehicle on the lowest point of
		// the cover, so that neither sinks into the ground nor hangs in the air.
		vector coverBox[2];
		if (!cover.GetCollisionBox(coverBox))
			cover.ClippingInfo(coverBox);
		float coverOffset = coverBox[0][1];
		if (coverOffset > 0)
			coverOffset = 0;
		vector entityBox[2];
		if (!entity.GetCollisionBox(entityBox))
			entity.ClippingInfo(entityBox);
		float entityOffset = entityBox[0][1];
		if (entityOffset > 0)
			entityOffset = 0;
		position[1] = position[1] + coverOffset - entityOffset;

		// The camo net of the cover is an attachment that dies with the cover: it lies on the ground
		// where the cover was. The key chain moves to the vehicle (Expansion's action does the same).
		string coverType = "CamoNet";
		string placeholderType = cover.GetType();
		if (placeholderType.Contains("_Civil"))
			coverType += "Civil";
		else if (placeholderType.Contains("_Desert"))
			coverType += "Desert";
		else if (placeholderType.Contains("_Winter"))
			coverType += "Winter";
		EntityAI camoNetAttachment = cover.FindAttachmentBySlotName("CamoNet");
		if (camoNetAttachment)
		{
			EntityAI camoNet = EntityAI.Cast(GetGame().CreateObject(coverType, coverPosition));
			if (camoNet)
				camoNet.SetHealth(camoNetAttachment.GetHealth());
		}
		int slotId = InventorySlots.GetSlotIdFromString("KeyChain");
		ExpansionKeyChainBase keychain = ExpansionKeyChainBase.Cast(cover.GetInventory().FindAttachment(slotId));
		if (keychain && entity.GetInventory().HasAttachmentSlot(slotId))
			entity.ServerTakeEntityToTargetAttachmentEx(entity, keychain, slotId);

		GetGame().ObjectDelete(cover);
		entity.SetPosition(position);
		entity.SetOrientation(orientation);
		DZOAdminWorld.SyncVehicle(entity);
		info = "uncovered as " + DZOAdminWorld.VehicleId(entity);
		return "";
	}
}
#endif
