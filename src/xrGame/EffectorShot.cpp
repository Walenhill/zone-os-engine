// EffectorShot.cpp: implementation of the CCameraShotEffector class.
//
//////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "EffectorShot.h"
#include "Weapon.h"
#include "ActorCondition.h"

extern int g_zone_os_recoil_overhaul;
extern int g_zone_os_weapon_mount;

//-----------------------------------------------------------------------------
// Weapon shot effector
//-----------------------------------------------------------------------------

// calculate horz recoil independently of vert recoil
BOOL g_decouple_horz_recoil = FALSE;

CWeaponShotEffector::CWeaponShotEffector()
{
	m_dwLastShotTime = 0;
	m_fBurstHeat = 0.0f;
	m_fRelaxSpeedMult = 1.0f;
	Reset();
	//	m_first_shot_pos = 0.0f;
}

void CWeaponShotEffector::Initialize(const CameraRecoil& cam_recoil)
{
	m_cam_recoil.Clone(cam_recoil);
	m_dwLastShotTime = 0;
	m_fBurstHeat = 0.0f;
	m_fRelaxSpeedMult = 1.0f;
	Reset();
}

void CWeaponShotEffector::UpdateCameraRecoil(const CameraRecoil& cam_recoil)
{
	m_cam_recoil.Clone(cam_recoil);
}

void CWeaponShotEffector::Reset()
{
	m_angle_vert = 0.0f;
	m_angle_horz = 0.0f;

	m_prev_angle_vert = 0.0f;
	m_prev_angle_horz = 0.0f;

	m_delta_vert = 0.0f;
	m_delta_horz = 0.0f;

	m_LastSeed = 0;
	m_shot_numer = 0;
	m_single_shot = false;
	m_first_shot = false;
	m_actived = false;
	m_shot_end = true;
}

void CWeaponShotEffector::Shot(CWeapon* weapon)
{
	R_ASSERT(weapon);
	m_shot_numer = weapon->ShotsFired() - 1;
	if (m_shot_numer <= 0)
	{
		// m_shot_numer = 0; // it's now done in Reset()
		Reset();
	}
	m_single_shot = (weapon->GetCurrentFireMode() == 1);

	CCartridge* ammo = !weapon->m_magazine.empty() ? &weapon->m_magazine.back() : (0);
	float k_cam_disp = ammo ? ammo->param_s.k_cam_dispersion : 1.0f;
	float angle = m_cam_recoil.Dispersion
		* weapon->cur_silencer_koef.cam_dispersion
		* weapon->cur_scope_koef.cam_dispersion
		* weapon->cur_launcher_koef.cam_dispersion
		* k_cam_disp;
	angle += m_cam_recoil.DispersionInc
		* weapon->cur_silencer_koef.cam_disper_inc
		* weapon->cur_scope_koef.cam_disper_inc
		* weapon->cur_launcher_koef.cam_disper_inc
		* (float)m_shot_numer;

	float horz_mult = 1.0f;
	m_fRelaxSpeedMult = 1.0f;

	// Zone OS Phase F11: cadence-aware non-linear recoil curve + stance/stamina + native cover mounting
	if (CActor* actor = smart_cast<CActor*>(weapon->H_Parent()))
	{
		const u32 now = Device.dwTimeGlobal;
		if (m_dwLastShotTime != 0 && now > m_dwLastShotTime)
		{
			const float gap_sec = float(now - m_dwLastShotTime) * 0.001f;
			if (gap_sec > 0.13f)
			{
				m_fBurstHeat = clampr(m_fBurstHeat - (gap_sec - 0.13f) * 1.25f, 0.0f, 1.0f);
			}
		}
		m_dwLastShotTime = now;

		const float mount_raw = g_zone_os_weapon_mount ? actor->GetWeaponMountFactor() : 0.0f;
		const float eff_mount = (actor->GetWeaponMountType() == 2) ? (mount_raw * 0.82f) : mount_raw;

		if (g_zone_os_recoil_overhaul)
		{
			const u32 mstate = actor->MovingState();
			const bool crouched = (mstate & mcCrouch) != 0;
			const bool deep_crouch = crouched && ((mstate & mcAccel) != 0);
			const bool moving = (mstate & (mcFwd | mcBack | mcLStrafe | mcRStrafe)) != 0;
			const float stamina = actor->conditions().GetPower();
			const float low_stamina_pen = (stamina < 0.35f) ? (1.0f + (0.35f - stamina) * 0.65f) : 1.0f;

			const float stance_vert = deep_crouch ? 0.74f : (crouched ? 0.84f : (moving ? 1.18f : 1.0f));
			const float stance_horz = deep_crouch ? 0.72f : (crouched ? 0.82f : (moving ? 1.24f : 1.0f));

			float vert_mult = 1.0f;
			float relax_mult = 1.0f;

			const bool controlled_single = (m_shot_numer <= 0 && m_fBurstHeat < 0.18f);
			if (controlled_single)
			{
				// Crisp, authoritative single taps with snappy return to sightline
				vert_mult = 0.86f;
				horz_mult = 0.58f;
				relax_mult = 1.32f;
			}
			else if (m_fBurstHeat < 0.45f)
			{
				// Controlled 2-3 round bursts: controllable climb before horizontal whip kicks in
				vert_mult = 1.02f + m_fBurstHeat * 0.25f;
				horz_mult = 0.82f + m_fBurstHeat * 0.40f;
				relax_mult = 1.05f;
			}
			else
			{
				// Sustained full-auto / rapid mag-dump: progressive shoulder whip & slower settle
				const float over = clampr((m_fBurstHeat - 0.45f) / 0.55f, 0.0f, 1.0f);
				vert_mult = 1.13f + over * 0.38f;
				horz_mult = 1.00f + over * over * 0.95f;
				relax_mult = 0.82f - over * 0.14f;
			}

			vert_mult *= stance_vert * low_stamina_pen * (1.0f - 0.42f * eff_mount);
			horz_mult *= stance_horz * low_stamina_pen * (1.0f - 0.52f * eff_mount);
			relax_mult *= (1.0f + 0.35f * eff_mount);

			angle *= vert_mult;
			m_fRelaxSpeedMult = clampr(relax_mult, 0.55f, 1.80f);

			const u32 wtype = weapon->ef_weapon_type();
			float heat_step = 0.14f;
			if (wtype == 6) heat_step = 0.11f;       // SMGs
			else if (wtype == 8 || wtype == 10) heat_step = 0.13f; // Heavy rifles / LMGs
			else if (wtype == 5 || wtype == 9) heat_step = 0.22f;  // Pistols / Shotguns
			m_fBurstHeat = clampr(m_fBurstHeat + heat_step * (1.0f - 0.40f * eff_mount), 0.0f, 1.0f);
		}
		else if (eff_mount > EPS_L)
		{
			angle *= (1.0f - 0.42f * eff_mount);
			horz_mult *= (1.0f - 0.52f * eff_mount);
			m_fRelaxSpeedMult = clampr(1.0f + 0.35f * eff_mount, 0.55f, 1.80f);
		}
	}

	const float horz_bias = weapon ? weapon->GetErgoHorizRecoilBias() : 0.0f;
	Shot2(angle, horz_mult, horz_bias);
}

void CWeaponShotEffector::Shot2(float angle, float horz_mult, float horz_bias)
{
	m_angle_vert += angle * (m_cam_recoil.DispersionFrac + m_Random.randF(-1.0f, 1.0f) * (1.0f - m_cam_recoil.
		DispersionFrac));

	clamp(m_angle_vert, -m_cam_recoil.MaxAngleVert, m_cam_recoil.MaxAngleVert);
	if (fis_zero(m_angle_vert - m_cam_recoil.MaxAngleVert))
	{
		m_angle_vert *= m_Random.randF(0.96f, 1.04f);
	}

	float rdm = clampr(m_Random.randF(-1.0f, 1.0f) + horz_bias, -1.5f, 1.5f);

	if (g_decouple_horz_recoil)
	{
		m_angle_horz += rdm * m_cam_recoil.StepAngleHorz * horz_mult;
	}
	else
	{
		m_angle_horz += (m_angle_vert / m_cam_recoil.MaxAngleVert) * rdm * m_cam_recoil.StepAngleHorz * horz_mult;
	}

	clamp(m_angle_horz, -m_cam_recoil.MaxAngleHorz, m_cam_recoil.MaxAngleHorz);

	m_first_shot = true;
	m_actived = true;
	m_shot_end = false;
}

void CWeaponShotEffector::Relax()
{
	const float eff_relax = m_cam_recoil.RelaxSpeed * clampr(m_fRelaxSpeedMult, 0.55f, 1.80f);
	float time_to_relax = _abs(m_angle_vert) / eff_relax;
	float relax_speed_horz = (fis_zero(time_to_relax)) ? 0.0f : _abs(m_angle_horz) / time_to_relax;

	float dt = Device.fTimeDelta;

	if (m_angle_horz >= 0.0f) // h
	{
		m_angle_horz -= relax_speed_horz * dt;
	}
	else
	{
		m_angle_horz += relax_speed_horz * dt;
	}

	if (m_angle_vert >= 0.0f) // v
	{
		m_angle_vert -= eff_relax * dt;
		if (m_angle_vert < 0.0f)
		{
			m_angle_vert = 0.0f;
			m_actived = false;
		}
	}
	else
	{
		m_angle_vert += eff_relax * dt;
		if (m_angle_vert > 0.0f)
		{
			m_angle_vert = 0.0f;
			m_actived = false;
		}
	}
}

void CWeaponShotEffector::Update()
{
	if (m_actived && m_cam_recoil.ReturnMode /*|| m_single_shot*/)
	{
		Relax();
	}

	if (!m_cam_recoil.ReturnMode && m_shot_end && !m_single_shot)
	{
		m_actived = false;
	}

	m_delta_vert = m_angle_vert - m_prev_angle_vert;
	m_delta_horz = m_angle_horz - m_prev_angle_horz;

	m_prev_angle_vert = m_angle_vert;
	m_prev_angle_horz = m_angle_horz;

	//	Msg( " <<[%d]  v=%.4f  dv=%.4f   a=%d s=%d  fr=%d", m_shot_numer, m_angle_vert, m_delta_vert, m_actived, m_first_shot, Device.dwFrame );
}

void CWeaponShotEffector::GetDeltaAngle(Fvector& angle)
{
	angle.x = -m_angle_vert;
	angle.y = -m_angle_horz;
	angle.z = 0.0f;
}

void CWeaponShotEffector::GetLastDelta(Fvector& delta_angle)
{
	delta_angle.x = -m_delta_vert;
	delta_angle.y = -m_delta_horz;
	delta_angle.z = 0.0f;
}

void CWeaponShotEffector::SetRndSeed(s32 Seed)
{
	if (m_LastSeed == 0)
	{
		m_LastSeed = Seed;
		//		m_Random.seed		(Seed);
		m_Random.seed(Device.dwFrame);
	}
}

void CWeaponShotEffector::ChangeHP(float* pitch, float* yaw)
{
	*pitch -= m_delta_vert; // y = pitch = p = vert
	*yaw -= m_delta_horz; // x = yaw   = h = horz

	//	if ( m_first_shot )
	//	{
	//		m_first_shot_pos = *pitch;
	//		m_first_shot = false;
	//	}

	//	if ( m_cam_recoil.ReturnMode && m_cam_recoil.StopReturn && (*pitch > m_first_shot_pos + 0.1f) )
	//	{
	//		m_actived = false;
	//	}
	//	Msg( "[%d]  pitch = %.4f   yaw = %.4f    fs=%d    a=%d  fr=%d", m_shot_numer, *pitch, *yaw, m_first_shot, m_actived, Device.dwFrame );
}

//-----------------------------------------------------------------------------
// Camera shot effector
//-----------------------------------------------------------------------------

CCameraShotEffector::CCameraShotEffector(const CameraRecoil& cam_recoil)
	: CEffectorCam(eCEShot, 100000.0f)
{
	CWeaponShotEffector::Initialize(cam_recoil);
	m_pActor = NULL;
	m_WeaponID = (u16)-1;
}

CCameraShotEffector::~CCameraShotEffector()
{
}

BOOL CCameraShotEffector::ProcessCam(SCamEffectorInfo& info)
{
	Update();
	return TRUE;
}
