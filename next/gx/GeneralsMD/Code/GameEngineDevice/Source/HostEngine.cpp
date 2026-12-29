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

// The engine without a window of its own: Godot or a test program owns the window, the input and the main loop's thread.
// It replaces SDL3GameEngine of GeneralsX, from which the list of parts comes.

#include "Lib/BaseType.h"

#include "AudioDriver/AudioDriver.h"
#include "Common/BIGFileSystem.h"
#include "Common/GameEngine.h"
#include "Common/HostApp.h"
#include "GameClient/ParticleSys.h"
#include "StdDevice/Common/StdLocalFileSystem.h"
#include "W3DDevice/Common/W3DFunctionLexicon.h"
#include "W3DDevice/Common/W3DModuleFactory.h"
#include "W3DDevice/Common/W3DRadar.h"
#include "W3DDevice/Common/W3DThingFactory.h"
#include "W3DDevice/GameClient/W3DGameClient.h"
#include "W3DDevice/GameLogic/W3DGameLogic.h"
#include "files/files.h"

#ifdef __APPLE__
extern "C" void *objc_autoreleasePoolPush();
extern "C" void objc_autoreleasePoolPop(void *pool);
#endif

class HostEngine : public GameEngine
{
public:
	HostEngine() { m_isActive = TRUE; } // Godot tells the mouse and the keyboard when the window loses the focus

	virtual void update() override
	{
#ifdef __APPLE__
		void *pool = objc_autoreleasePoolPush(); // the engine's thread has none, and the sound system leaves objects behind
		GameEngine::update();
		objc_autoreleasePoolPop(pool);
#else
		GameEngine::update();
#endif
	}

protected:
	virtual LocalFileSystem *createLocalFileSystem() override
	{
		if (files::mode != files::OURS) TheOldLocalFileSystem = NEW StdLocalFileSystem;
		return files::mode == files::OLD ? TheOldLocalFileSystem : NEW files::Disk;
	}
	virtual ArchiveFileSystem *createArchiveFileSystem() override
	{
		if (files::mode != files::OURS) TheOldArchiveFileSystem = NEW BIGFileSystem;
		return files::mode == files::OLD ? TheOldArchiveFileSystem : NEW files::Archives;
	}
	virtual GameLogic *createGameLogic() override { return NEW W3DGameLogic; }
	virtual GameClient *createGameClient() override { return NEW W3DGameClient; }
	virtual ModuleFactory *createModuleFactory() override { return NEW W3DModuleFactory; }
	virtual ThingFactory *createThingFactory() override { return NEW W3DThingFactory; }
	virtual FunctionLexicon *createFunctionLexicon() override { return NEW W3DFunctionLexicon; }
	virtual Radar *createRadar(Bool dummy) override { return dummy ? static_cast<Radar *>(NEW RadarDummy) : NEW W3DRadar; }
	virtual ParticleSystemManager *createParticleSystemManager(Bool) override
	{
		return TheHostApp.createParticles ? TheHostApp.createParticles() : NEW ParticleSystemManagerDummy; // nothing is drawn
	}
	virtual AudioManager *createAudioManager(Bool dummy) override
	{
		return TheHostApp.createAudio ? TheHostApp.createAudio() : GeneralsX::Audio::createAudioManager(dummy && TheHostApp.sound == HostApp::NO_SOUND);
	}
};

GameEngine *CreateGameEngine() { return NEW HostEngine; }
