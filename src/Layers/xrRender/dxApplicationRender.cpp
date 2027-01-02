#include "stdafx.h"

#include "dxApplicationRender.h"
#include "../../xrEngine/GameFont.h"

void draw_multiline_text(CGameFont* F, float fTargetWidth, LPCSTR pszText);

void dxApplicationRender::Copy(IApplicationRender& _in)
{
	*this = *(dxApplicationRender*)&_in;
}

void dxApplicationRender::LoadBegin()
{
	ll_hGeom.create(FVF::F_TL, dxRenderDeviceRender::Instance().Vertex.Buffer(), dxRenderDeviceRender::Instance().QuadIB);
	sh_progress.create("hud\\default", "ui\\ui_actor_loadgame_screen");
	hLevelLogo_Add.create("hud\\default", "ui\\ui_actor_widescreen_sidepanels.dds");

	ll_hGeom2.create(FVF::F_TL, dxRenderDeviceRender::Instance().Vertex.Buffer(),NULL);

	//Discord
	discord_gameinfo.loadscreen = true;

	// demonized: handled in separate thread
	/*if (psDeviceFlags2.test(rsDiscord))
		updateDiscordPresence();*/
}

void dxApplicationRender::destroy_loading_shaders()
{
	hLevelLogo.destroy();
	sh_progress.destroy();
	hLevelLogo_Add.destroy();

	//Discord
	discord_gameinfo.loadscreen = false;
	discord_gameinfo.ex_update = true;

	// demonized: handled in separate thread
	/*if (psDeviceFlags2.test(rsDiscord))
	{
		discord_gameinfo.ex_update = true;
		updateDiscordPresence();
	}*/
}

void dxApplicationRender::setLevelLogo(LPCSTR pszLogoName)
{
	if (pszLogoName && pszLogoName[0])
		hLevelLogo.create("hud\\default", pszLogoName);
	else
		hLevelLogo.destroy();
}

void dxApplicationRender::KillHW()
{
	ZeroMemory(&HW, sizeof(CHW));
}

u32 calc_progress_color(u32, u32, int, int);
extern bool use_reshade;
extern void render_reshade_effects();

void dxApplicationRender::load_draw_internal(CApplication& owner)
{
#if defined(USE_DX10) || defined(USE_DX11)
	//	TODO: DX10: remove this???
	RImplementation.rmNormal(RCache);
	RCache.set_RT(HW.pBaseRT);
	RCache.set_ZB(HW.pBaseZB);
#endif	//	USE_DX10

#if defined(USE_DX10) || defined(USE_DX11)
	FLOAT ColorRGBA[4] = {0.0f, 0.0f, 0.0f, 0.0f};
	RCache.ClearRT(RCache.get_RT(), ColorRGBA);
#else	//	USE_DX10
	CHK_DX(HW.pDevice->Clear(0,0,D3DCLEAR_TARGET,D3DCOLOR_ARGB(0,0,0,0),1,0));
#endif	//	USE_DX10

	if (use_reshade)
		render_reshade_effects();

	if (!sh_progress)
	{
		return;
	}

#if defined(USE_DX10) || defined(USE_DX11)
	//	TODO: DX10: remove this
	//	FLOAT ColorRGBA[4] = {0.0f, 0.0f, 1.0f, 0.0f};
	//	RCache.ClearRT( RCache.get_RT(), ColorRGBA);
	//	RCache.ClearZB( RCache.get_ZB(), 1.0f, 0);
#endif	//	USE_DX10

	float _w = (float)Device.dwWidth;
	float _h = (float)Device.dwHeight;
	static float offs = -0.5f;

	// Helper to draw a solid tinted quad using the pure-white bottom calibration strip of sh_progress (v = 0.996..0.999)
	auto draw_solid_rect = [&](float x1, float y1, float x2, float y2, u32 color)
	{
		u32 Offset = 0;
		FVF::TL* pv = (FVF::TL*)dxRenderDeviceRender::Instance().Vertex.Lock(4, ll_hGeom.stride(), Offset);
		pv->set(x1 + offs, y2 + offs, color, 0.5f, 0.9975f); pv++;
		pv->set(x1 + offs, y1 + offs, color, 0.5f, 0.9975f); pv++;
		pv->set(x2 + offs, y2 + offs, color, 0.5f, 0.9975f); pv++;
		pv->set(x2 + offs, y1 + offs, color, 0.5f, 0.9975f); pv++;
		dxRenderDeviceRender::Instance().Vertex.Unlock(4, ll_hGeom.stride());
		RCache.set_Shader(sh_progress);
		RCache.set_Geometry(ll_hGeom);
		RCache.Render(D3DPT_TRIANGLELIST, Offset, 0, 4, 0, 2);
	};

	// 1) Fullscreen 16:9 artwork (aspect-preserving cover crop so no stretching on 16:10 / 21:9)
	if (hLevelLogo)
	{
		Frect dst;
		dst.lt.set(offs, offs);
		dst.rb.set(_w + offs, _h + offs);

		const float img_aspect = 16.0f / 9.0f;
		const float scr_aspect = (_h > 1.0f) ? (_w / _h) : img_aspect;
		Frect uv;
		if (scr_aspect < img_aspect)
		{
			float u_span = scr_aspect / img_aspect;
			float u_pad = (1.0f - u_span) * 0.5f;
			uv.lt.set(u_pad, 0.0f);
			uv.rb.set(1.0f - u_pad, 1.0f);
		}
		else if (scr_aspect > img_aspect)
		{
			float v_span = img_aspect / scr_aspect;
			float v_pad = (1.0f - v_span) * 0.5f;
			uv.lt.set(0.0f, v_pad);
			uv.rb.set(1.0f, 1.0f - v_pad);
		}
		else
		{
			uv.lt.set(0.0f, 0.0f);
			uv.rb.set(1.0f, 1.0f);
		}
		draw_face(hLevelLogo, dst, uv, Fvector2().set(1.0f, 1.0f));
	}

	// 2) Fullscreen gradient vignette overlay on top of the artwork (v = 0..0.992 keeps the solid bar strip hidden)
	{
		Frect dst, uv;
		dst.lt.set(offs, offs);
		dst.rb.set(_w + offs, _h + offs);
		uv.lt.set(0.0f, 0.0f);
		uv.rb.set(1.0f, 0.992f);
		draw_face(sh_progress, dst, uv, Fvector2().set(1.0f, 1.0f));
	}

	// 3) Minimalist editorial progress bar (bottom-right) + subtle amber accent tick (bottom-left)
	const float margin_x = _w * 0.048f;
	const float bar_w = _w * 0.22f;
	const float bar_h = _max(2.0f, _h * 0.0028f);
	const float bar_x2 = _w - margin_x;
	const float bar_x1 = bar_x2 - bar_w;
	const float bar_y1 = _h * 0.922f;
	const float bar_y2 = bar_y1 + bar_h;

	float pct = 0.0f;
	if (owner.max_load_stage > 0)
	{
		pct = (float)owner.load_stage / (float)owner.max_load_stage;
		clamp(pct, 0.0f, 1.0f);
	}

	// Track background
	draw_solid_rect(bar_x1, bar_y1, bar_x2, bar_y2, color_rgba(232, 226, 213, 46));
	// Warm amber active fill
	if (pct > 0.001f)
		draw_solid_rect(bar_x1, bar_y1, bar_x1 + bar_w * pct, bar_y2, color_rgba(201, 139, 62, 245));

	// Thin amber accent bar to the left of the location title
	const float accent_h = _max(22.0f, _h * 0.032f);
	const float accent_y = _h * 0.808f;
	draw_solid_rect(margin_x, accent_y, margin_x + _max(2.0f, _w * 0.0018f), accent_y + accent_h, color_rgba(201, 139, 62, 235));

	// 4) Editorial typography: bottom-left title + tip, bottom-right stage + percentage
	const float text_x = margin_x + _max(12.0f, _w * 0.009f);
	LPCSTR title_str = (owner.ls_level_title[0] != '\0') ? owner.ls_level_title : "S.T.A.L.K.E.R.: ISTOMA";

	CGameFont* title_font = owner.pFontTitle ? owner.pFontTitle : owner.pFontSystem;
	if (title_font)
	{
		title_font->Clear();
		title_font->SetAligment(CGameFont::alLeft);
		// Subtle drop shadow
		title_font->SetColor(color_rgba(0, 0, 0, 175));
		title_font->OutSet(text_x + 1.5f, accent_y + 1.5f);
		title_font->OutNext("%s", title_str);
		// Warm sand-white title
		title_font->SetColor(color_rgba(238, 232, 220, 255));
		title_font->OutSet(text_x, accent_y);
		title_font->OutNext("%s", title_str);
		title_font->OnRender();
	}

	VERIFY(owner.pFontSystem);
	if (owner.pFontSystem)
	{
		owner.pFontSystem->Clear();

		// Tip text below title (bottom-left)
		if (owner.ls_tip[0] != '\0')
		{
			const float tip_y = _h * 0.868f;
			const float tip_max_w = _w * 0.56f;
			owner.pFontSystem->SetAligment(CGameFont::alLeft);
			owner.pFontSystem->SetColor(color_rgba(198, 192, 178, 230));
			owner.pFontSystem->OutSet(text_x, tip_y);
			draw_multiline_text(owner.pFontSystem, tip_max_w, owner.ls_tip);
		}

		// Loading stage + percentage (bottom-right, directly above progress bar)
		int pct_int = iFloor(pct * 100.0f + 0.5f);
		string256 status_line;
		if (owner.ls_header[0] != '\0')
			xr_sprintf(status_line, "%s   %d%%", owner.ls_header, pct_int);
		else
			xr_sprintf(status_line, "%d%%", pct_int);

		const float status_y = bar_y1 - _max(24.0f, _h * 0.030f);
		owner.pFontSystem->SetAligment(CGameFont::alRight);
		owner.pFontSystem->SetColor(color_rgba(0, 0, 0, 165));
		owner.pFontSystem->OutSet(bar_x2 + 1.0f, status_y + 1.0f);
		owner.pFontSystem->OutNext("%s", status_line);

		owner.pFontSystem->SetColor(color_rgba(222, 216, 202, 240));
		owner.pFontSystem->OutSet(bar_x2, status_y);
		owner.pFontSystem->OutNext("%s", status_line);

		owner.pFontSystem->OnRender();
	}
}

void dxApplicationRender::draw_face(ref_shader& sh, Frect& coords, Frect& tex_coords, const Fvector2& tsz)
{
	u32 Offset;
	u32 C = 0xffffffff;
	FVF::TL* pv = NULL;

	tex_coords.lt.x /= tsz.x;
	tex_coords.lt.y /= tsz.y;
	tex_coords.rb.x /= tsz.x;
	tex_coords.rb.y /= tsz.y;

	pv = (FVF::TL*)dxRenderDeviceRender::Instance().Vertex.Lock(4, ll_hGeom.stride(), Offset);
	pv->set(coords.lt.x, coords.rb.y, C, tex_coords.lt.x, tex_coords.rb.y);
	pv++;
	pv->set(coords.lt.x, coords.lt.y, C, tex_coords.lt.x, tex_coords.lt.y);
	pv++;
	pv->set(coords.rb.x, coords.rb.y, C, tex_coords.rb.x, tex_coords.rb.y);
	pv++;
	pv->set(coords.rb.x, coords.lt.y, C, tex_coords.rb.x, tex_coords.lt.y);
	pv++;
	dxRenderDeviceRender::Instance().Vertex.Unlock(4, ll_hGeom.stride());

	RCache.set_Shader(sh);
	RCache.set_Geometry(ll_hGeom);
	RCache.Render(D3DPT_TRIANGLELIST, Offset, 0, 4, 0, 2);
}

u32 calc_progress_color(u32 idx, u32 total, int stage, int max_stage)
{
	float kk = (float(stage + 1) / float(max_stage)) * (total);
	float f = 1 / (exp((float(idx) - kk) * 0.5f) + 1.0f);

	return color_argb_f(f, 1.0f, 1.0f, 1.0f);
}

#define IsSpace(ch)       ((ch) == ' ' || (ch) == '\t' || (ch) == '\r' || (ch) == '\n' || (ch) == ',' || (ch) == '.' || (ch) == ':' || (ch) == '!')

void parse_word(LPCSTR str, CGameFont* font, float& length, LPCSTR& next_word)
{
	length = 0.0f;
	while (*str && !IsSpace(*str))
	{
		//		length  += font->GetCharTC(*str).z;
		length += font->SizeOf_(*str);
		++str;
	}
	next_word = (*str) ? str + 1 : str;
}

void draw_multiline_text(CGameFont* F, float fTargetWidth, LPCSTR pszText)
{
	if (!pszText || xr_strlen(pszText) == 0)
		return;

	if (F->IsMultibyte())
	{
		// CGameFont queues at most 1023 bytes per line. Keep UTF-8 characters intact.
		const auto out_line = [F](LPCSTR text, size_t length)
		{
			do
			{
				size_t count = _min(length, sizeof(string1024) - 1);
				if (count < length)
				{
					while (count > 1 && (static_cast<u8>(text[count]) & 0xc0) == 0x80)
						--count;
				}
				F->OutNext("%.*s", static_cast<int>(count), text);
				text += count;
				length -= count;
			} while (length);
		};

		u16 markers[MAX_MB_CHARS];
		LPCSTR begin = pszText;
		for (LPCSTR end = pszText; ; ++end)
		{
			const bool escaped_newline = end[0] == '\\' && end[1] == 'n';
			if (*end && *end != '\n' && *end != '\r' && !escaped_newline)
				continue;

			// Reuse the multibyte wrapping and kinsoku rules used by CUILines.
			const xr_string paragraph(begin, end - begin);
			const u16 count = F->SplitByWidth(markers, MAX_MB_CHARS, fTargetWidth, paragraph.c_str());
			size_t from = 0;
			for (u16 i = 0; i < count; ++i)
			{
				out_line(paragraph.c_str() + from, markers[i] - from);
				from = markers[i];
			}
			out_line(paragraph.c_str() + from, paragraph.size() - from);

			if (!*end)
				break;
			if (escaped_newline || (*end == '\r' && end[1] == '\n'))
				++end;
			begin = end + 1;
		}
		return;
	}

	LPCSTR ch = pszText;
	float curr_word_len = 0.0f;
	LPCSTR next_word = NULL;

	float curr_len = 0.0f;
	string512 buff;
	buff[0] = 0;
	while (*ch)
	{
		parse_word(ch, F, curr_word_len, next_word);
		if (curr_len + curr_word_len > fTargetWidth)
		{
			F->OutNext(buff);
			curr_len = 0.0f;
			buff[0] = 0;
		}
		else
		{
			curr_len += curr_word_len;
			strncpy_s(buff + xr_strlen(buff), sizeof(buff) - xr_strlen(buff), ch, next_word - ch);
			ch = next_word;
		}
		if (0 == *next_word) //end of text
		{
			strncpy_s(buff + xr_strlen(buff), sizeof(buff) - xr_strlen(buff), ch, next_word - ch);
			F->OutNext(buff);
			break;
		}
	}
}
