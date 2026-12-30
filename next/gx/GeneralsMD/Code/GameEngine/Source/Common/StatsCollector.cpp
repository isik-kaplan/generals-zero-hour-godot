// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreRTS.h"
#include "Common/StatsCollector.h"
#include <ctime>
#include "Common/FileSystem.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameNetwork/LANAPICallbacks.h"

StatsCollector *TheStatsCollector = nullptr;

static tm now() { const time_t t = time(nullptr); return *localtime(&t); }

template<class... A> static void write(const AsciiString &path, const char *mode, const char *format, A... a)
{
	if (FILE *f = fopen(path.str(), mode)) { fprintf(f, format, a...); fclose(f); }
}

void StatsCollector::reset()
{
	TheFileSystem->createDirectory("Stats\\");
	char date[256];
	const tm t = now();
	strftime(date, sizeof date, "_%b%d_%I%M%p", &t);
	AsciiString map = getFileName(TheGlobalData->m_mapName.str());
	map.truncateBy(4); // .map
	m_path.format("Stats\\%s%s.txt", map.str(), date);
	write(m_path, "w", "---------------------------------------------------\nDate:\t%sMap:\t%s\nSide:\t%s\n---------------------------------------------------\n\nTime*\tBC\tMC\tAC\tSMC\tST*\tOC\t$$$\t#PU\t#AIU\n",
		asctime(&t), TheGlobalData->m_mapName.str(), ThePlayerList->getLocalPlayer()->getSide().str());
	writeLine(0);
	m_lastUpdate = TheGameLogic->getFrame();
}

void StatsCollector::collectMsgStats(const GameMessage *msg)
{
	if (ThePlayerList->getLocalPlayer()->getPlayerIndex() != msg->getPlayerIndex()) return;
	const GameMessage::Type type = msg->getType();
	if (type == GameMessage::MSG_QUEUE_UNIT_CREATE || type == GameMessage::MSG_DOZER_CONSTRUCT || type == GameMessage::MSG_DOZER_CONSTRUCT_LINE) ++m_now.builds;
}

void StatsCollector::update()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (m_lastUpdate + TheGlobalData->m_playStats * LOGICFRAMES_PER_SECOND > frame) return;
	if (m_isScrolling) { m_now.scrollTime += frame - m_scrollBegin; m_scrollBegin = frame; }
	writeLine(TheGlobalData->m_playStats);
	m_lastUpdate = frame;
}

/// One line for the time since the last, then counts from zero again.
void StatsCollector::writeLine(Int seconds)
{
	Int own = 0, others = 0;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if ((obj->isKindOf(KINDOF_INFANTRY) || obj->isKindOf(KINDOF_VEHICLE)) && !obj->isNeutralControlled() && obj->getControllingPlayer()->getSide() != "Civilian")
			++(obj->getControllingPlayer()->isLocalPlayer() ? own : others);
	m_timeCount += seconds;
	write(m_path, "a", "%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\n", m_timeCount, m_now.builds, m_now.moves, m_now.attacks, m_now.scrolls, (Int)(m_now.scrollTime / LOGICFRAMES_PER_SECOND), 0,
		ThePlayerList->getLocalPlayer()->getMoney()->countMoney(), own, others);
	m_now = {};
}

void StatsCollector::writeFileEnd()
{
	writeLine((TheGameLogic->getFrame() - m_lastUpdate) / LOGICFRAMES_PER_SECOND);
	const tm t = now();
	write(m_path, "a", "---------------------------------------------------\nEnd Time:\t%s\n"
		"=KEY===============================================\nTime* = The Time Interval\nBC = Build Commands\nMC = Move Commands\nAC = Attack Commands\nSMC = Scroll Map Commands\n"
		"ST* = Scroll Time in Seconds\nOC = Other Commands (N/A)\n$$$ = Local Player's Cash Amount\n#PU = # of Player's Units\n#AIU = # of AI's Units\n"
		"===================================================\n* Times are in Game Seconds which are based off of frames. Current fps is set to %d\n", asctime(&t), (Int)LOGICFRAMES_PER_SECOND);
}

void StatsCollector::startScrollTime()
{
	m_isScrolling = TRUE;
	m_scrollBegin = TheGameLogic->getFrame();
	++m_now.scrolls;
}

void StatsCollector::endScrollTime()
{
	if (m_isScrolling) m_now.scrollTime += TheGameLogic->getFrame() - m_scrollBegin;
	m_isScrolling = FALSE;
}
