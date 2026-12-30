/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: W3DDisplay.cpp ///////////////////////////////////////////////////////
//
// W3D Implementation for the Game Display which is responsible for creating
// and maintaining the entire visual display
//
// Author: Colin Day, April 2001
//
///////////////////////////////////////////////////////////////////////////////

// SYSTEM INCLUDES ////////////////////////////////////////////////////////////
#include <numeric>
#include <algorithm>
#include <functional>
#include <stdlib.h>
#include <windows.h>
// GeneralsX @bugfix BenderAI 13/02/2026 - io.h is Windows-specific, use unistd.h on Linux
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h> // access() for file existence checks
#endif
#include <time.h>
#include <vector>

// USER INCLUDES //////////////////////////////////////////////////////////////
#include "Common/HostApp.h"
#include "Common/FramePacer.h"
#include "Common/ThingFactory.h"
#include "Common/GlobalData.h"
#include "Common/PerfTimer.h"
#include "GeneralsX/Diagnostics/PerfStats.h"
#include "Lib/Profile.h"
#include "Common/FileSystem.h"
#include "Common/LocalFileSystem.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "Common/GameLOD.h"
#include "Common/DrawModule.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Module/PhysicsUpdate.h"

#include "GameClient/Drawable.h"
#include "GameClient/GameText.h"
#include "GameClient/GraphDraw.h"
#include "GameClient/Line2D.h"
#include "GameClient/Keyboard.h"
#include "GameClient/Mouse.h"
#include "GameClient/GlobalLanguage.h"
#include "GameClient/Water.h"

#include "GameNetwork/NetworkInterface.h"
#include "Common/ModelState.h"
#include "Lib/BaseType.h"
#include "W3DDevice/Common/W3DConvert.h"
#include "models/store.h"
#include "W3DDevice/GameClient/W3DGameClient.h"
#include "W3DDevice/GameClient/W3DFileSystem.h"
#include "W3DDevice/GameClient/W3DDynamicLight.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "W3DDevice/GameClient/Scenery.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "W3DDevice/GameClient/W3DTerrainTracks.h"
#include "W3DDevice/GameClient/W3DVideoBuffer.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/W3DScreenshot.h"
#include "WWMath/wwmath.h"
#include "WWLib/Vector.h"
#include "WWLib/wwstring.h"
#include "WWLib/widestring.h"
#include "flat/shapes.h"
#include "flat/texture.h"
#include "WW3D2/ww3d.h"
#include "WW3D2/mesh.h"
#include "models/figure.h"
#include "Common/OptionPreferences.h"
#include "models/mesh_model.h"
#include "WWLib/TARGA.h"

#include "GameLogic/ScriptEngine.h"		// For TheScriptEngine - jkmcd
#include "GameLogic/GameLogic.h"
#ifdef DUMP_PERF_STATS
#include "GameLogic/PartitionManager.h"
#endif

// Read by the error dialogs and by GameEngine.cpp. The command line sets it to false when there is no window.
bool DX8Wrapper_IsWindowed = true;

#include <Utility/algorithm_adapter.h>


// DEFINE AND ENUMS ///////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////
// DEFINITIONS ////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

//=============================================================================
RTS3DScene *W3DDisplay::m_3DScene = nullptr;
WW3DAssetManager *W3DDisplay::m_assetManager = nullptr;

//=============================================================================
	// note, can't use the ones from PerfTimer.h 'cuz they are currently
	// only valid when "-vtune" is used... (srj)
// GeneralsX @build BenderAI 13/02/2026 Add platform-specific performance counter wrappers
inline Int64 getPerformanceCounter()
{
	Int64 tmp;
#ifdef _WIN32
	QueryPerformanceCounter((LARGE_INTEGER*)&tmp);
#else
	// Linux: Use time_compat.h wrapper which calls clock_gettime(CLOCK_MONOTONIC)
	QueryPerformanceCounter(&tmp);
#endif
	return tmp;
}

// W3DDisplay::W3DDisplay =====================================================
/** */
//=============================================================================
W3DDisplay::W3DDisplay()
{
	Int i;

	m_initialized = false;
	m_assetManager = nullptr;
	m_3DScene = nullptr;
	m_averageFPS = TheGlobalData->m_framesPerSecondLimit;
	m_low1PercentFPS = TheGlobalData->m_framesPerSecondLimit;
#if defined(RTS_DEBUG)
	m_timerAtCumuFPSStart = 0;
#endif
	m_isClippedEnabled = FALSE;
	m_clipRegion.lo.x = 0;
	m_clipRegion.lo.y = 0;
	m_clipRegion.hi.x = 0;
	m_clipRegion.hi.y = 0;

	for (i = 0; i < DisplayStringCount; i++)
		m_displayStrings[i] = nullptr;
	m_benchmarkDisplayString = nullptr;
	m_fpsOverlayString = nullptr;
	m_lastFpsOverlayUpdateMs = 0;
	m_cinematicDisplayString = nullptr;

	m_historyOffset = 0;
	m_historyCount = 1;
	m_lastUpdateTime64 = 0;
	m_lastLow1PercentUpdateMs = 0;
	m_currentFPS = 30.0f;
	std::fill(m_durationHistory, m_durationHistory + FPS_HISTORY_SIZE, QuantizedUnsignedShort((UnsignedShort)(QuantizedTicksPerSecond / 30)));

}

// W3DDisplay::~W3DDisplay ====================================================
/** */
//=============================================================================
W3DDisplay::~W3DDisplay()
{
	// delete the display strings
	for (int i = 0; i < DisplayStringCount; i++)
		TheDisplayStringManager->freeDisplayString(m_displayStrings[i]);

	// TheSuperHackers @fix Mauller/Tomsons26 28/04/2025 Free benchmark display string
	if( m_benchmarkDisplayString ) {
		TheDisplayStringManager->freeDisplayString(m_benchmarkDisplayString);
	}

	if( m_fpsOverlayString ) {
		TheDisplayStringManager->freeDisplayString(m_fpsOverlayString);
		m_fpsOverlayString = nullptr;
	}

	TheDisplayStringManager->freeDisplayString(m_cinematicDisplayString);

	//
	// delete all our views now since they are W3D views and we need to
	// free them BEFORE we shutdown W3D
	//
	Display::deleteViews();

	REF_PTR_RELEASE( m_3DScene );


	// shutdown
	m_assetManager->Free_Assets();
	delete m_assetManager;
	WWMath::Shutdown();
	delete TheW3DFileSystem;
	TheW3DFileSystem = nullptr;

}

Int W3DDisplay::getDisplayModeCount()
{
	return 1; // the host decides
}

void W3DDisplay::getDisplayModeDescription(Int modeIndex, Int *xres, Int *yres, Int *bitDepth)
{
	*xres = getWidth(); *yres = getHeight(); *bitDepth = 32;
}

void W3DDisplay::setGamma(Real gamma, Real bright, Real contrast, Bool calibrate)
{
	// the host reads m_displayGamma
}

/** Set resolution of display */
//=============================================================================
Bool W3DDisplay::setDisplayMode( UnsignedInt xres, UnsignedInt yres, UnsignedInt bitdepth, Bool windowed )
{
	if (!TheHostApp.runsUi)
		return FALSE; // no screen

	Display::setDisplayMode(xres, yres, bitdepth, windowed);
	WW3DAssetManager::Get_Instance()->Free_All_FontChars_Glyph_Caches();
	return TRUE;
}

Bool W3DDisplay::getViewportRect( Int& x, Int& y, Int& width, Int& height ) const
{
	return FALSE;
}

// W3DDisplay::initAssets =====================================================
/** */
//=============================================================================
void W3DDisplay::initAssets()
{

}

// W3DDisplay::init ===========================================================
/** Initialize or re-initialize the W3D display system.  Here we need to
  * create our window, and get our 3D hardware setup and online */
//=============================================================================
void W3DDisplay::init()
{

	//
	// call our base class init, this method should be able to handle re-entry
	// with its own logic
	//
	Display::init();

	// handle re-entry for ourselves
	if( m_initialized )
	{

		/// @todo W3DDisplay needs RE-init logic!
		return;

	}
	// Override the W3D File system
	TheW3DFileSystem = NEW W3DFileSystem;

	// init the Westwood math library
	WWMath::Init();

	if (TheHostApp.draws)
	{
		m_3DScene = NEW_REF( RTS3DScene, () ); // never rendered, the host reads what is in it
		if (TheHostApp.runsUi)
		{
			setWidth( TheGlobalData->m_xResolution );
			setHeight( TheGlobalData->m_yResolution );
			setBitDepth( DEFAULT_DISPLAY_BIT_DEPTH );
		}
	}

	// create a new asset manager
	m_assetManager = NEW WW3DAssetManager;


	initAssets();


	// we're now online
	m_initialized = true;
	m_lastUpdateTime64 = getPerformanceCounter();
}

// W3DDisplay::reset ===========================================================
/** Reset the W3D display system.  Here we need to
  * remove the objects from the previous map. */
//=============================================================================
void W3DDisplay::reset()
{

	Display::reset();


	// TheSuperHackers @tweak Discard the current glyphs and start with a clean slate.
	// This can reduce the memory overhead from glyphs that are no longer needed from here on.
	WW3DAssetManager::Get_Instance()->Free_All_FontChars_Glyph_Caches();

	// Remove all render objects.

	if (m_3DScene != nullptr)
	{
		SceneIterator *sceneIter = m_3DScene->Create_Iterator();
		sceneIter->First();
		while(!sceneIter->Is_Done()) {
			RenderObjClass * robj = sceneIter->Current_Item();
			robj->Add_Ref();
			m_3DScene->Remove_Render_Object(robj);
			robj->Release_Ref();
			sceneIter->Next();
		}
		m_3DScene->Destroy_Iterator(sceneIter);
	}

	m_isClippedEnabled = FALSE;

	// release any unused assets from W3D
	/// @todo really need that "scene abstraction", having this stuff in the display is icky
	m_assetManager->Release_Unused_Assets();

	if (TheWritableGlobalData)
		TheWritableGlobalData->m_drawSkyBox =0;
}

Real W3DDisplay::calculateLow1PercentFPS(Real timeWindowSeconds)
{
	UnsignedInt unitsSum = 0;
	Int sampleCount = 0;
	const UnsignedInt windowUnits = (UnsignedInt)(timeWindowSeconds * QuantizedTicksPerSecond);
	UnsignedShort sortBuffer[FPS_HISTORY_SIZE];

	Int i;
	for (i = 0; i < m_historyCount; ++i)
	{
		Int idx = (m_historyOffset - 1 - i) & (FPS_HISTORY_SIZE - 1);
		const UnsignedShort units = m_durationHistory[idx].getValue();
		unitsSum += units;
		sortBuffer[sampleCount++] = units;

		if (unitsSum >= windowUnits)
		{
			break;
		}
	}

	const Int low1PercentSampleCount = std::max((sampleCount + 50) / 100, 1);

	std::nth_element(sortBuffer, sortBuffer + low1PercentSampleCount, sortBuffer + sampleCount, std::greater<UnsignedShort>());

	UnsignedInt durationUnitsSum = 0;
	for (i = 0; i < low1PercentSampleCount; ++i)
	{
		durationUnitsSum += sortBuffer[i];
	}

	return (Real)low1PercentSampleCount * QuantizedTicksPerSecond / (Real)durationUnitsSum;
}


Real W3DDisplay::getAverageFPS()
{
	return m_averageFPS;
}

Real W3DDisplay::getLow1PercentFPS()
{
	const UnsignedInt now = timeGetTime();
	const UnsignedInt elapsedMs = now - m_lastLow1PercentUpdateMs;
	if (elapsedMs >= 1000)
	{
		m_low1PercentFPS = calculateLow1PercentFPS(3.0f);
		m_lastLow1PercentUpdateMs = now - (elapsedMs % 1000);
	}
	return m_low1PercentFPS;
}

Real W3DDisplay::getCurrentFPS()
{
	return m_currentFPS;
}

Int W3DDisplay::getLastFrameDrawCalls()
{
	return 0;
}

// W3DDisplay::update =========================================================
/** Update the client state of the W3D Display */
//=============================================================================
void W3DDisplay::update()
{
	Display::update();

	if (TheHostApp.runsUi)
	{
		updateViews();
		return;
	}
	return;
}

//=============================================================================
void W3DDisplay::step()
{
	stepViews();
	TheScenery.step();
}

// Everything in 2D over the world: menus, control bar, mouse, movies, letter box and cinematic text.
void W3DDisplay::drawInterface(UnsignedInt now)
{
	// GeneralsX @feature ClaudeCode 22/11/2026 Menus are laid out in the centred UI layout rect on displays wider
	// than 16:9. Cover the shell map on both sides of that rect so the menu sits between black bars.
	if (TheGameLogic && TheGameLogic->isInShellGame())
	{
		const Int uiOriginX = getUILayoutOriginX();
		if (uiOriginX > 0)
		{
			const UnsignedInt barColor = 0xFF000000;
			drawFillRect( 0, 0, uiOriginX, m_height, barColor );
			drawFillRect( uiOriginX + getUILayoutWidth(), 0, m_width - uiOriginX - getUILayoutWidth(), m_height, barColor );
		}
	}

	// draw the user interface
	{
		GeneralsX::Diagnostics::PerfStats::ScopedNsTimer perfUiTimer(&GeneralsX::Diagnostics::PerfStats::addUi2dNs);
		TheInGameUI->DRAW();

		// end of video example code

		// draw the mouse
		if( TheMouse )
			TheMouse->DRAW();
	}

	if ( m_videoStream && m_videoBuffer )
	{
		// TheSuperHackers @bugfix Mauller 20/07/2025 scale videos based on screen size so they are shown in their original aspect
		drawScaledVideoBuffer( m_videoBuffer, m_videoStream );
	}

	// render letter box before debug display so debug info isn't hidden
	renderLetterBox(now);

	// display cinematicText over the black
	if( m_cinematicText != AsciiString::TheEmptyString && m_cinematicTextFrames != 0)
	{
		if( m_cinematicDisplayString == nullptr )
			m_cinematicDisplayString = TheDisplayStringManager->newDisplayString();

		// set word wrap if necessary

		Int wordWrapWidth = TheDisplay->getWidth() - 20;
		m_cinematicDisplayString->setWordWrap( wordWrapWidth );
		m_cinematicDisplayString->setWordWrapCentered( TRUE );

		UnicodeString text;
		text.translate( m_cinematicText );
		m_cinematicDisplayString->setText( text );
		Color color = GameMakeColor( 255, 255, 255, 255 );  // white
		Color backColor = GameMakeColor( 0, 0, 0, 0 );      // black
		m_cinematicDisplayString->setFont( m_cinematicFont );
		Int height = TheDisplay->getHeight() * .9;

		Int width;
		if( m_cinematicDisplayString->getWidth() > TheDisplay->getWidth() )
			width = 20;
		else
			width = ( TheDisplay->getWidth() - m_cinematicDisplayString->getWidth() ) / 2;
		m_cinematicDisplayString->draw( width, height, color, backColor );

		m_cinematicTextFrames = std::max(0, (Int)m_cinematicTextFrames - WW3D::Get_Sync_Steps());
	}
}

//DECLARE_PERF_TIMER(BigAssRenderLoop)

// W3DDisplay::draw ===========================================================
/** Draw the entire W3D Display */
//=============================================================================
//DECLARE_PERF_TIMER(W3DDisplay_draw)
void W3DDisplay::draw()
{
	//USE_PERF_TIMER(W3DDisplay_draw)
	PROFILER_SECTION_NAME("W3DDisplay::draw");
	GeneralsX::Diagnostics::PerfStats::ScopedTimer perfRenderTimer(GeneralsX::Diagnostics::PerfStats::addRenderUs);

	if (TheHostApp.runsUi)
	{
		// The clock of the animations, as further below for the original drawing.
		WW3D::Update_Logic_Frame_Time(TheFramePacer->getLogicTimeStepMilliseconds());
		static UnsignedInt s_stepBefore = 0;
		const UnsignedInt stepNow = TheGameLogic->getFrame(), passed = stepNow - s_stepBefore;
		s_stepBefore = stepNow;
		WW3D::Sync(!TheGameLogic->hasUpdated() ? 0 : passed <= 8 ? std::max(1, (Int)passed) : 1); // the engine never does more than 8 for one picture: another game
		// The most detailed level, as further below. The level it starts with leaves out the less important particles.
		TheGameLODManager->setDynamicLODLevel(DYNAMIC_GAME_LOD_VERY_HIGH);
		if (!((!TheFramePacer->isTimeFrozen() || TheFramePacer->isGameHalted()) && TheScriptEngine->isTimeFast()))
		{
			if (TheGlobalData->m_loadScreenRender == TRUE)
				TheInGameUI->draw();
			else if (!TheGlobalData->m_breakTheMovie)
			{
				if (TheHostApp.viewStarts) TheHostApp.viewStarts();
				drawViews();
				drawInterface(timeGetTime());
			}
			TheHostApp.frameDrawn();
		}
		return;
	}
	return;
}

#define LETTER_BOX_FADE_TIME	1000.0f		///1000 ms.

/** Render letter-box border at top/bottom of display
*/
void W3DDisplay::renderLetterBox(UnsignedInt currentTime)
{
		if (m_letterBoxEnabled)
		{	if (m_letterBoxFadeLevel != 1.0f)
			{
				m_letterBoxFadeLevel = (currentTime - m_letterBoxFadeStartTime)/LETTER_BOX_FADE_TIME;
				if (m_letterBoxFadeLevel > 1.0f)
					m_letterBoxFadeLevel = 1.0f;
			}

			UnsignedInt lbcolor = (Int)(m_letterBoxFadeLevel * 255.0f) << 24;

#ifdef SLIDE_LETTERBOX
			Int height = (Int)(getHeight() * 0.12f * m_letterBoxFadeLevel);
			TheTacticalView->setOrigin(0, height);
#else
			drawFillRect( 0, 0, m_width, (m_height-(9.0f/16.0f * m_width))*0.5f, lbcolor );
			drawFillRect( 0, m_height-(m_height-(9.0f/16.0f * m_width))*0.5f, m_width, m_height, lbcolor );
#endif
		}
		else
		{
			//letter box is disabled, but may still be fading out
			if (m_letterBoxFadeLevel != 0.0f)
			{
				m_letterBoxFadeLevel = 1.0f - (currentTime - m_letterBoxFadeStartTime)/LETTER_BOX_FADE_TIME;
				if (m_letterBoxFadeLevel < 0.0f)
					m_letterBoxFadeLevel = 0.0f;

				UnsignedInt lbcolor = (Int)(m_letterBoxFadeLevel * 255.0f) << 24;

#ifdef SLIDE_LETTERBOX
				Int height = (Int)(getHeight() * 0.12f * m_letterBoxFadeLevel);
				TheTacticalView->setOrigin(0, height);
#else
				drawFillRect( 0, 0, m_width, (m_height-(9.0f/16.0f * m_width))*0.5f, lbcolor );
				//drawFillRect( 0, m_height-(m_height-(9.0f/16.0f * m_width))*0.5f, m_width, m_height, lbcolor );
#endif
			}
			else
			{
				//box has finished fading out
#ifdef SLIDE_LETTERBOX
				TheTacticalView->setOrigin(0, 0);
#else
				m_letterBoxEnabled = FALSE;
#endif
			}
		}
}

Bool W3DDisplay::isLetterBoxFading()
{
	if (m_letterBoxEnabled && m_letterBoxFadeLevel != 1.0f)
		return TRUE;
	if (!m_letterBoxEnabled && m_letterBoxFadeLevel != 0.0f)
		return TRUE;
	return FALSE;
}

//WST 10/2/2002 added query function.  JSC Integrated 5/20/03
Bool W3DDisplay::isLetterBoxed()
{
	return (m_letterBoxEnabled);
}

// W3DDisplay::createLightPulse ===============================================
/** Create a "light pulse" which is a dynamic light that grows, decays
	* and vanishes over several frames */
//=============================================================================
void W3DDisplay::createLightPulse( const Coord3D *pos, const RGBColor *color,
																	 Real innerRadius, Real attenuationWidth,
																	 UnsignedInt increaseFrameTime,
																	 UnsignedInt decayFrameTime//, Bool donut
																	 )
{
	if (m_3DScene == nullptr)
		return;
	if (innerRadius+attenuationWidth<2.0*PATHFIND_CELL_SIZE_F + 1.0f) {
		return; // it basically won't make any visual difference.  jba.
	}
	W3DDynamicLight * theDynamicLight = m_3DScene->getADynamicLight();
	// turn it on.
	theDynamicLight->setEnabled(true);

	theDynamicLight->Set_Ambient( Vector3( color->red, color->green, color->blue ) );
	theDynamicLight->Set_Diffuse( Vector3( color->red, color->green, color->blue) );
	theDynamicLight->Set_Position(Vector3(pos->x, pos->y, pos->z));
	theDynamicLight->Set_Far_Attenuation_Range(innerRadius, innerRadius + attenuationWidth);
	theDynamicLight->setFrameFade(increaseFrameTime, decayFrameTime);
	theDynamicLight->setDecayRange();
	theDynamicLight->setDecayColor();
	//theDynamicLight->setDonut(donut);
	// (gth) CNC3 enable far attenuation.  C&C3 defaults to disabled.  Must enable to match Generals. MW 8-06-03
	theDynamicLight->Set_Flag(LightClass::FAR_ATTENUATION,true);
}

void W3DDisplay::toggleLetterBox()
{
	m_letterBoxEnabled = !m_letterBoxEnabled;
	m_letterBoxFadeStartTime = timeGetTime();

	//WST  9/18/2002 This is not a script api to prevent cheat. JSC Integrated 5/20/03
	if( TheTacticalView )
	{
		TheTacticalView->setZoomLimited( !m_letterBoxEnabled );
	}
}

void W3DDisplay::enableLetterBox(Bool enable)
{
	if (enable)
	{
		if (!m_letterBoxEnabled)
		{
			//letterbox mode not previously enabled
			m_letterBoxEnabled = TRUE;
			m_letterBoxFadeStartTime = timeGetTime();

			//WST  9/18/2002 - This is not a script api to prevent cheat.  JSC Integrated 5/20/03
			if( TheTacticalView )
			{
				TheTacticalView->setZoomLimited( 0 );
			}
		}
	}
	else
	{
		if (m_letterBoxEnabled)
		{
			//letterbox mode no previously disabled
			m_letterBoxEnabled = FALSE;
			m_letterBoxFadeStartTime = timeGetTime();

			//WST  9/18/2002. JSC Integrated 5/20/03
			if( TheTacticalView )
			{
				TheTacticalView->setZoomLimited( 1 );
			}
		}
	}
}

// W3DDisplay::setTimeOfDay ===================================================
/** */
//=============================================================================
void W3DDisplay::setTimeOfDay( TimeOfDay tod )
{
	const GlobalData::TerrainLighting *ol=&TheGlobalData->m_terrainObjectsLighting[tod][0];

	if( m_3DScene )
	{
		m_3DScene->Set_Ambient_Light( Vector3(ol->ambient.red, ol->ambient.green, ol->ambient.blue) );
	}

	if(TheTerrainRenderObject) {
		TheTerrainRenderObject->setTimeOfDay(tod);
		TheTacticalView->forceRedraw();
	}
}

// W3DDisplay::drawLine =======================================================
/** draw a line on the display in pixel coordinates with the specified color */
//=============================================================================
void W3DDisplay::drawLine( Int startX, Int startY, Int endX, Int endY, Real lineWidth, UnsignedInt lineColor )
{
	flat::line( Vector2( startX, startY ), Vector2( endX, endY ), lineWidth, lineColor, lineColor );
}

void W3DDisplay::drawLine( Int startX, Int startY, Int endX, Int endY, Real lineWidth, UnsignedInt lineColor1, UnsignedInt lineColor2 )
{
	flat::line( Vector2( startX, startY ), Vector2( endX, endY ), lineWidth, lineColor1, lineColor2 );
}

// W3DDisplay::drawOpenRect ===================================================
//=============================================================================
void W3DDisplay::drawOpenRect( Int startX, Int startY, Int width, Int height,
															 Real lineWidth, UnsignedInt lineColor )
{

	if (m_isClippedEnabled)
	{
		ICoord2D start, end, returnStart, returnEnd;
		start.x = startX;
		start.y = startY;

		end.x = start.x;
		end.y = start.y + height;
		if(ClipLine2D(&start, &end, &returnStart, &returnEnd, &m_clipRegion ))
			drawLine( returnStart.x, returnStart.y, returnEnd.x, returnEnd.y, lineWidth, lineColor);

		end.x = start.x + width;
		end.y = start.y;
		if(ClipLine2D(&start, &end, &returnStart, &returnEnd, &m_clipRegion ))
			drawLine( returnStart.x, returnStart.y, returnEnd.x, returnEnd.y, lineWidth, lineColor);

		start.x = startX + width;
		start.y = startY;
		end.x = start.x;
		end.y = start.y + height;
		if(ClipLine2D(&start, &end, &returnStart, &returnEnd, &m_clipRegion ))
			drawLine( returnStart.x, returnStart.y, returnEnd.x, returnEnd.y, lineWidth, lineColor);

		start.x = startX;
		start.y = startY + height;
		end.x = start.x + width;
		end.y = start.y;
		if(ClipLine2D(&start, &end, &returnStart, &returnEnd, &m_clipRegion ))
			drawLine( returnStart.x, returnStart.y, returnEnd.x, returnEnd.y, lineWidth, lineColor);
	}
	else
	{
		flat::outline( RectClass( startX, startY, startX + width, startY + height ), lineWidth, lineColor );
	}

}

// W3DDisplay::drawFillRect ===================================================
//=============================================================================
void W3DDisplay::drawFillRect( Int startX, Int startY, Int width, Int height,
															 UnsignedInt color )
{
	flat::rectangle( RectClass( startX, startY, startX + width, startY + height ), color );
}

// The part of a clock from one percent to another, clockwise from the top. Its hand reaches each corner so many percent after the quarter before.
static void drawClock( Int x, Int y, Int width, Int height, Int from, Int to, Int corner, UnsignedInt color )
{
	const Vector2 middle( x + width/2, y + height/2 );
	const Int left = x, top = y, right = x + width, bottom = y + height;
	const Vector2 edge[] = { Vector2( middle.X, top ), Vector2( right, top ), Vector2( right, middle.Y ), Vector2( right, bottom ), Vector2( middle.X, bottom ),
		Vector2( left, bottom ), Vector2( left, middle.Y ), Vector2( left, top ), Vector2( middle.X, top ) };
	for( Int i = 0; i < 8; ++i )
	{
		const Int quarter = i / 2 * 25, begin = i % 2 ? quarter + corner : quarter, end = i % 2 ? quarter + 25 : quarter + corner;
		const Int a = std::max( from, begin ), b = std::min( to, end );
		if( a >= b ) continue;
		const Vector2 way = (edge[i + 1] - edge[i]) / (Real)(end - begin);
		flat::triangle( middle, edge[i] + way * (Real)(a - begin), edge[i] + way * (Real)(b - begin), color );
	}
}

/// Draw a percentage of a rectangle, much like a clock (0 to x%)
void W3DDisplay::drawRectClock(Int startX, Int startY, Int width, Int height, Int percent, UnsignedInt color)
{
	if( percent >= 1 && percent <= 100 )
		drawClock( startX, startY, width, height, 0, percent, 12, color );
}

/// Draw the rest (x% to 100), which "reveals" an icon as it goes towards completion
void W3DDisplay::drawRemainingRectClock(Int startX, Int startY, Int width, Int height, Int percent, UnsignedInt color)
{
	if( percent >= 0 && percent <= 99 )
		drawClock( startX, startY, width, height, percent, 100, 13, color );
}

// W3DDisplay::drawImage ======================================================
/** Draws an images at the screen coordinates and keeps it within the end
	* screen coords specified */
//=============================================================================
void W3DDisplay::drawImage( const Image *image, Int startX, Int startY,
														Int endX, Int endY, Color color, DrawImageMode mode)
{

	// sanity
	if( image == nullptr )
		return;

	if (m_isClippedEnabled)
	{
		if (endX <= m_clipRegion.lo.x ||
			endY <= m_clipRegion.lo.y ||
			startX >= m_clipRegion.hi.x ||
			startY >= m_clipRegion.hi.y)
		{
			return;	//nothing to render
		}
	}

	// !!
	// Remember to update the GUIEditDisplay::drawImage when you make
	// changes to this, it technically uses W3D code to render itself,
	// but it not derived on the W3DDisplay
	// !!

	const Bool own = BitIsSet( image->getStatus(), IMAGE_STATUS_RAW_TEXTURE );
	TextureClass *texture = own ? (TextureClass *)image->getRawTextureData() : WW3DAssetManager::Get_Instance()->Get_Texture( image->getFilename().str() );

	// Turned by 90 degrees the picture's own height goes from left to right and its width from the bottom to the top.
	const Region2D *uv = image->getUV();
	const Bool turned = BitIsSet( image->getStatus(), IMAGE_STATUS_ROTATED_90_CLOCKWISE );
	RectClass from = turned ? RectClass( uv->lo.y, uv->hi.x, uv->hi.y, uv->lo.x ) : RectClass( uv->lo.x, uv->lo.y, uv->hi.x, uv->hi.y );
	RectClass at( startX, startY, endX, endY );
	if (m_isClippedEnabled)
		at = flat::cut( at, RectClass( m_clipRegion.lo.x, m_clipRegion.lo.y, m_clipRegion.hi.x, m_clipRegion.hi.y ), from );

	// EA's game means to add the light of a picture in one of the modes, but draws it as a solid one.
	const flat::Paint paint = { texture, mode == DRAW_IMAGE_ADDITIVE || mode == DRAW_IMAGE_SOLID, mode == DRAW_IMAGE_GRAYSCALE };
	flat::quad( paint, at, from, color, turned );

	if (!own)
		REF_PTR_RELEASE(texture);
}

//============================================================================
// W3DDisplay::createVideoBuffer
//============================================================================

VideoBuffer*	W3DDisplay::createVideoBuffer()
{
	return NEW W3DVideoBuffer( VideoBuffer::TYPE_X8R8G8B8 );	// plain memory, another program shows it
}

//============================================================================
// W3DDisplay::drawScaledVideoBuffer
//============================================================================

void W3DDisplay::drawScaledVideoBuffer( VideoBuffer *buffer, VideoStreamInterface *stream )
{
	// TheSuperHackers @bugfix Mauller 20/07/2025 scale videos based on screen size so they are shown in their original aspect
	Real videoAspect = (Real)stream->width() / (Real)stream->height();
	Real displayAspect = (Real)getWidth() / (Real)getHeight();
	Bool wideAspect = displayAspect >= videoAspect;

	Int startX = 0;
	Int endX = 0;
	Int startY = 0;
	Int endY = 0;

	if (wideAspect)
	{
		// TheSuperHackers @info if we are in a wide aspect, we scale the videos width and fill the height
		Real heightScale = (Real)getHeight() / (Real)stream->height();
		startX = (getWidth() / 2.0f) - (stream->width() * heightScale / 2.0f);
		endX = (getWidth() / 2.0f) + (stream->width() * heightScale / 2.0f);

		endY = getHeight();
	}
	else
	{
		// TheSuperHackers @info if we are in a narrow aspect, we scale the videos height and fill the width
		Real widthScale = (Real)getWidth() / (Real)stream->width();
		startY = (getHeight() / 2.0f) - (stream->height() * widthScale / 2.0f);
		endY = (getHeight() / 2.0f) + (stream->height() * widthScale / 2.0f);

		endX = getWidth();
	}

	drawVideoBuffer( buffer, startX, startY, endX, endY );
}

//============================================================================
// W3DDisplay::drawVideoBuffer
//============================================================================

void W3DDisplay::drawVideoBuffer( VideoBuffer *buffer, Int startX, Int startY, Int endX, Int endY )
{
	W3DVideoBuffer *vbuffer = (W3DVideoBuffer*) buffer;

	flat::quad( { vbuffer->texture() }, RectClass( startX, startY, endX, endY ), vbuffer->Rect( 0, 0, 1, 1 ), 0xFFFFFFFF );
}

// W3DDisplay::setClipRegion ============================================
/** Set the clipping region for images.
  @todo: Make this work for all primitives, not just drawImage. */
//=============================================================================
void W3DDisplay::setClipRegion( IRegion2D *region )
{
		// assign new region
		m_clipRegion = *region;
		m_isClippedEnabled = TRUE;

}

//=============================================================================
/* we don't really need to override this call, since we will soon be called to
	update every shroud cell explicitly...
*/
void W3DDisplay::clearShroud()
{
	// nothing
}

//=============================================================================
void W3DDisplay::setBorderShroudLevel(UnsignedByte level)
{
	TheHostApp.borderFog = level;
}

//=============================================================================
void W3DDisplay::setShroudLevel( Int x, Int y, CellShroudStatus setting )
{
}


/** Start/Stop capturing an AVI movie*/
void W3DDisplay::toggleMovieCapture()
{
}

void W3DDisplay::takeScreenShot(ScreenshotFormat format, Int jpegQuality)
{
	W3D_TakeCompressedScreenshot(format, jpegQuality);
}


#if defined(RTS_DEBUG)

static FILE *AssetDumpFile=nullptr;

void dumpMeshAssets(MeshClass *mesh)
{
	if (mesh)
	{
		TextureClass *texture;
		//MaterialInfoClass	*material = mesh->Get_Material_Info();
		MeshModelClass *model=mesh->Get_Model();
		for (int stage=0;stage<MeshMatDescClass::MAX_TEX_STAGES;++stage)
		{
			for (int pass=0;pass<model->Get_Pass_Count();++pass)
			{
				if (model->Has_Texture_Array(pass,stage))
				{
					for (int i=0;i<model->Get_Polygon_Count();++i)
					{
						if ((texture=model->Peek_Texture(i,pass,stage)) != nullptr)
						{
							fprintf(AssetDumpFile,"\t%s\n",texture->Get_Texture_Name().str());
						}
					}
				}
				else
				{
					if ((texture=model->Peek_Single_Texture(pass,stage)) != nullptr)
					{
						fprintf(AssetDumpFile,"\t%s\n",texture->Get_Texture_Name().str());
					}
				}
			}
		}
	}
}

void dumpHLODAssets(HLodClass *hlod)
{
	if (hlod)
	{
		//model composed of multiple meshes.
		for (Int i=0; i<hlod->Get_Num_Sub_Objects(); i++)
		{
			RenderObjClass *subObj=hlod->Get_Sub_Object(i);
			if (subObj->Class_ID() == RenderObjClass::CLASSID_HLOD)
				dumpHLODAssets((HLodClass *)subObj);
			else
			if (subObj->Class_ID() == RenderObjClass::CLASSID_MESH)
				dumpMeshAssets((MeshClass *)subObj);
		}
	}
}

//-------------------------------------------------------------------------------------------------
/**  dump all used models/textures to a file.*/
//-------------------------------------------------------------------------------------------------
void W3DDisplay::dumpModelAssets(const char *path)
{
	if (m_3DScene)
	{
		AssetDumpFile=fopen(path,"w");
		if (AssetDumpFile)
		{
			fprintf(AssetDumpFile,"Models and Textures used on %s:\n\n",TheGlobalData->m_mapName.str());
			SceneIterator *sceneIter = m_3DScene->Create_Iterator();
			sceneIter->First();
			while(!sceneIter->Is_Done())
			{
				RenderObjClass * robj = sceneIter->Current_Item();
				if (robj->Class_ID() == RenderObjClass::CLASSID_HLOD)
				{	fprintf(AssetDumpFile,"%s.W3D:\n",robj->Get_Name());
					dumpHLODAssets((HLodClass *)robj);
				}
				else
				if (robj->Class_ID() == RenderObjClass::CLASSID_MESH)
				{	fprintf(AssetDumpFile,"%s.W3D:\n",robj->Get_Name());
					dumpMeshAssets((MeshClass *)robj);
				}
				sceneIter->Next();
			}
			m_3DScene->Destroy_Iterator(sceneIter);
			fclose(AssetDumpFile);
		}
	}
}
#endif	//only include above code in debug and internal
//-------------------------------------------------------------------------------------------------
/** Preload using the W3D asset manager the model referenced by the string parameter */
//-------------------------------------------------------------------------------------------------
void W3DDisplay::preloadModelAssets( AsciiString model )
{

	if( m_assetManager )
	{
		AsciiString nameWithExtension;

		nameWithExtension.format( "%s.w3d", model.str() );
		m_assetManager->Load_3D_Assets( nameWithExtension.str() );

	}

}

//-------------------------------------------------------------------------------------------------
/** Preload using the W3D asset manager the texture referenced by the string parameter */
//-------------------------------------------------------------------------------------------------
void W3DDisplay::preloadTextureAssets( AsciiString texture )
{

	if( m_assetManager )
	{
		TextureClass *theTexture = m_assetManager->Get_Texture( texture.str() );
		theTexture->Release_Ref();//release reference
	}

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DDisplay::doSmartAssetPurgeAndPreload(const char* usageFileName)
{
	if (!m_assetManager || !usageFileName || !*usageFileName)
		return;

	std::set<std::string> names;

	// use TheFileSystem here so we can bigify these files
	File* f = TheFileSystem->openFile(usageFileName, File::READ | File::TEXT);
	if (f)
	{
		for (;;)
		{
			AsciiString tmp;
			if (f->scanString(tmp) == FALSE)
				break;

			// allow for comments in the file. Note that this doesn't allow for comments
			// with spaces! doh. oh well. better than nothing.
			if (tmp.str()[0] == ';')
				continue;

			names.insert(tmp.str());
		}
		f->close();
	}

	// just free everything if there's no exclusion list file (send in an empty list)
	m_assetManager->Free_Assets_With_Exclusion_List(names);
}


