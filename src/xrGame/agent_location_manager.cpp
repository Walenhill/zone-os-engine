////////////////////////////////////////////////////////////////////////////
//	Module 		: agent_location_manager.cpp
//	Created 	: 24.05.2004
//  Modified 	: 14.01.2005
//	Author		: Dmitriy Iassenev
//	Description : Agent location manager
////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "agent_location_manager.h"
#include "agent_manager.h"
#include "agent_member_manager.h"
#include "agent_enemy_manager.h"
#include "ai/stalker/ai_stalker.h"
#include "cover_point.h"

const float MIN_SUITABLE_ENEMY_DISTANCE = 3.f; //10.f;

struct CRemoveOldDangerCover
{
	typedef CAgentMemberManager::MEMBER_STORAGE MEMBER_STORAGE;

	CAgentMemberManager* m_members;

	IC CRemoveOldDangerCover(CAgentMemberManager* members)
	{
		VERIFY(members);
		m_members = members;
	}

	IC bool operator()(const CAgentLocationManager::CDangerLocationPtr& location) const
	{
		if (!location->useful())
		{
			MEMBER_STORAGE::iterator I = m_members->members().begin();
			MEMBER_STORAGE::iterator E = m_members->members().end();
			for (; I != E; ++I)
			{
				if (!location->mask().test(m_members->mask(&(*I)->object())))
					continue;

				(*I)->object().on_danger_location_remove(*location);
			}
		}

		return (!location->useful());
	}
};

struct CDangerLocationPredicate
{
	Fvector m_position;

	IC CDangerLocationPredicate(const Fvector& position)
	{
		m_position = position;
	}

	IC bool operator()(const CAgentLocationManager::CDangerLocationPtr& location) const
	{
		return (*location == m_position);
	}
};

IC CAgentLocationManager::CDangerLocationPtr CAgentLocationManager::location(const Fvector& position)
{
	LOCATIONS::iterator I = std::find_if(m_danger_locations.begin(), m_danger_locations.end(),
	                                     CDangerLocationPredicate(position));
	if (I != m_danger_locations.end())
		return (*I);
	return (0);
}

bool CAgentLocationManager::suitable(CAI_Stalker* object, const CCoverPoint* location, bool use_enemy_info) const
{
	CAgentMemberManager::const_iterator I = this->object().member().members().begin();
	CAgentMemberManager::const_iterator E = this->object().member().members().end();
	for (; I != E; ++I)
	{
		if ((*I)->object().ID() == object->ID())
			continue;

		if (!(*I)->cover())
		{
			if (this->object().member().registered_in_combat(&(*I)->object()))
				continue;

			if ((*I)->object().Position().distance_to_sqr(location->position()) <= _sqr(5.f))
				return (false);

			continue;
		}

		// check if member cover is too close
		if ((*I)->cover()->m_position.distance_to_sqr(location->position()) <= _sqr(5.f))
			// so member cover is too close
			//			if ((*I)->object().Position().distance_to_sqr(location->position()) <= object->Position().distance_to_sqr(location->position()))
			// check if member to its cover is more close than we to our cover
			if ((*I)->object().Position().distance_to_sqr((*I)->cover()->m_position) <= object
			                                                                            ->Position().distance_to_sqr(
				                                                                            location->position()) + 2.f)
				return (false);
	}

	if (use_enemy_info)
	{
		CAgentEnemyManager::ENEMIES::const_iterator I = this->object().enemy().enemies().begin();
		CAgentEnemyManager::ENEMIES::const_iterator E = this->object().enemy().enemies().end();
		for (; I != E; ++I)
			if ((*I).m_enemy_position.distance_to_sqr(location->position()) < _sqr(MIN_SUITABLE_ENEMY_DISTANCE))
				return (false);
	}

	return (true);
}

void CAgentLocationManager::make_suitable(CAI_Stalker* object, const CCoverPoint* location) const
{
	this->object().member().member(object).cover(location);

	if (!location)
		return;

	CAgentMemberManager::const_iterator I = this->object().member().members().begin();
	CAgentMemberManager::const_iterator E = this->object().member().members().end();
	for (; I != E; ++I)
	{
		if ((*I)->object().ID() == object->ID())
			continue;

		if (!(*I)->cover())
			continue;

		// check if member cover is too close
		if ((*I)->cover()->m_position.distance_to_sqr(location->position()) <= _sqr(5.f))
		{
			//			Msg						("%6d : object [%s] disabled cover for object [%s]",Device.dwFrame,*object->cName(),*(*I)->object().cName());
			(*I)->object().on_cover_blocked((*I)->cover());
			(*I)->cover(0);
		}
	}
}

void CAgentLocationManager::add(CDangerLocationPtr location)
{
	typedef CAgentMemberManager::MEMBER_STORAGE MEMBER_STORAGE;
	MEMBER_STORAGE::iterator I = object().member().members().begin();
	MEMBER_STORAGE::iterator E = object().member().members().end();
	for (; I != E; ++I)
	{
		if (!location->mask().test(object().member().mask(&(*I)->object())))
			continue;

		(*I)->object().on_danger_location_add(*location);
	}

	CDangerLocationPtr danger = this->location(location->position());
	if (!danger)
	{
		m_danger_locations.push_back(location);
		return;
	}

	danger->m_level_time = location->m_level_time;

	if (danger->m_interval < location->m_interval)
		danger->m_interval = location->m_interval;

	if (danger->m_radius < location->m_radius)
		danger->m_radius = location->m_radius;
}

void CAgentLocationManager::remove_old_danger_covers()
{
	m_danger_locations.erase(
		std::remove_if(
			m_danger_locations.begin(),
			m_danger_locations.end(),
			CRemoveOldDangerCover(
				&object().member()
			)
		),
		m_danger_locations.end()
	);
}

float CAgentLocationManager::danger(const CCoverPoint* cover, CAI_Stalker* member) const
{
	float result = 1;
	squad_mask_type mask = object().member().mask(member);
	LOCATIONS::const_iterator I = m_danger_locations.begin();
	LOCATIONS::const_iterator E = m_danger_locations.end();
	for (; I != E; ++I)
	{
		if (Device.dwTimeGlobal > (*I)->m_level_time + (*I)->m_interval)
			continue;

		if (!(*I)->mask().test(mask))
			continue;

		float distance = 1.f + (*I)->position().distance_to(cover->position());
		if (distance > (*I)->m_radius)
			continue;

		result *=
			float(Device.dwTimeGlobal - (*I)->m_level_time) / float((*I)->m_interval);
	}

	return (result);
}

void CAgentLocationManager::update()
{
	remove_old_danger_covers();
}

void CAgentLocationManager::remove_links(CObject* object)
{
	m_danger_locations.erase(
		std::remove_if(
			m_danger_locations.begin(),
			m_danger_locations.end(),
			CRemoveDangerObject(object)
		),
		m_danger_locations.end()
	);
}

// ============================================================================
// Zone OS Phase F12: Faction-team shared "Bloody Doorway" (DeathZone) memory
// Stops conga-lines of 10+ allies walking blindly through the same doorway killzone
// even across different squads defending the same base!
// ============================================================================
namespace
{
	struct STeamDeathZone
	{
		int     team;
		Fvector pos;
		u32     last_death_time;
		u32     death_count;
	};

	static xr_vector<STeamDeathZone> s_team_death_zones;
	static const u32   TEAM_DEATH_ZONE_TTL_MS   = 75000;
	static const float TEAM_DEATH_MERGE_RADIUS  = 4.8f;
	static const size_t TEAM_DEATH_MAX_ZONES    = 32;

	void prune_team_deaths(u32 now)
	{
		s_team_death_zones.erase(
			std::remove_if(
				s_team_death_zones.begin(),
				s_team_death_zones.end(),
				[now](const STeamDeathZone& z) {
					return (now < z.last_death_time) || (now - z.last_death_time > TEAM_DEATH_ZONE_TTL_MS);
				}
			),
			s_team_death_zones.end()
		);
	}
}

void CAgentLocationManager::clear_team_deaths()
{
	s_team_death_zones.clear();
}

void CAgentLocationManager::register_team_death(int team, const Fvector& pos)
{
	const u32 now = Device.dwTimeGlobal;
	prune_team_deaths(now);

	const float merge_r_sq = TEAM_DEATH_MERGE_RADIUS * TEAM_DEATH_MERGE_RADIUS;
	for (auto& z : s_team_death_zones)
	{
		if (z.team == team && z.pos.distance_to_sqr(pos) <= merge_r_sq)
		{
			const float n = float(z.death_count);
			z.pos.x = (z.pos.x * n + pos.x) / (n + 1.0f);
			z.pos.y = (z.pos.y * n + pos.y) / (n + 1.0f);
			z.pos.z = (z.pos.z * n + pos.z) / (n + 1.0f);
			z.death_count += 1;
			z.last_death_time = now;
			return;
		}
	}

	if (s_team_death_zones.size() >= TEAM_DEATH_MAX_ZONES)
		s_team_death_zones.erase(s_team_death_zones.begin());

	STeamDeathZone nz;
	nz.team = team;
	nz.pos = pos;
	nz.last_death_time = now;
	nz.death_count = 1;
	s_team_death_zones.push_back(nz);
}

u32 CAgentLocationManager::team_deaths_near(int team, const Fvector& pos, float radius)
{
	const u32 now = Device.dwTimeGlobal;
	const float r_sq = radius * radius;
	u32 total = 0;
	for (const auto& z : s_team_death_zones)
	{
		if (z.team != team)
			continue;
		if (now < z.last_death_time || (now - z.last_death_time > TEAM_DEATH_ZONE_TTL_MS))
			continue;
		if (z.pos.distance_to_sqr(pos) <= r_sq)
			total += z.death_count;
	}
	return total;
}

bool CAgentLocationManager::path_crosses_bloody_zone(int team, const Fvector& from, const Fvector& to, float radius, u32 min_deaths)
{
	const u32 now = Device.dwTimeGlobal;
	const float r_sq = radius * radius;
	Fvector seg;
	seg.sub(to, from);
	const float seg_len_sq = seg.square_magnitude();

	for (const auto& z : s_team_death_zones)
	{
		if (z.team != team || z.death_count < min_deaths)
			continue;
		if (now < z.last_death_time || (now - z.last_death_time > TEAM_DEATH_ZONE_TTL_MS))
			continue;

		const float from_d_sq = from.distance_to_sqr(z.pos);
		const float to_d_sq = to.distance_to_sqr(z.pos);

		// Allow trapped NPCs already inside a killzone to move OUTWARD away from it
		if (from_d_sq <= r_sq && to_d_sq > from_d_sq)
			continue;

		if (to_d_sq <= r_sq)
			return true;

		if (seg_len_sq > EPS_S)
		{
			Fvector rel;
			rel.sub(z.pos, from);
			const float t = clampr(rel.dotproduct(seg) / seg_len_sq, 0.0f, 1.0f);
			Fvector closest;
			closest.mad(from, seg, t);
			if (closest.distance_to_sqr(z.pos) <= r_sq)
				return true;
		}
	}
	return false;
}
