#include "stdafx.h"
#include "melee_checker.h"
#include "basemonster/base_monster.h"
#include "../../../ai_space.h"
#include "../../../level_graph.h"
#include "../../../ai_object_location.h"
#include "../../../Include/xrRender/KinematicsAnimated.h"
#include "../../../xrEngine/xr_collide_form.h"

extern int g_ai_zone_os_monster_bush_fix;

#define MAX_TRACE_ENEMY_RANGE	6.f

float CMeleeChecker::distance_to_enemy(const CEntityAlive* enemy)
{
	float dist = enemy->Position().distance_to(m_object->Position());
	if (dist > MAX_TRACE_ENEMY_RANGE) return dist;

	Fvector enemy_center;
	enemy->Center(enemy_center);

	Fvector my_head_pos = get_head_position(m_object);

	Fvector dir;
	dir.sub(enemy_center, my_head_pos);
	dir.normalize_safe();

	collide::ray_defs r_query(my_head_pos, dir, MAX_TRACE_ENEMY_RANGE, CDB::OPT_CULL | CDB::OPT_ONLYNEAREST,
	                          collide::rqtObject);
	r_res.r_clear();

	if (m_object->CFORM()->_RayQuery(r_query, r_res))
	{
		if (r_res.r_begin()->O == enemy)
			dist = r_res.r_begin()->range;
	}

	// Zone OS Phase F13: Bush / AI-mesh hole edge reach fix.
	// If the enemy sits inside a flat AI-mesh hole (like a bush center, |dy| < 1.0m, NOT a truck/rock),
	// and the monster has already reached the closest valid AI-node edge, bridge the small mesh-hole gap
	// so mutants lunge into the bush instead of freezing or triggering RunAway.
	if (g_ai_zone_os_monster_bush_fix && _abs(enemy->Position().y - m_object->Position().y) < 1.0f)
	{
		u32 enemy_lvid = enemy->ai_location().level_vertex_id();
		if (ai().level_graph().valid_vertex_id(enemy_lvid))
		{
			const Fvector& edge_pos = ai().level_graph().vertex_position(enemy_lvid);
			const float hdx = enemy->Position().x - edge_pos.x;
			const float hdz = enemy->Position().z - edge_pos.z;
			const float hole_off = _sqrt(hdx * hdx + hdz * hdz);

			const float mdx = m_object->Position().x - edge_pos.x;
			const float mdz = m_object->Position().z - edge_pos.z;
			const float m_to_edge = _sqrt(mdx * mdx + mdz * mdz);

			if (hole_off > 0.35f && hole_off < 2.2f && m_to_edge < 1.15f && dist < get_max_distance() + 1.1f)
			{
				dist = _max(0.15f, dist - _min(hole_off, 0.85f));
			}
		}
	}

	return (dist);
}

void CMeleeChecker::on_hit_attempt(bool hit_success)
{
	// добавить новый элемент в стек
	for (u32 i = HIT_STACK_SIZE - 1; i > 0; i--) m_hit_stack[i] = m_hit_stack[i - 1];
	m_hit_stack[0] = hit_success;

	// проверить однородность стека
	bool stack_similar = true;
	for (u32 i = 1; i < HIT_STACK_SIZE; i++) if (m_hit_stack[i] != hit_success)
	{
		stack_similar = false;
		break;
	}

	if (!stack_similar) return;

	// обновить m_current_min_distance
	if (hit_success)
	{
		if (m_current_min_distance + m_as_step < m_min_attack_distance) m_current_min_distance += m_as_step;
		else m_current_min_distance = m_min_attack_distance;
	}
	else
	{
		if (m_current_min_distance > m_as_min_dist + m_as_step) m_current_min_distance -= m_as_step;
		else m_current_min_distance = m_as_min_dist;
	}
}

bool CMeleeChecker::can_start_melee(const CEntityAlive* enemy)
{
	if (!m_object->EnemyMan.see_enemy_now(enemy))
	{
		// Zone OS Phase F13: allow close-range lunge into a bush if enemy was recently seen,
		// is on the same height plane (not elevated on a rock/roof), and shares the same or
		// immediately adjacent AI-mesh node (so solid walls still block melee cleanly).
		bool bush_close_ok = false;
		if (g_ai_zone_os_monster_bush_fix
			&& _abs(enemy->Position().y - m_object->Position().y) < 1.0f
			&& (m_object->EnemyMan.get_enemy_time_last_seen() + 4500 >= Device.dwTimeGlobal))
		{
			u32 my_lvid = m_object->ai_location().level_vertex_id();
			u32 en_lvid = enemy->ai_location().level_vertex_id();
			if (ai().level_graph().valid_vertex_id(my_lvid) && ai().level_graph().valid_vertex_id(en_lvid))
			{
				if (my_lvid == en_lvid
					|| ai().level_graph().vertex_position(my_lvid).distance_to_sqr(ai().level_graph().vertex_position(en_lvid)) <= 2.25f)
				{
					bush_close_ok = true;
				}
			}
		}
		if (!bush_close_ok)
			return false;
	}

	return distance_to_enemy(enemy) < get_min_distance();
}

bool CMeleeChecker::should_stop_melee(const CEntityAlive* enemy)
{
	return distance_to_enemy(enemy) > get_max_distance();
}
