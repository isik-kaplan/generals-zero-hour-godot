// SPDX-License-Identifier: GPL-3.0-or-later
// Part of zhe_lab.cpp: more verbs for the scenes of test-scenes.py. ZHE_LAB with match_test -battle plays them step by step without a clock.
//   an id may also be @KINDOF_NAME (the nearest such thing that belongs to the map) or @t:Template
//   <id,id,..|-> say MSG_NAME [o:id] [l:x,y] [i:5] [r:1.5] [b:1] [w:c] [u:Upgrade] [t:Template] [p:SpecialPower] [s:Science]    the order a player gives with these selected
//   <id> do <what> [id | x y]      evacuate evacnow evacat evacexit exit exitnow rappel drop face faceat hunt wander panic busy tunnel retaliate squad moveto resume away railed tighten prone
//   <id> path <how> <name|*>       follows a waypoint path of the map: single team exact teamexact attack teamattack wander panic
//   <id> area guard|attack <name|*>
//   <id> ready <power>  owner me|foe|none  hurt <KIND> <n>  disable <kind> <seconds>  heal <n>  vet <0-3>  xp <n>  mood <n>  named  held 0|1  drive x y (as the player's force move)
//   <id> press <CommandButton> [x y]                what the button of the control bar does; a target that it needs is the first thing of the scene that fits, or the place
//   <id> bridge                                    this landmark bridge gets its towers and its way, as when a map is loaded
//   - action NAME args..   - is CONDITION args..     a parameter: text, a number, or * for something that fits
//   - actions <from> <to>  - conditions <from> <to>  all of them by number with parameters that fit, except those that end the match or stop the clock
//   - things <from> <n> <me|foe|none> [letters]      puts n kinds of things from the game's list, as a square
//   - each <kill|hurt KIND n|upgrade NAME|owner ..>  does it to all that this scene made
//   - inherit | giveback                             the foe surrenders to me (all he has is mine), and the other way round
#include "GameLogic/AIStateMachine.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/ScriptActions.h"
#include "GameLogic/ScriptConditions.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Scripts.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Team.h"

namespace
{
Object *find(const std::string &id);
Coord3D place(float x, float y);

Object *ofTheMap(const std::string &what)
{
	const bool byName = what.compare(0, 2, "t:") == 0; const std::string name = byName ? what.substr(2) : what;
	const int kind = byName ? -1 : KindOfMaskType::getSingleBitFromName(name.compare(0, 7, "KINDOF_") == 0 ? name.c_str() + 7 : name.c_str());
	Object *best = nullptr; float nearest = 0;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (byName ? name != o->getTemplate()->getName().str() : kind < 0 || !o->isKindOf((KindOfType)kind)) continue;
		const float d = sqr(o->getPosition()->x - s_middle.x) + sqr(o->getPosition()->y - s_middle.y);
		if (!best || d < nearest) { best = o; nearest = d; }
	}
	return best;
}
std::string playerName(Player *p) { return KEYNAME(p->getPlayerNameKey()).str(); }

bool say(Object *first, const Words &w)
{
	Player *who = first && first->getControllingPlayer() ? first->getControllingPlayer() : s_me;
	static std::map<std::string, int> types;
	if (types.empty()) for (int i = 0; i < GameMessage::MSG_COUNT; ++i) types[GameMessage::getCommandTypeAsString((GameMessage::Type)i)] = i;
	if (!types.count(w[2])) { printf("LAB no order %s\n", w[2].c_str()); return false; }
	const auto send = [&](GameMessage *m) { m->friend_setPlayerIndex(who->getPlayerIndex()); TheCommandList->appendMessage(m); };
	if (w[0] != "-")
	{
		GameMessage *m = newInstance(GameMessage)(GameMessage::MSG_CREATE_SELECTED_GROUP_NO_SOUND); m->appendBooleanArgument(TRUE);
		std::istringstream ids(w[0]); for (std::string id; std::getline(ids, id, ',');) if (Object *o = find(id)) m->appendObjectIDArgument(o->getID());
		send(m);
	}
	GameMessage *m = newInstance(GameMessage)((GameMessage::Type)types[w[2]]);
	for (size_t i = 3; i < w.size(); ++i)
	{
		const std::string v = w[i].substr(2);
		switch (w[i][0])
		{
			case 'o': { Object *o = v == "none" ? nullptr : find(v); if (!o && v != "none") return false; m->appendObjectIDArgument(o ? o->getID() : INVALID_ID); break; }
			case 'l': { float x = 0, y = 0; sscanf(v.c_str(), "%f,%f", &x, &y); m->appendLocationArgument(place(x, y)); break; }
			case 'i': m->appendIntegerArgument(atoi(v.c_str())); break;
			case 'r': m->appendRealArgument((float)atof(v.c_str())); break;
			case 'b': m->appendBooleanArgument(v == "1"); break;
			case 'w': m->appendWideCharArgument((WideChar)v[0]); break;
			case 'u': { const UpgradeTemplate *u = TheUpgradeCenter->findUpgrade(v.c_str()); if (!u) return false; m->appendIntegerArgument((Int)u->getUpgradeNameKey()); break; }
			case 't': { const ThingTemplate *t = TheThingFactory->findTemplate(v.c_str(), FALSE); if (!t) return false; m->appendIntegerArgument(t->getTemplateID()); break; }
			case 'p': { const SpecialPowerTemplate *t = TheSpecialPowerStore->findSpecialPowerTemplate(v.c_str()); if (!t) return false; m->appendIntegerArgument(t->getID()); break; }
			case 's': m->appendIntegerArgument(TheScienceStore->getScienceFromInternalName(v.c_str())); break;
			default: return false;
		}
	}
	send(m); return true;
}

bool press(Object *o, const Words &w)
{
	const CommandButton *b = TheControlBar->findCommandButton(w[2].c_str()); if (!b || !o) { printf("LAB no button %s\n", w[2].c_str()); return false; }
	const std::string x = w.size() > 4 ? w[3] : "150", y = w.size() > 4 ? w[4] : "0", at = "l:" + x + "," + y;
	const unsigned options = b->getOptions(); std::string target;
	if (options & COMMAND_OPTION_NEED_OBJECT_TARGET || b->getCommandType() == GUICOMMANDMODE_HIJACK_VEHICLE || b->getCommandType() == GUICOMMANDMODE_CONVERT_TO_CARBOMB || b->getCommandType() == GUICOMMANDMODE_SABOTAGE_BUILDING)
		for (const auto &i : s_ids) if (Object *t = TheGameLogic->findObjectByID(i.second); t && t != o && !t->isEffectivelyDead() && b->isValidObjectTarget(o, t)) { target = i.first; break; }
	const auto number = [](int i) { return "i:" + std::to_string(i); };
	const auto give = [&](std::initializer_list<std::string> l) { Words all = {w[0], "say"}; all.insert(all.end(), l); return say(o, all); };
	const std::string self = "o:" + w[0], power = b->getSpecialPowerTemplate() ? std::string("p:") + b->getSpecialPowerTemplate()->getName().str() : "", thing = b->getThingTemplate() ? std::string("t:") + b->getThingTemplate()->getName().str() : "";
	const std::string upgrade = b->getUpgradeTemplate() ? std::string("u:") + b->getUpgradeTemplate()->getUpgradeName().str() : "";
	static int made = 1;
	switch (b->getCommandType())
	{
		case GUI_COMMAND_DOZER_CONSTRUCT: return give({"MSG_DOZER_CONSTRUCT", thing, at, "r:0"});
		case GUI_COMMAND_DOZER_CONSTRUCT_CANCEL: return give({"MSG_DOZER_CANCEL_CONSTRUCT"});
		case GUI_COMMAND_UNIT_BUILD: return give({"MSG_QUEUE_UNIT_CREATE", thing, number(made++)});
		case GUI_COMMAND_PLAYER_UPGRADE: case GUI_COMMAND_OBJECT_UPGRADE: if (b->getUpgradeTemplate() && b->getUpgradeTemplate()->getUpgradeType() == UPGRADE_TYPE_PLAYER) s_upgrades.push_back(b->getUpgradeTemplate()); return give({"MSG_QUEUE_UPGRADE", self, upgrade});
		case GUI_COMMAND_ATTACK_MOVE: return give({"MSG_DO_ATTACKMOVETO", at});
		case GUI_COMMAND_GUARD: return give({"MSG_DO_GUARD_POSITION", at, "i:0"});
		case GUI_COMMAND_GUARD_WITHOUT_PURSUIT: return give({"MSG_DO_GUARD_POSITION", at, "i:1"});
		case GUI_COMMAND_GUARD_FLYING_UNITS_ONLY: return give({"MSG_DO_GUARD_POSITION", at, "i:2"});
		case GUI_COMMAND_STOP: return give({"MSG_DO_STOP"});
		case GUI_COMMAND_EVACUATE: return give({"MSG_EVACUATE"});
		case GUI_COMMAND_EXECUTE_RAILED_TRANSPORT: return give({"MSG_EXECUTE_RAILED_TRANSPORT"});
		case GUI_COMMAND_SET_RALLY_POINT: return give({"MSG_SET_RALLY_POINT", self, at});
		case GUI_COMMAND_SELL: return give({"MSG_SELL"});
		case GUI_COMMAND_HACK_INTERNET: return give({"MSG_INTERNET_HACK"});
		case GUI_COMMAND_TOGGLE_OVERCHARGE: return give({"MSG_TOGGLE_OVERCHARGE"});
		case GUI_COMMAND_SWITCH_WEAPON: return give({"MSG_SWITCH_WEAPONS", number(b->getWeaponSlot())});
		case GUI_COMMAND_PURCHASE_SCIENCE: return give({"MSG_PURCHASE_SCIENCE"});
		case GUI_COMMAND_COMBATDROP: return target.empty() ? give({"MSG_COMBATDROP_AT_LOCATION", at}) : give({"MSG_COMBATDROP_AT_OBJECT", "o:" + target});
		case GUICOMMANDMODE_HIJACK_VEHICLE: case GUICOMMANDMODE_CONVERT_TO_CARBOMB: case GUICOMMANDMODE_SABOTAGE_BUILDING: return !target.empty() && give({"MSG_ENTER", "o:none", "o:" + target});
		case GUI_COMMAND_FIRE_WEAPON:
			if (options & COMMAND_OPTION_NEED_OBJECT_TARGET && !target.empty()) return give({"MSG_DO_WEAPON_AT_OBJECT", number(b->getWeaponSlot()), "o:" + target, number(b->getMaxShotsToFire())});
			if (options & NEED_TARGET_POS) return give({"MSG_DO_WEAPON_AT_LOCATION", number(b->getWeaponSlot()), at, number(b->getMaxShotsToFire())});
			return give({"MSG_DO_WEAPON", number(b->getWeaponSlot()), number(b->getMaxShotsToFire())});
		case GUI_COMMAND_SPECIAL_POWER: case GUI_COMMAND_SPECIAL_POWER_FROM_SHORTCUT: case GUI_COMMAND_SPECIAL_POWER_CONSTRUCT: case GUI_COMMAND_SPECIAL_POWER_CONSTRUCT_FROM_SHORTCUT:
		{
			SpecialPowerModuleInterface *m = b->getSpecialPowerTemplate() ? o->getSpecialPowerModule(b->getSpecialPowerTemplate()) : nullptr; if (!m) return false;
			m->setReadyFrame(TheGameLogic->getFrame());
			if (!target.empty()) return give({"MSG_DO_SPECIAL_POWER_AT_OBJECT", power, "o:" + target, number(options), self});
			if (options & NEED_TARGET_POS || b->getCommandType() == GUI_COMMAND_SPECIAL_POWER_CONSTRUCT || b->getCommandType() == GUI_COMMAND_SPECIAL_POWER_CONSTRUCT_FROM_SHORTCUT) return give({"MSG_DO_SPECIAL_POWER_AT_LOCATION", power, at, "r:0", "o:none", number(options), self});
			return !(options & COMMAND_OPTION_NEED_OBJECT_TARGET) && give({"MSG_DO_SPECIAL_POWER", power, number(options), self});
		}
		default: return true; // choosing and looking, nothing that the game does
	}
}

Waypoint *pathStart(const std::string &name)
{
	std::map<Waypoint *, bool> led; Waypoint *found = nullptr;
	for (Waypoint *p = TheTerrainLogic->getFirstWaypoint(); p; p = p->getNext()) for (Int i = 0; i < p->getNumLinks(); ++i) led[p->getLink(i)] = true;
	for (Waypoint *p = TheTerrainLogic->getFirstWaypoint(); p; p = p->getNext())
		if (p->getNumLinks() && !led.count(p) && (name == "*" || name == p->getPathLabel1().str()) && (!found || p->getID() < found->getID())) found = p;
	return found;
}
PolygonTrigger *area(const std::string &name, bool water = false)
{
	for (PolygonTrigger *p = PolygonTrigger::getFirstPolygonTrigger(); p; p = p->getNext()) if (!p->isWaterArea() == !water && (name == "*" || name == p->getTriggerName().str())) return p;
	return nullptr;
}

bool s_water = false; // the action is about a lake
// A parameter of a script: text as it is, or something that fits.
void fill(Parameter *p, const std::string &given, int number)
{
	static const char *const units[] = {"a", "b", "c"};
	const bool any = given == "*"; std::string text = given; int whole = atoi(given.c_str()); float real = (float)atof(given.c_str());
	const auto first = [&](const char *s) { if (any) text = s; };
	if (text == "$me") text = playerName(s_me); else if (text == "$foe") text = playerName(s_foe);
	else if (text == "$myteam") text = s_me->getDefaultTeam()->getName().str(); else if (text == "$foeteam") text = s_foe->getDefaultTeam()->getName().str();
	switch (p->getParameterType())
	{
		case Parameter::INT: case Parameter::COLOR: if (any) whole = 3; break;
		case Parameter::REAL: if (any) real = 5; break;
		case Parameter::PERCENT: if (any) real = 50; break;
		case Parameter::ANGLE: if (any) real = 1; break;
		case Parameter::BOOLEAN: if (any) whole = 1; break;
		case Parameter::COMPARISON: if (any) whole = Parameter::GREATER_EQUAL; break;
		case Parameter::RELATION: if (any) whole = Parameter::REL_FRIEND; break;
		case Parameter::AI_MOOD: case Parameter::RADAR_EVENT_TYPE: case Parameter::BOUNDARY: case Parameter::BUILDABLE: case Parameter::SHAKE_INTENSITY: case Parameter::LEFT_OR_RIGHT: case Parameter::COMMANDBUTTON_ABILITY: if (any) whole = 1; break;
		case Parameter::SURFACES_ALLOWED: if (any) whole = 3; break;
		case Parameter::KIND_OF_PARAM: whole = KindOfMaskType::getSingleBitFromName(any ? "VEHICLE" : given.c_str()); break;
		case Parameter::UNIT: if (any) text = units[number % 3]; break;
		case Parameter::BRIDGE: if (Object *o = ofTheMap("BRIDGE")) { if (o->getName().isEmpty()) { o->setName("scene bridge"); TheScriptEngine->addObjectToCache(o); } first(o->getName().str()); } break;
		case Parameter::TEAM: if (any) text = (number ? s_foe : s_me)->getDefaultTeam()->getName().str(); break;
		case Parameter::SIDE: if (any) text = playerName(number ? s_foe : s_me); break;
		case Parameter::WAYPOINT: if (any && TheTerrainLogic->getFirstWaypoint()) text = TheTerrainLogic->getFirstWaypoint()->getName().str(); break;
		case Parameter::WAYPOINT_PATH: case Parameter::SKIRMISH_WAYPOINT_PATH: if (any) if (Waypoint *s = pathStart("*")) text = s->getPathLabel1().str(); break;
		case Parameter::TRIGGER_AREA: if (any) if (PolygonTrigger *a = area("*", s_water)) text = a->getTriggerName().str(); break;
		case Parameter::OBJECT_TYPE: case Parameter::OBJECT_TYPE_LIST: first("ChinaTankBattleMaster"); break;
		case Parameter::COUNTER: first("scene counter"); break;
		case Parameter::FLAG: first("scene flag"); break;
		case Parameter::SCRIPT: case Parameter::SCRIPT_SUBROUTINE: first("scene script"); break;
		case Parameter::TEAM_STATE: first("STATE_IDLE"); break;
		case Parameter::ATTACK_PRIORITY_SET: first("scene set"); break;
		case Parameter::SPECIAL_POWER: first("SuperweaponScudStorm"); break;
		case Parameter::SCIENCE: first("SCIENCE_PaladinTank"); break;
		case Parameter::UPGRADE: first("Upgrade_GLACamouflage"); break;
		case Parameter::COMMAND_BUTTON: case Parameter::COMMANDBUTTON_ALL_ABILITIES: first("Command_AmericaRangerCaptureBuilding"); break;
		case Parameter::FACTION_NAME: first("America"); break;
		case Parameter::REVEALNAME: first("scene look"); break;
		case Parameter::SCIENCE_AVAILABILITY: first("Available"); break;
		case Parameter::OBJECT_PANEL_FLAG: first("Enabled"); break;
		case Parameter::EMOTICON: first("Emoticon_Alarmed"); break;
		case Parameter::COORD3D: { const Coord3D c = place(20, 20); p->friend_setCoord3D(&c); return; }
		default: first("");
	}
	p->friend_setInt(whole); p->friend_setReal(real); p->friend_setString(text.c_str());
}
// What a test cannot use: the end of the match, films, the frozen clock, message boxes.
bool forbidden(const std::string &name)
{
	static const char *const list[] = {"VICTORY", "DEFEAT", "LOCALDEFEAT", "QUICKVICTORY", "DEBUG_MESSAGE_BOX", "DEBUG_CRASH_BOX", "MOVIE_PLAY_FULLSCREEN", "MOVIE_PLAY_RADAR", "FREEZE_TIME", "CAMERA_MOD_FREEZE_TIME", "PLAYER_KILL",
		"INGAME_POPUP_MESSAGE", "SET_FPS_LIMIT", "SET_VISUAL_SPEED_MULTIPLIER", "PLAYER_TRANSFER_OWNERSHIP_PLAYER", "TEAM_DELETE", "TEAM_KILL", "TEAM_DELETE_LIVING", "PLAYER_SELL_EVERYTHING", "MAP_SWITCH_BORDER",
		"TEAM_ALL_USE_COMMANDBUTTON_ON_NAMED"}; // the last: its list of parameters has two, its code reads three and crashes
	for (const char *l : list) if (name == l) return true;
	return false;
}
bool action(int i, const Words *w, bool print)
{
	const ActionTemplate *t = TheScriptEngine->getActionTemplate(i); const std::string name = t->m_internalName.str();
	if (!w && (name.empty() || forbidden(name))) return true;
	s_water = name.compare(0, 6, "WATER_") == 0;
	ScriptAction *a = newInstance(ScriptAction)((ScriptAction::ScriptActionType)i); std::map<int, int> count;
	for (int n = 0; n < a->getNumParameters(); ++n) fill(a->getParameter(n), w && w->size() > 3u + n ? (*w)[3 + n] : "*", count[a->getParameter(n)->getParameterType()]++);
	if (print) { printf("LAB action %d %s\n", i, name.c_str()); fflush(stdout); }
	TheScriptEngine->friend_executeAction(a, s_me->getDefaultTeam()); deleteInstance(a); return true;
}
bool condition(int i, const Words *w)
{
	const ConditionTemplate *t = TheScriptEngine->getConditionTemplate(i); const std::string name = t->m_internalName.str(); if (name.empty()) return true;
	Condition *c = newInstance(Condition)((Condition::ConditionType)i); std::map<int, int> count;
	for (int n = 0; n < c->getNumParameters(); ++n) fill(c->getParameter(n), w && w->size() > 3u + n ? (*w)[3 + n] : "*", count[c->getParameter(n)->getParameterType()]++);
	printf("LAB condition %d %s", i, name.c_str()); fflush(stdout);
	const bool is = TheScriptConditions->evaluateCondition(c); printf(" %d\n", is); deleteInstance(c); return true;
}

std::vector<const ThingTemplate *> allThings()
{
	std::vector<const ThingTemplate *> all;
	for (const ThingTemplate *t = TheThingFactory->firstTemplate(); t; t = t->friend_getNextTemplate()) all.push_back(t);
	std::sort(all.begin(), all.end(), [](const ThingTemplate *a, const ThingTemplate *b) { return strcmp(a->getName().str(), b->getName().str()) < 0; });
	return all;
}
void things(int from, int n, Player *owner, const std::string &with)
{
	static const std::vector<const ThingTemplate *> all = allThings();
	std::vector<const ThingTemplate *> some;
	for (const ThingTemplate *t : all) if (with.empty() || strstr(t->getName().str(), with.c_str())) some.push_back(t);
	const int wide = 8;
	for (int i = from; i < from + n && i < (int)some.size(); ++i)
	{
		const int k = i - from; const Coord3D p = place((k % wide - (wide - 1) / 2.0f) * 90, (k / wide - 1.5f) * 90);
		printf("LAB thing %d %s\n", i, some[i]->getName().str()); fflush(stdout);
		Object *o = TheThingFactory->newObject(some[i], owner->getDefaultTeam()); if (!o) continue;
		if (s_oldest == INVALID_ID) s_oldest = o->getID();
		o->setPosition(&p);
		if (o->isKindOf(KINDOF_STRUCTURE)) for (BehaviorModule **m = o->getBehaviorModules(); *m; ++m) if (CreateModuleInterface *c = (*m)->getCreate()) c->onBuildComplete();
	}
	if (from >= (int)some.size()) printf("LAB there are only %d things\n", (int)some.size());
}
void hurt(Object *o, const char *kind, float amount)
{
	const int type = DamageTypeFlags::getSingleBitFromName(kind); if (type < 0) { printf("LAB no damage %s\n", kind); return; }
	DamageInfo d; d.in.m_amount = amount; d.in.m_damageType = (DamageType)type; d.in.m_deathType = DEATH_NORMAL; d.in.m_sourceID = INVALID_ID; o->attemptDamage(&d);
}
void change(Object *o, const std::string &owner)
{
	Player *p = owner == "me" ? s_me : owner == "foe" ? s_foe : ThePlayerList->getNeutralPlayer();
	if (p != o->getControllingPlayer()) o->defect(p->getDefaultTeam(), 0);
}

// 1 done, 0 refused, -1 not one of these verbs
int more(const Words &w, Object *o)
{
	const std::string &verb = w[1];
	const auto text = [&](size_t i) { return i < w.size() ? w[i].c_str() : ""; };
	const auto value = [&](size_t i) { return (float)atof(text(i)); };
	if (verb == "say") return w.size() > 2 && say(find(w[0].substr(0, w[0].find(','))), w);
	if (verb == "press") return w.size() > 2 && press(o, w);
	if (verb == "action") { for (int i = 0; i < ScriptAction::NUM_ITEMS; ++i) if (w.size() > 2 && w[2] == TheScriptEngine->getActionTemplate(i)->m_internalName.str()) return action(i, &w, false); printf("LAB no action %s\n", text(2)); return 0; }
	if (verb == "is") { for (int i = 0; i < Condition::NUM_ITEMS; ++i) if (w.size() > 2 && w[2] == TheScriptEngine->getConditionTemplate(i)->m_internalName.str()) return condition(i, &w); printf("LAB no condition %s\n", text(2)); return 0; }
	if (verb == "actions") { for (int i = (int)value(2); i <= (int)value(3) && i < ScriptAction::NUM_ITEMS; ++i) action(i, nullptr, true); return 1; }
	if (verb == "conditions") { for (int i = (int)value(2); i <= (int)value(3) && i < Condition::NUM_ITEMS; ++i) condition(i, nullptr); return 1; }
	if (verb == "things") { things((int)value(2), (int)value(3), w.size() > 4 && w[4] == "foe" ? s_foe : w.size() > 4 && w[4] == "me" ? s_me : ThePlayerList->getNeutralPlayer(), text(5)); return 1; }
	if (verb == "inherit") { s_me->transferAssetsFromThat(s_foe); return 1; }
	if (verb == "giveback") { s_foe->transferAssetsFromThat(s_me); return 1; }
	if (verb == "each")
	{
		std::vector<ObjectID> all; for (Object *i = TheGameLogic->getFirstObject(); i; i = i->getNextObject()) if (s_oldest != INVALID_ID && i->getID() >= s_oldest) all.push_back(i->getID());
		const UpgradeTemplate *u = w[2] == "upgrade" ? TheUpgradeCenter->findUpgrade(text(3)) : nullptr;
		for (ObjectID id : all) if (Object *i = TheGameLogic->findObjectByID(id))
		{
			if (w[2] == "kill") i->kill();
			else if (w[2] == "hurt") hurt(i, text(3), value(4));
			else if (w[2] == "owner") change(i, text(3));
			else if (u && i->affectedByUpgrade(u)) i->giveUpgrade(u);
		}
		return 1;
	}
	if (!o) return verb == "do" || verb == "path" || verb == "area" ? 0 : -1;
	if (verb == "ready") { const SpecialPowerTemplate *t = TheSpecialPowerStore->findSpecialPowerTemplate(text(2)); if (!t || !o->getSpecialPowerModule(t)) return 0; o->getSpecialPowerModule(t)->setReadyFrame(TheGameLogic->getFrame()); return 1; }
	if (verb == "owner") { change(o, text(2)); return 1; }
	if (verb == "hurt" && isalpha((unsigned char)text(2)[0])) { hurt(o, text(2), value(3)); return 1; }
	if (verb == "disable") { const int d = DisabledMaskType::getSingleBitFromName(text(2)); if (d < 0) return 0; o->setDisabledUntil((DisabledType)d, TheGameLogic->getFrame() + (int)(value(3) * getSimulationRate())); return 1; }
	if (verb == "heal") { o->attemptHealing(value(2), nullptr); return 1; }
	if (verb == "vet") { if (!o->getExperienceTracker()) return 0; o->getExperienceTracker()->setVeterancyLevel((VeterancyLevel)(int)value(2)); return 1; }
	if (verb == "xp") { if (!o->getExperienceTracker()) return 0; o->getExperienceTracker()->addExperiencePoints((int)value(2)); return 1; }
	if (verb == "bridge") { TheTerrainLogic->addLandmarkBridgeToLogic(o); return 1; }
	if (verb == "named") { o->setName(w[0].c_str()); TheScriptEngine->addObjectToCache(o); return 1; }
	AIUpdateInterface *ai = o->getAIUpdateInterface();
	if (verb == "mood") { if (!ai) return 0; ai->setAttitude((AttitudeType)(int)value(2)); return 1; }
	if (verb == "path")
	{
		Waypoint *s = pathStart(w.size() > 3 ? w[3] : "*"); if (!ai || !s) return 0;
		if (w[2] == "single") ai->aiFollowWaypointPath(s, CMD_FROM_SCRIPT); else if (w[2] == "team") ai->aiFollowWaypointPathAsTeam(s, CMD_FROM_SCRIPT);
		else if (w[2] == "exact") ai->aiFollowWaypointPathExact(s, CMD_FROM_SCRIPT); else if (w[2] == "teamexact") ai->aiFollowWaypointPathExactAsTeam(s, CMD_FROM_SCRIPT);
		else if (w[2] == "attack") ai->aiAttackFollowWaypointPath(s, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT); else if (w[2] == "teamattack") ai->aiAttackFollowWaypointPathAsTeam(s, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		else if (w[2] == "wander") ai->aiWander(s, CMD_FROM_SCRIPT); else if (w[2] == "panic") ai->aiPanic(s, CMD_FROM_SCRIPT); else return 0;
		return 1;
	}
	if (verb == "area") { PolygonTrigger *p = area(w.size() > 3 ? w[3] : "*"); if (!ai || !p) return 0; if (w[2] == "guard") ai->aiGuardArea(p, GUARDMODE_NORMAL, CMD_FROM_SCRIPT); else ai->aiAttackArea(p, CMD_FROM_SCRIPT); return 1; }
	if (verb != "do") return -1;
	if (!ai || w.size() < 3) return 0;
	const std::string &what = w[2]; Object *other = w.size() > 3 ? find(w[3]) : nullptr; const Coord3D to = place(value(3), value(4)); const CommandSourceType me = CMD_FROM_PLAYER;
	if (what == "evacuate") ai->aiEvacuate(TRUE, me); else if (what == "evacnow") ai->aiEvacuateInstantly(TRUE, me);
	else if (what == "evacat") ai->aiMoveToAndEvacuate(&to, me); else if (what == "evacexit") ai->aiMoveToAndEvacuateAndExit(&to, me);
	else if (what == "faceat") ai->aiFacePosition(&to, me); else if (what == "hunt") ai->aiHunt(me); else if (what == "wander") ai->aiWanderInPlace(me);
	else if (what == "busy") ai->aiBusy(me); else if (what == "tunnel") ai->aiGuardTunnelNetwork(GUARDMODE_NORMAL, me); else if (what == "railed") ai->aiExecuteRailedTransport(me);
	else if (what == "tighten") ai->aiTightenToPosition(&to, me); else if (what == "dropat") ai->aiCombatDrop(nullptr, to, me);
	else if (!other) return 0;
	else if (what == "exit") ai->aiExit(other, me); else if (what == "exitnow") ai->aiExitInstantly(other, me); else if (what == "rappel") ai->aiRappelInto(other, *other->getPosition(), me);
	else if (what == "drop") ai->aiCombatDrop(other, *other->getPosition(), me); else if (what == "face") ai->aiFaceObject(other, me);
	else if (what == "retaliate") ai->aiGuardRetaliate(other, o->getPosition(), NO_MAX_SHOTS_LIMIT, me); else if (what == "squad") ai->aiAttackTeam(other->getTeam(), NO_MAX_SHOTS_LIMIT, me);
	else if (what == "moveto") ai->aiMoveToObject(other, me); else if (what == "resume") ai->aiResumeConstruction(other, me); else if (what == "away") ai->aiMoveAwayFromUnit(other, me);
	else return 0;
	return 1;
}
}
