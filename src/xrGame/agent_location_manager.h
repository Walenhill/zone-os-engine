////////////////////////////////////////////////////////////////////////////
//	Module 		: agent_location_manager.h
//	Created 	: 24.05.2004
//  Modified 	: 14.01.2005
//	Author		: Dmitriy Iassenev
//	Description : Agent location manager
////////////////////////////////////////////////////////////////////////////

#pragma once

#include "danger_location.h"

class CAI_Stalker;
class CCoverPoint;
class CAgentManager;
class CDangerLocation;
class CObject;

class CAgentLocationManager
{
public:
	typedef intrusive_ptr<CDangerLocation> CDangerLocationPtr;
	typedef xr_vector<CDangerLocationPtr> LOCATIONS;

private:
	CAgentManager* m_object;
	LOCATIONS m_danger_locations;

protected:
	IC CAgentManager& object() const;
	void remove_old_danger_covers();


public:
	IC CAgentLocationManager(CAgentManager* object);
	IC CDangerLocationPtr location(const Fvector& position);
	IC CDangerLocationPtr location(const CObject* object);
	IC void clear();
	void update();
	void add(CDangerLocationPtr location);
	float danger(const CCoverPoint* cover, CAI_Stalker* member) const;
	bool suitable(CAI_Stalker* object, const CCoverPoint* location, bool use_enemy_info) const;
	void make_suitable(CAI_Stalker* object, const CCoverPoint* location) const;
	void remove_links(CObject* object);
	IC const LOCATIONS& locations() const;

	// Zone OS Phase F12: faction-team shared "Bloody Doorway" death-zone memory
	static void register_team_death(int team, const Fvector& pos);
	static void clear_team_deaths();
	static u32  team_deaths_near(int team, const Fvector& pos, float radius);
	static bool path_crosses_bloody_zone(int team, const Fvector& from, const Fvector& to, float radius, u32 min_deaths = 2);
};

#include "agent_location_manager_inline.h"
