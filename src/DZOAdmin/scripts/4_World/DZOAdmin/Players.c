// SPDX-FileCopyrightText: 2026 Bernd Zeimetz <bernd@bzed.de>
// SPDX-License-Identifier: AGPL-3.0-or-later

// What heal needs from the player: the state the game keeps in protected members.
modded class PlayerBase
{
	// Heals what the game's own Cupid's bolt heals (PlayerBase.EEHitBy): every damage zone, the modifiers
	// (diseases, heatstroke, broken bones), the bleeding, the stuck bolts, the agents, the stamina and
	// unconsciousness. Food and water it fills, where the bolt keeps them: a healed player must not starve
	// right after. Heatstroke goes with the thermal bias: the phases activate on a bias above 0, so the bias
	// is not put back and starts again at its initial 0. Every other disease activates from an agent, so the
	// agents go (last, see below). The heat buffer, the heat comfort and the blood type stay as they are: the
	// temperature is the environment and the blood type is the player's identity. ResetAllStats() puts food
	// and water back to their initial values, not to the maximum, so they are set to the maximum after it,
	// the way the game's debug PlayerBase.ResetPlayer(set_max) does.
	void DZOAdminHeal()
	{
		DamageSystem.ResetAllZones(this);
		GetModifiersManager().ResetAll();
		if (m_BleedingManagerServer)
			m_BleedingManagerServer.RemoveAllSources();
		// A bolt that stays stuck in a player falls to the ground where it is, as a normal item
		// (ArrowManagerBase.DropAllArrows, not ClearArrows: that one deletes it). Vanilla drops the bolts
		// only from OnBleedingSourceRemoved(), and only when the last bleeding source goes, so a bolt in a
		// player who does not bleed (a bandaged wound) stays stuck. The heal drops it as well.
		ArrowManagerBase arrows = GetArrowManager();
		if (arrows)
			arrows.DropAllArrows();
		if (GetPlayerStats())
		{
			int bloodType = GetStatBloodType().Get();
			float heatBuffer = GetStatHeatBuffer().Get();
			float heatComfort = GetStatHeatComfort().Get();
			GetPlayerStats().ResetAllStats();
			GetStatBloodType().Set(bloodType);
			GetStatWater().Set(GetStatWater().GetMax());
			GetStatEnergy().Set(GetStatEnergy().GetMax());
			GetStatHeatBuffer().Set(heatBuffer);
			GetStatHeatComfort().Set(heatComfort);
		}
		// After RemoveAllSources(): removing a bleeding source can insert a WOUND_AGENT
		// (BleedingSourcesManagerServer.RemoveBleedingSource rolls the infection chance), so a heal that
		// cleared the agents first could infect the player it just cured.
		if (m_AgentPool)
			m_AgentPool.RemoveAllAgents();
		if (m_StaminaHandler)
			m_StaminaHandler.SetStamina(GameConstants.STAMINA_MAX);
		if (IsUnconscious())
			DayZPlayerSyncJunctures.SendPlayerUnconsciousness(this, false);
	}
}
