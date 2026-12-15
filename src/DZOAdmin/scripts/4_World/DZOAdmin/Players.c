// SPDX-FileCopyrightText: 2026 Bernd Zeimetz <bernd@bzed.de>
// SPDX-License-Identifier: AGPL-3.0-or-later

// What heal needs from the player: the state the game keeps in protected members.
modded class PlayerBase
{
	// Heals what the game's own Cupid's bolt heals (PlayerBase.EEHitBy): every damage zone, the modifiers
	// (diseases, broken bones), bleeding, the agents, the stamina and unconsciousness. Food and water it
	// fills, where the bolt keeps them: a healed player must not starve right after. Temperature (heat
	// buffer, heat comfort, thermal bias) and the blood type stay as they are: the temperature is the
	// environment and the blood type is the player's identity. ResetAllStats() puts food and water back to
	// their initial values, not to the maximum, so they are set to the maximum after it, the way the game's
	// debug PlayerBase.ResetPlayer(set_max) does.
	void DZOAdminHeal()
	{
		DamageSystem.ResetAllZones(this);
		GetModifiersManager().ResetAll();
		if (m_BleedingManagerServer)
			m_BleedingManagerServer.RemoveAllSources();
		if (GetPlayerStats())
		{
			int bloodType = GetStatBloodType().Get();
			float heatBuffer = GetStatHeatBuffer().Get();
			float heatComfort = GetStatHeatComfort().Get();
			float thermalBias = GetThermalBiasHandler().Get();
			GetPlayerStats().ResetAllStats();
			GetStatBloodType().Set(bloodType);
			GetStatWater().Set(GetStatWater().GetMax());
			GetStatEnergy().Set(GetStatEnergy().GetMax());
			GetStatHeatBuffer().Set(heatBuffer);
			GetStatHeatComfort().Set(heatComfort);
			GetThermalBiasHandler().Set(thermalBias);
		}
		if (m_AgentPool)
			m_AgentPool.RemoveAllAgents();
		if (m_StaminaHandler)
			m_StaminaHandler.SetStamina(GameConstants.STAMINA_MAX);
		if (IsUnconscious())
			DayZPlayerSyncJunctures.SendPlayerUnconsciousness(this, false);
	}
}
