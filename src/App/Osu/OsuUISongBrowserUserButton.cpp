//================ Copyright (c) 2018, PG, All rights reserved. =================//
//
// Purpose:		user card/button (shows total weighted pp + user switcher)
//
// $NoKeywords: $
//===============================================================================//

#include "OsuUISongBrowserUserButton.h"

#include "Engine.h"
#include "AnimationHandler.h"
#include "ResourceManager.h"
#include "ConVar.h"
#include "Mouse.h"

#include "Osu.h"
#include "OsuSkin.h"
#include "OsuIcons.h"
#include "OsuTooltipOverlay.h"
#include "OsuSongBrowser2.h"
#include "OsuDatabase.h"
#include "OsuScoreRatings.h"

// NOTE: selected username is stored in m_sText

ConVar osu_user_draw_pp("osu_user_draw_pp", true, FCVAR_NONE);
ConVar osu_user_draw_accuracy("osu_user_draw_accuracy", true, FCVAR_NONE);
ConVar osu_user_draw_level("osu_user_draw_level", true, FCVAR_NONE);
ConVar osu_user_draw_level_bar("osu_user_draw_level_bar", true, FCVAR_NONE);

OsuUISongBrowserUserButton::OsuUISongBrowserUserButton(Osu *osu) : CBaseUIButton()
{
	m_osu = osu;

	m_osu_scores_enabled_ref = convar->getConVarByName("osu_scores_enabled");

	m_fPP = 0.0f;
	m_fAcc = 0.0f;
	m_iLevel = 0;
	m_fPercentToNextLevel = 0.0f;

	m_bIsRatingComplete = false;

	m_bIsPPDelta = false;
	m_fPPDelta = 0.0f;
	m_fPPDeltaAnim = 0.0f;

	m_fHoverAnim = 0.0f;
}

void OsuUISongBrowserUserButton::draw(Graphics *g)
{
	if (!m_bVisible) return;

	int yCounter = 0;

	// draw background
	const float backgroundBrightness = m_fHoverAnim * 0.175f;
	g->setColor(COLORf(1.0f, backgroundBrightness, backgroundBrightness, backgroundBrightness));
	g->fillRect(m_vPos.x+1, m_vPos.y+1, m_vSize.x-1, m_vSize.y-1);

	const float iconBorder = m_vSize.y*0.03f;
	const float iconHeight = m_vSize.y - 2*iconBorder;
	const float iconWidth = iconHeight;

	// draw user icon background
	g->setColor(COLORf(1.0f, 0.1f, 0.1f, 0.1f));
	g->fillRect(m_vPos.x + iconBorder + 1, m_vPos.y + iconBorder + 1, iconWidth, iconHeight);

	// draw user icon
	/*
	McFont *iconFont = m_osu->getFontIcons();
	g->setColor(0xffffffff);
	g->pushTransform();
	{
		UString iconString; iconString.insert(0, OsuIcons::USER);
		const float stringWidth = iconFont->getStringWidth(iconString);
		const float stringHeight = iconFont->getStringHeight(iconString);
		const float iconScale = (iconHeight / stringHeight)*0.5f;

		g->scale(iconScale, iconScale);
		g->translate(m_vPos.x + iconBorder + iconWidth/2 - (stringWidth/2)*iconScale, m_vPos.y + m_vSize.y/2 + (stringHeight/2)*iconScale);
		g->drawString(iconFont, iconString);
	}
	g->popTransform();
	*/

	g->setColor(0xffffffff);
	g->pushClipRect(McRect(m_vPos.x + iconBorder + 1, m_vPos.y + iconBorder + 2, iconWidth, iconHeight));
	g->pushTransform();
	{
		const float scale = Osu::getImageScaleToFillResolution(m_osu->getSkin()->getUserIcon(), Vector2(iconWidth, iconHeight));
		g->scale(scale, scale);
		g->translate(m_vPos.x + iconBorder + iconWidth/2 + 1, m_vPos.y + iconBorder + iconHeight/2 + 1);
		g->drawImage(m_osu->getSkin()->getUserIcon());
	}
	g->popTransform();
	g->popClipRect();

	// draw username
	McFont *usernameFont = m_osu->getSongBrowserFont();
	const float usernameScale = 0.5f;
	float usernamePaddingLeft = 0.0f;
	g->pushClipRect(McRect(m_vPos.x + iconBorder, m_vPos.y + iconBorder, m_vSize.x - 2*iconBorder, iconHeight));
	g->pushTransform();
	{
		const float height = m_vSize.y*0.5f;
		const float paddingTopPercent = (1.0f - usernameScale)*0.1f;
		const float paddingTop = height*paddingTopPercent;
		const float paddingLeftPercent = (1.0f - usernameScale)*0.31f;
		usernamePaddingLeft = height*paddingLeftPercent;
		const float scale = (height / usernameFont->getHeight())*usernameScale;

		yCounter += (int)(m_vPos.y + usernameFont->getHeight()*scale + paddingTop);

		g->scale(scale, scale);
		g->translate((int)(m_vPos.x + iconWidth + usernamePaddingLeft), yCounter);
		g->setColor(0xffffffff);
		g->drawString(usernameFont, m_sText);
	}
	g->popTransform();
	g->popClipRect();

	if (m_osu_scores_enabled_ref->getBool())
	{
		// draw rating (or performance (pp) with the rating on the right side), and accuracy
		const bool isPPShown = OsuScoreRatings::isPPShown();
		McFont *performanceFont = m_osu->getSubTitleFont();
		const float performanceScale = 0.3f;
		g->pushTransform();
		{
			const UString ratingString = UString::format("Rating: %.1f", m_rating.overall);
			UString performanceString = (isPPShown ? UString::format("Performance: %ipp", (int)std::round(m_fPP)) : ratingString);
			UString accuracyString = UString::format("Accuracy: %.2f%%", m_fAcc*100.0f);

			const float height = m_vSize.y*0.5f;
			const float paddingTopPercent = (1.0f - performanceScale)*0.25f;
			const float paddingTop = height*paddingTopPercent;
			const float paddingMiddlePercent = (1.0f - performanceScale)*0.15f;
			const float paddingMiddle = height*paddingMiddlePercent;
			const float scale = (height / performanceFont->getHeight())*performanceScale;

			yCounter += performanceFont->getHeight()*scale + paddingTop;

			g->scale(scale, scale);
			g->translate((int)(m_vPos.x + iconWidth + usernamePaddingLeft), yCounter);
			g->setColor(0xffffffff);
			if (!isPPShown || osu_user_draw_pp.getBool())
				g->drawString(performanceFont, performanceString);

			yCounter += performanceFont->getHeight()*scale + paddingMiddle;

			g->translate(0, performanceFont->getHeight()*scale + paddingMiddle);
			if (osu_user_draw_accuracy.getBool())
				g->drawString(performanceFont, accuracyString);

			if (isPPShown && m_rating.overall > 0.0)
			{
				g->translate((int)(m_vSize.x - iconWidth - usernamePaddingLeft - performanceFont->getStringWidth(ratingString)*scale - iconBorder - 3), 0);
				g->drawString(performanceFont, ratingString);
			}
		}
		g->popTransform();

		// draw level
		McFont *scoreFont = m_osu->getSubTitleFont();
		const float scoreScale = 0.3f;
		g->pushTransform();
		{
			UString scoreString = UString::format("LV%i", m_iLevel);

			const float height = m_vSize.y*0.5f;
			const float paddingTopPercent = (1.0f - scoreScale)*0.25f;
			const float paddingTop = height*paddingTopPercent;
			const float scale = (height / scoreFont->getHeight())*scoreScale;

			yCounter += scoreFont->getHeight()*scale + paddingTop;

			g->scale(scale, scale);
			g->translate((int)(m_vPos.x + iconWidth + usernamePaddingLeft), yCounter);
			g->setColor(0xffffffff);
			if (osu_user_draw_level.getBool())
				g->drawString(scoreFont, scoreString);
		}
		g->popTransform();

		// draw level percentage bar (to next level)
		if (osu_user_draw_level_bar.getBool())
		{
			const float barBorder = (int)(iconBorder);
			const float barHeight = (int)(m_vSize.y - 2*barBorder)*0.1f;
			const float barWidth = (int)((m_vSize.x - 2*barBorder)*0.55f);
			g->setColor(0xffaaaaaa);
			g->drawRect(m_vPos.x + m_vSize.x - barWidth - barBorder - 1, m_vPos.y + m_vSize.y - barHeight - barBorder, barWidth, barHeight);
			g->fillRect(m_vPos.x + m_vSize.x - barWidth - barBorder - 1, m_vPos.y + m_vSize.y - barHeight - barBorder, barWidth*clamp<float>(m_fPercentToNextLevel, 0.0f, 1.0f), barHeight);
		}

		// draw rating/pp increase/decrease delta
		McFont *deltaFont = performanceFont;
		const float deltaScale = 0.4f;
		if (m_fPPDeltaAnim > 0.0f)
		{
			UString performanceDeltaString = UString::format((m_bIsPPDelta ? "%.1fpp" : "%.2f"), m_fPPDelta);
			if (m_fPPDelta > 0.0f)
				performanceDeltaString.insert(0, L'+');

			const float border = (int)(iconBorder);

			const float height = m_vSize.y*0.5f;
			const float scale = (height / deltaFont->getHeight())*deltaScale;

			const float performanceDeltaStringWidth = deltaFont->getStringWidth(performanceDeltaString) * scale;

			const Vector2 backgroundSize = Vector2(performanceDeltaStringWidth + border, deltaFont->getHeight()*scale + border*3);
			const Vector2 pos = Vector2(m_vPos.x + m_vSize.x - performanceDeltaStringWidth - border, m_vPos.y + border);
			const Vector2 textPos = Vector2(pos.x, pos.y + deltaFont->getHeight()*scale);

			// background (to ensure readability even with stupid long usernames)
			g->setColor(COLORf(1.0f, backgroundBrightness, backgroundBrightness, backgroundBrightness)); // NOTE: this must match the general background rect color in order to merge seamlessly
			g->setAlpha(1.0f - (1.0f - m_fPPDeltaAnim)*(1.0f - m_fPPDeltaAnim));
			g->fillRect(pos.x, pos.y, backgroundSize.x, backgroundSize.y);

			// delta text
			g->pushTransform();
			{
				g->scale(scale, scale);
				g->translate((int)textPos.x, (int)textPos.y);

				g->translate(1, 1);
				g->setColor(0xff000000);
				g->setAlpha(m_fPPDeltaAnim);
				g->drawString(deltaFont, performanceDeltaString);

				g->translate(-1, -1);
				g->setColor(m_fPPDelta > 0.0f ? 0xff00ff00 : 0xffff0000);
				g->setAlpha(m_fPPDeltaAnim);
				g->drawString(deltaFont, performanceDeltaString);
			}
			g->popTransform();
		}
	}
}

void OsuUISongBrowserUserButton::update()
{
	CBaseUIButton::update();
	if (!m_bVisible) return;

	if (isMouseInside() && m_vTooltipLines.size() > 0)
	{
		m_osu->getTooltipOverlay()->begin();
		for (int i=0; i<m_vTooltipLines.size(); i++)
		{
			m_osu->getTooltipOverlay()->addLine(m_vTooltipLines[i]);
		}
		if (m_rating.overall > 0.0)
		{
			m_osu->getTooltipOverlay()->addLine(UString::format("Rating: %.2f", m_rating.overall));
			for (int i=0; i<OsuRating::NUM_SKILLS; i++)
			{
				m_osu->getTooltipOverlay()->addLine(UString::format("%s: %.2f", OsuRating::skillName(i), m_rating.skill[i]));
			}
		}
		const int numScoresLeft = m_osu->getSongBrowser()->getDatabase()->getScoreRatings()->getNumScoresLeft();
		if (numScoresLeft > 0)
			m_osu->getTooltipOverlay()->addLine(UString::format("Rating scores in the background ... (%i left)", numScoresLeft));
		m_osu->getTooltipOverlay()->end();
	}
}

void OsuUISongBrowserUserButton::updateUserStats()
{
	OsuDatabase::PlayerStats stats = m_osu->getSongBrowser()->getDatabase()->calculatePlayerStats(m_sText);

	OsuScoreRatings *scoreRatings = m_osu->getSongBrowser()->getDatabase()->getScoreRatings();
	const OsuRating::Ratings rating = scoreRatings->getPlayerRating(m_sText);
	const bool isRatingComplete = (scoreRatings->getNumScoresLeft() < 1);

	const bool isPPShown = OsuScoreRatings::isPPShown();

	// NOTE: a different player, or scores which were only rated just now in the background, are no progress
	const float ratingDelta = rating.overall - m_rating.overall;
	const bool changedRating = (!isPPShown && std::abs(ratingDelta) >= 0.005f && m_rating.overall > 0.0 && rating.overall > 0.0
								&& m_sRatingPlayerName == m_sText && m_bIsRatingComplete && isRatingComplete);

	const bool changedPP = (isPPShown && m_fPP != stats.pp);
	const bool changed = (changedPP || changedRating || m_fAcc != stats.accuracy || m_iLevel != stats.level || m_fPercentToNextLevel != stats.percentToNextLevel);

	const bool isFirstLoad = (m_fPP == 0.0f);
	const float newPPDelta = (stats.pp - m_fPP);
	if (changedPP || changedRating)
	{
		m_bIsPPDelta = isPPShown;
		m_fPPDelta = (isPPShown ? newPPDelta : ratingDelta);
	}

	m_fPP = stats.pp;
	m_fAcc = stats.accuracy;
	m_iLevel = stats.level;
	m_fPercentToNextLevel = stats.percentToNextLevel;
	m_rating = rating;
	m_sRatingPlayerName = m_sText;
	m_bIsRatingComplete = isRatingComplete;

	if (changed)
	{
		anim->moveQuadOut(&m_fHoverAnim, 1.5f, 0.2f, true);
		anim->moveLinear(&m_fHoverAnim, 0.0f, 1.5f, 0.2f);

		if (changedRating || (changedPP && !isFirstLoad && m_fPPDelta != 0.0f && m_fPP != 0.0f))
		{
			m_fPPDeltaAnim = 1.0f;
			anim->moveLinear(&m_fPPDeltaAnim, 0.0f, 25.0f, true);
		}
	}
}

void OsuUISongBrowserUserButton::onMouseInside()
{
	CBaseUIButton::onMouseInside();
	anim->moveLinear(&m_fHoverAnim, 1.0f, 0.15f*(1.0f - m_fHoverAnim), true);
}

void OsuUISongBrowserUserButton::onMouseOutside()
{
	CBaseUIButton::onMouseOutside();
	anim->moveLinear(&m_fHoverAnim, 0.0f, 0.15f*m_fHoverAnim, true);
}
