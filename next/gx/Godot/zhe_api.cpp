// SPDX-License-Identifier: GPL-3.0-or-later
#include "PreRTS.h"

#include "Common/AiMatch.h"
#include "Common/CommandLine.h"
#include "Common/CriticalSection.h"
#include "Common/file.h"
#include "Common/FileSystem.h"
#include "Common/FramePacer.h"
#include "Common/HostApp.h"
#include "Common/GameEngine.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/BuildAssistant.h"
#include "Common/Energy.h"
#include "Common/MessageStream.h"
#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "Common/version.h"
#include "Common/GameState.h"
#include <set>
#include "GameClient/Water.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameText.h"
#include "GameClient/Snow.h"
#include "GameClient/GameClient.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/VictoryConditions.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "W3DDevice/GameClient/Scenery.h"
#include "W3DDevice/GameClient/Module/W3DDebrisDraw.h"
#include "W3DDevice/GameClient/Module/W3DModelDraw.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/TileData.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "W3DDevice/GameClient/W3DView.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "GameClient/TerrainVisual.h"
#include "WW3D2/assetmgr.h"
#include "WWLib/ffactory.h"
#include "WWLib/WWFILE.h"
#include "models/figure.h"
#include "models/skeleton.h"
#include "WW3D2/mapper.h"
#include "WW3D2/vertmaterial.h"
#include "WW3D2/mesh.h"
#include "models/mesh_model.h"
#include "WW3D2/texture.h"
#include "WW3D2/ww3d.h"

#include "zhe_api.h"
#include "zhe_stats.h"
#include "zhe_effects.h"
#include "zhe_link.h"
#include "zhe_orders.h"
#include <cmath>
#include <map>
#include <string>
#include <unordered_map>
#ifdef _WIN32
#include <direct.h>
#define chdir _chdir
#define strncasecmp _strnicmp
#else
#include <unistd.h>
#endif

// The normal program defines these next to its main function.
static CriticalSection critSec1, critSec2, critSec3, critSec4;
HWND ApplicationHWnd = nullptr;
#ifdef _WIN32
HINSTANCE ApplicationHInstance = nullptr;
int APIENTRY WinMain(HINSTANCE, HINSTANCE, LPSTR, int) { return 1; } // only named by the crash report code
const Char *g_csfFile = "data\\%s\\Generals.csf";
const Char *g_strFile = "data\\Generals.str";
#else
int __argc = 0;
char **__argv = nullptr;
const Char *g_csfFile = "data/%s/generals.csf";
const Char *g_strFile = "data/Generals.str";
#endif

namespace
{
std::vector<std::string> s_args;
std::vector<char *> s_argv;
std::vector<MeshModelClass *> s_meshes; // holds a reference, so an address is never reused
std::unordered_map<MeshModelClass *, int> s_meshIds;
std::map<std::string, RenderObjClass *> s_staticModels;
std::unique_ptr<ZheLink> s_link;
uint32_t s_turn = 0, s_crcTurn = 0, s_crc = 0;
int s_nextProduction = 1;
uint32_t s_received = 0, s_refused = 0;

void convert(const Matrix3D &m, float *o)
{
	// Rows and columns change from (x, y, z) to (x, z, -y).
	const float a[3][4] = {{m[0][0], m[0][1], m[0][2], m[0][3]}, {m[2][0], m[2][1], m[2][2], m[2][3]}, {-m[1][0], -m[1][1], -m[1][2], -m[1][3]}};
	for (int r = 0; r < 3; ++r) { o[r * 4] = a[r][0]; o[r * 4 + 1] = a[r][2]; o[r * 4 + 2] = -a[r][1]; o[r * 4 + 3] = a[r][3]; }
}

int mappingOf(TextureMapperClass *mapper)
{
	switch (mapper ? mapper->Mapper_ID() : TextureMapperClass::MAPPER_ID_UNKNOWN)
	{
		case TextureMapperClass::MAPPER_ID_CLASSIC_ENVIRONMENT: case TextureMapperClass::MAPPER_ID_GRID_CLASSIC_ENVIRONMENT: return ZHE_MAP_NORMAL;
		case TextureMapperClass::MAPPER_ID_ENVIRONMENT: case TextureMapperClass::MAPPER_ID_GRID_ENVIRONMENT: return ZHE_MAP_REFLECTION;
		case TextureMapperClass::MAPPER_ID_WS_CLASSIC_ENVIRONMENT: case TextureMapperClass::MAPPER_ID_GRID_WS_CLASSIC_ENVIRONMENT: return ZHE_MAP_WORLD_NORMAL;
		case TextureMapperClass::MAPPER_ID_WS_ENVIRONMENT: case TextureMapperClass::MAPPER_ID_GRID_WS_ENVIRONMENT: return ZHE_MAP_WORLD_REFLECTION;
		default: return ZHE_MAP_MESH;
	}
}
bool isReflection(VertexMaterialClass *material) { return material && mappingOf(material->Peek_Mapper(0)) != ZHE_MAP_MESH; }

// The first pass can be a reflection that the real texture is blended over.
int mainPass(MeshModelClass *m)
{
	int pass = 0;
	while (pass + 1 < m->Get_Pass_Count() && isReflection(m->Peek_Material(0, pass))) ++pass;
	return pass;
}

// The first texture of a mesh that moves: the treads of tanks, conveyor belts, energy.
TextureMapperClass *movingMapper(MeshModelClass *model, int &pass, int &stage)
{
	for (pass = 0; pass < model->Get_Pass_Count(); ++pass)
		for (stage = 0; stage < 2; ++stage)
		{
			VertexMaterialClass *material = model->Peek_Material(0, pass);
			TextureMapperClass *mapper = material ? material->Peek_Mapper(stage) : nullptr;
			if (!mapper) continue;
			const int id = mapper->Mapper_ID();
			if (id == TextureMapperClass::MAPPER_ID_LINEAR_OFFSET || id == TextureMapperClass::MAPPER_ID_GRID || id == TextureMapperClass::MAPPER_ID_SINE_LINEAR_OFFSET || id == TextureMapperClass::MAPPER_ID_STEP_LINEAR_OFFSET || id == TextureMapperClass::MAPPER_ID_ZIGZAG_LINEAR_OFFSET) return mapper;
		}
	return nullptr;
}

uint32_t textureSlide(MeshModelClass *model, const RenderObjClass *robj)
{
	int pass, stage;
	TextureMapperClass *mapper = movingMapper(model, pass, stage);
	if (!mapper) return 0;
	const RenderObjClass::Material_Override *own = (const RenderObjClass::Material_Override *)const_cast<RenderObjClass *>(robj)->Get_User_Data();
	if (mapper->Mapper_ID() == TextureMapperClass::MAPPER_ID_LINEAR_OFFSET && own && own->Struct_ID == RenderObjClass::USER_DATA_MATERIAL_OVERRIDE) { ((LinearOffsetTextureMapperClass *)mapper)->Set_LastUsedSyncTime(WW3D::Get_Sync_Time()); ((LinearOffsetTextureMapperClass *)mapper)->Set_Current_UV_Offset(own->customUVOffset); }
	Matrix4x4 m;
	mapper->Calculate_Texture_Matrix(m);
	const auto part = [](float v) { return (uint32_t)((v - floorf(v)) * 4096.0f) & 4095; };
	return part(m[0].Z) | part(m[1].Z) << 12;
}

int meshId(MeshModelClass *model)
{
	const auto found = s_meshIds.find(model);
	if (found != s_meshIds.end()) return found->second;
	model->Add_Ref();
	s_meshes.push_back(model);
	return s_meshIds[model] = (int)s_meshes.size() - 1;
}

// Where each part was in the previous scene. A key is the thing it belongs to and its number within that thing.
std::unordered_map<uint64_t, std::pair<int32_t, Vector3>> s_partsNow, s_partsBefore;

int32_t placeBefore(uint64_t key, int32_t now, const Vector3 &at)
{
	s_partsNow[key] = {now, at};
	const auto found = s_partsBefore.find(key);
	// Something that jumped must not slide across the map.
	return found != s_partsBefore.end() && (found->second.second - at).Length2() < 100.0f * 100.0f ? found->second.first : -1;
}

uint32_t s_tint = ZHE_NO_TINT; // of the object that is being collected
bool s_infantry = false;
int s_kind = ZHE_KIND_PLAIN;

void collect(RenderObjClass *robj, uint32_t color, float opacity, uint64_t &key, ZheScene &out)
{
	if (!robj || !robj->Is_Not_Hidden_At_All()) return;
	if (robj->Class_ID() == RenderObjClass::CLASSID_MESH)
	{
		MeshModelClass *model = ((MeshClass *)robj)->Peek_Model();
		if (!model || model->Get_Polygon_Count() == 0) return;
		ZheInstance inst;
		inst.mesh = meshId(model); inst.now = (int32_t)(out.matrices.size() / 12); inst.color = color; inst.opacity = opacity; inst.tint = s_tint; inst.slide = textureSlide(model, robj); inst.infantry = s_infantry; inst.kind = s_kind;
		if (model->Get_Flag(MeshGeometryClass::SKIN))
		{
			robj->Get_Transform(); // brings the container's bones up to date
			RenderObjClass *container = robj->Get_Container();
			const HTreeClass *tree = container ? container->Get_HTree() : nullptr;
			if (!tree) return;
			out.matrices.resize(out.matrices.size() + tree->Num_Pivots() * 12);
			for (int i = 0; i < tree->Num_Pivots(); ++i) convert(tree->Get_Transform(i), &out.matrices[(inst.now + i) * 12]);
		}
		else
		{
			out.matrices.resize(out.matrices.size() + 12);
			convert(robj->Get_Transform(), &out.matrices[inst.now * 12]);
		}
		// The mesh is part of the key, because a damaged model has other bones.
		inst.before = placeBefore((key++ << 20) ^ (uint64_t)inst.mesh, inst.now, robj->Get_Transform().Get_Translation());
		out.instances.push_back(inst);
		return;
	}
	int first = 0;
	if (robj->Class_ID() == RenderObjClass::CLASSID_HLOD)
	{
		HLodClass *hlod = (HLodClass *)robj;
		// Sub objects are listed from the least to the most detailed version, then the attachments.
		for (int lod = 0; lod + 1 < hlod->Get_Lod_Count(); ++lod) first += hlod->Get_Lod_Model_Count(lod);
	}
	for (int i = first; i < robj->Get_Num_Sub_Objects(); ++i)
	{
		RenderObjClass *sub = robj->Get_Sub_Object(i);
		collect(sub, color, opacity, key, out);
		REF_PTR_RELEASE(sub);
	}
}

void collectScenery(ZheScene &out)
{
	const std::vector<Scenery::Piece> &pieces = TheScenery.pieces();
	for (size_t i = 0; i < pieces.size(); ++i)
	{
		const Scenery::Piece &p = pieces[i];
		if (p.state == Scenery::Piece::GONE || !g_view.has(p.location.x, p.location.y, 100)) continue;
		const std::string name = p.model.str();
		auto it = s_staticModels.find(name);
		if (it == s_staticModels.end()) it = s_staticModels.emplace(name, WW3DAssetManager::Get_Instance()->Create_Render_Obj(name.c_str())).first;
		if (!it->second) continue;
		it->second->Set_Transform(TheScenery.transform(i));
		uint64_t key = (1ull << 43) + i * 64; // above any drawable
		collect(it->second, 0, 1.0f, key, out);
	}
}

} // namespace

bool zheStartEngine(const std::string &gameDir, const std::string &baseDir, const std::string &userDir, const std::vector<std::string> &args, std::string &error)
{
	if (TheGameEngine) { error = "the engine is already running"; return false; }
#ifdef _WIN32
	_putenv_s("CNC_GENERALS_ZH_PATH", gameDir.c_str());
	_putenv_s("CNC_GENERALS_PATH", baseDir.c_str());
	_putenv_s("ZHE_USER_DATA", userDir.c_str());
#else
	setenv("CNC_GENERALS_ZH_PATH", gameDir.c_str(), 1);
	setenv("CNC_GENERALS_PATH", baseDir.c_str(), 1);
	setenv("ZHE_USER_DATA", userDir.c_str(), 1);
#endif
	if (chdir(gameDir.c_str()) != 0) { error = "game folder not found: " + gameDir; return false; }
	s_args = {"zhe"};
	s_args.insert(s_args.end(), args.begin(), args.end());
	for (std::string &a : s_args) s_argv.push_back(&a[0]);
	TheHostApp.replayOrderFits = zheReplayOrderFits;
	__argc = (int)s_argv.size();
	s_argv.push_back(nullptr);
	__argv = s_argv.data();
	zheInstallEffects();
	zheInstallReplays();
	try
	{
		TheAsciiStringCriticalSection = &critSec1;
		TheUnicodeStringCriticalSection = &critSec2;
		TheDmaCriticalSection = &critSec3;
		TheMemoryPoolCriticalSection = &critSec4;
		initMemoryManager();
		TheVersion = NEW Version;
		TheVersion->setVersion(1, 4, 0, 0, AsciiString(""), AsciiString(""), AsciiString(""), AsciiString(""));
		CommandLine::parseCommandLineForStartup();
		TheFramePacer = new FramePacer();
		TheGameEngine = CreateGameEngine();
		TheGameEngine->init();
		return true;
	}
	catch (const std::exception &e) { error = e.what(); }
	catch (...) { error = "the engine failed to start"; }
	return false;
}

int zheBattle(const std::string &gameDir, const std::string &baseDir, const std::string &userDir, const std::vector<std::string> &args)
{
	std::string problem;
	if (!zheStartEngine(gameDir, baseDir, userDir, args, problem)) { printf("cannot start: %s\n", problem.c_str()); return 1; }
	return runAiMatch();
}

bool zheStart(const ZheMatch &match, char *error, size_t errorSize)
{
	const auto fail = [&](const std::string &why) { snprintf(error, errorSize, "%s", why.c_str()); return false; };
	TheAiMatchSettings.humans = match.humans;
	TheAiMatchSettings.players = match.computers;
	TheAiMatchSettings.localSlot = match.localSlot;
	TheAiMatchSettings.seed = match.seed;
	std::string problem;
	if (!zheStartEngine(match.gameDir, match.baseDir, match.userDir, {"-headless", "-aiMatch", match.map}, problem)) return fail(problem);
	try
	{
		if (startAiMatch() != 0) return fail("the match did not start, see the console output");
		// The relay sees this machine for the first time here, so the match begins when everybody has loaded.
		s_link = match.relayHost.empty() ? zheLocalLink((uint8_t)match.localSlot) : zheRelayLink(match.relayHost, match.relayPort, match.token, match.simulatedLoss, problem);
		return s_link ? true : fail(problem);
	}
	catch (const std::exception &e) { return fail(e.what()); }
	catch (...) { return fail("the match failed to start"); }
}

int zheTick(uint32_t lastTurn)
{
	if (!s_link || !TheGameLogic || !TheGameLogic->isInGame()) return -1;
	s_link->poll();
	int ran = 0;
	std::vector<ZheOrder> orders;
	for (int due = s_turn < lastTurn ? s_link->turnsToRun() : 0; due > 0 && s_turn < lastTurn; --due)
	{
		if (TheVictoryConditions->getEndFrame() != 0) return -1;
		if (!s_link->nextTurn(orders)) break;
		TheMessageStream->propagateMessages();
		for (const ZheOrder &o : orders)
		{
			const Player *player = ThePlayerList->getPlayerFromSlotIndex(o.slot);
			GameMessage *msg = player ? zheDecode(o.data, player->getPlayerIndex()) : nullptr;
			if (msg) TheCommandList->appendMessage(msg); else ++s_refused;
			++s_received;
		}
		TheGameLogic->UPDATE();
		zheStepEffects();
		++s_turn; ++ran;
		if (s_turn % 30 == 0) { s_crcTurn = s_turn; s_crc = TheGameLogic->getCRC(CRC_RECALC); s_link->reportChecksum(s_crcTurn, s_crc); }
	}
	s_link->send();
	return ran;
}

void zheOrderCounts(uint32_t &received, uint32_t &refused) { received = s_received; refused = s_refused; }
uint32_t zheTurn() { return s_turn; }
uint32_t zheWaited() { return s_link ? s_link->waited() : 0; }
uint32_t zheLastChecksumTurn() { return s_crcTurn; }
uint32_t zheLastChecksum() { return s_crc; }

static bool order(GameMessage::Type type, const std::vector<ZheArg> &args) { return s_link && s_link->submit(zheEncode(type, args)); }
static ZheArg ground(float x, float z) { return ZheArg::location(x, -z, TheTerrainLogic->getGroundHeight(x, -z)); }
static Object *findObject(uint32_t id) { return TheGameLogic ? TheGameLogic->findObjectByID((ObjectID)id) : nullptr; }

void zheObjects(std::vector<ZheObject> &out)
{
	out.clear();
	if (!TheGameLogic || !TheGameLogic->isInGame()) return;
	const Player *local = ThePlayerList->getLocalPlayer();
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (!o->isKindOf(KINDOF_SELECTABLE) || o->isEffectivelyDead() || o->isContained()) continue;
		const Player *player = o->getControllingPlayer();
		ZheObject e;
		e.id = (uint32_t)o->getID();
		e.slot = player ? ThePlayerList->getSlotIndex(player->getPlayerIndex()) : -1;
		e.own = player == local;
		e.building = o->isKindOf(KINDOF_STRUCTURE);
		e.canMove = o->getAIUpdateInterface() != nullptr && !e.building;
		e.canProduce = o->getProductionUpdateInterface() != nullptr;
		e.canBuild = o->isKindOf(KINDOF_DOZER);
		const Coord3D *p = o->getPosition();
		e.x = p->x; e.y = p->z; e.z = -p->y;
		e.radius = o->getGeometryInfo().getBoundingCircleRadius();
		const BodyModuleInterface *body = o->getBodyModule();
		e.health = body ? body->getHealth() : 0;
		e.maxHealth = body ? body->getMaxHealth() : 0;
		out.push_back(e);
	}
}

void zheButtons(uint32_t id, std::vector<ZheButton> &out)
{
	out.clear();
	Object *o = findObject(id);
	const CommandSet *set = o ? TheControlBar->findCommandSet(o->getCommandSetString()) : nullptr;
	Player *player = o ? o->getControllingPlayer() : nullptr;
	if (!set || !player) return;
	for (int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
	{
		const CommandButton *c = set->getCommandButton(i);
		if (!c) continue;
		ZheButton b;
		b.slot = i; b.kind = ZHE_BUTTON_OTHER; b.thing = 0; b.cost = 0; b.available = false;
		snprintf(b.name, sizeof b.name, "%s", c->getName().str());
		AsciiString label;
		label.translate(TheGameText->fetch(c->getTextLabel()));
		snprintf(b.label, sizeof b.label, "%s", label.str());
		const ThingTemplate *thing = c->getThingTemplate();
		const UpgradeTemplate *upgrade = c->getUpgradeTemplate();
		if (thing && (c->getCommandType() == GUI_COMMAND_UNIT_BUILD || c->getCommandType() == GUI_COMMAND_DOZER_CONSTRUCT))
		{
			b.kind = c->getCommandType() == GUI_COMMAND_UNIT_BUILD ? ZHE_BUTTON_UNIT : ZHE_BUTTON_BUILDING;
			b.thing = thing->getTemplateID();
			b.cost = thing->calcCostToBuild(player);
			b.available = TheBuildAssistant->canMakeUnit(o, thing) == CANMAKE_OK;
		}
		else if (upgrade && (c->getCommandType() == GUI_COMMAND_PLAYER_UPGRADE || c->getCommandType() == GUI_COMMAND_OBJECT_UPGRADE))
		{
			b.kind = ZHE_BUTTON_UPGRADE;
			b.thing = upgrade->getUpgradeNameKey();
			b.cost = upgrade->calcCostToBuild(player);
			b.available = TheUpgradeCenter->canAffordUpgrade(player, upgrade);
		}
		out.push_back(b);
	}
}

bool zhePlayer(ZhePlayer &out)
{
	const Player *p = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!p) return false;
	out.slot = ThePlayerList->getSlotIndex(p->getPlayerIndex());
	out.money = p->getMoney()->countMoney();
	out.powerMade = p->getEnergy()->getProduction();
	out.powerUsed = p->getEnergy()->getConsumption();
	snprintf(out.side, sizeof out.side, "%s", p->getSide().str());
	return true;
}

bool zheSelect(const std::vector<uint32_t> &objects)
{
	if (objects.empty()) return order(GameMessage::MSG_DESTROY_SELECTED_GROUP, {});
	const size_t most = 90; // orders have a size limit, so a large selection is sent in parts
	for (size_t i = 0; i < objects.size(); i += most)
	{
		std::vector<ZheArg> args{ZheArg::boolean(i == 0)};
		for (size_t k = i; k < objects.size() && k < i + most; ++k) args.push_back(ZheArg::object(objects[k]));
		if (!order(GameMessage::MSG_CREATE_SELECTED_GROUP, args)) return false;
	}
	return true;
}
bool zheRawOrder(const std::vector<uint8_t> &bytes) { return s_link && s_link->submit(bytes); }
bool zheMove(float x, float z) { return order(GameMessage::MSG_DO_MOVETO, {ground(x, z)}); }
bool zheAttackMove(float x, float z) { return order(GameMessage::MSG_DO_ATTACKMOVETO, {ground(x, z)}); }
bool zheAttack(uint32_t object) { return order(GameMessage::MSG_DO_ATTACK_OBJECT, {ZheArg::object(object)}); }
bool zheStop() { return order(GameMessage::MSG_DO_STOP, {}); }
bool zheSell() { return order(GameMessage::MSG_SELL, {}); }
bool zheRally(uint32_t building, float x, float z) { return order(GameMessage::MSG_SET_RALLY_POINT, {ZheArg::object(building), ground(x, z)}); }
bool zheProduce(int thing) { return order(GameMessage::MSG_QUEUE_UNIT_CREATE, {ZheArg::integer(thing), ZheArg::integer(s_nextProduction++)}); }
bool zheUpgrade(uint32_t object, int upgrade) { return order(GameMessage::MSG_QUEUE_UPGRADE, {ZheArg::object(object), ZheArg::integer(upgrade)}); }

bool zheCanPlace(uint32_t builder, int thing, float x, float z, float angle)
{
	Object *o = findObject(builder);
	const ThingTemplate *what = TheThingFactory->findByTemplateID((UnsignedShort)thing);
	if (!o || !what) return false;
	Coord3D c; c.x = x; c.y = -z; c.z = TheTerrainLogic->getGroundHeight(c.x, c.y);
	const UnsignedInt checks = BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::CLEAR_PATH | BuildAssistant::NO_OBJECT_OVERLAP | BuildAssistant::SHROUD_REVEALED | BuildAssistant::IGNORE_STEALTHED;
	return TheBuildAssistant->isLocationLegalToBuild(&c, what, angle, checks, o, nullptr) == LBC_OK;
}
bool zheConstruct(int thing, float x, float z, float angle) { return order(GameMessage::MSG_DOZER_CONSTRUCT, {ZheArg::integer(thing), ground(x, z), ZheArg::real(angle)}); }

uint32_t zheFrame() { return TheGameLogic ? TheGameLogic->getFrame() : 0; }
uint32_t zheChecksum() { return TheGameLogic ? TheGameLogic->getCRC(CRC_RECALC) : 0; }

void zheScene(float milliseconds, float x, float z, float radius, ZheScene &out)
{
	out.instances.clear();
	out.matrices.clear();
	if (!TheGameClient) return;
	g_view.x = x; g_view.y = -z; g_view.radius = radius;
	s_partsBefore.swap(s_partsNow);
	s_partsNow.clear();
	WW3D::Update_Logic_Frame_Time(milliseconds);
	WW3D::Sync(true);
	for (Drawable *d = TheGameClient->firstDrawable(), *next; d; d = next)
	{
		next = d->getNextDrawable(); // updating can delete it
		d->updateDrawable(1.0f);
	}
	for (Drawable *d = TheGameClient->firstDrawable(); d; d = d->getNextDrawable())
	{
		if (d->isDrawableEffectivelyHidden()) continue;
		d->draw();
		const Coord3D *at = d->getPosition();
		if (!g_view.has(at->x, at->y, 150)) continue;
		const Object *obj = d->getObject();
		const uint32_t color = obj ? (uint32_t)obj->getIndicatorColor() & 0xFFFFFF : 0;
		uint64_t key = (uint64_t)d->getID() << 10;
		for (DrawModule **dm = d->getDrawModules(); *dm; ++dm)
		{
			if (W3DModelDraw *model = dynamic_cast<W3DModelDraw *>(*dm)) collect(model->getRenderObject(), color, 1.0f, key, out);
			else if (W3DDebrisDraw *debris = dynamic_cast<W3DDebrisDraw *>(*dm)) collect(debris->getRenderObject(), color, 1.0f, key, out);
		}
	}
	collectScenery(out);
}

// The world as the original drawing code would show it: hidden and fogged things are left out, and buildings that the
// player remembers under the fog are in the scene themselves.
void zheWorld(float x, float z, float radius, ZheScene &out)
{
	out.instances.clear();
	out.matrices.clear();
	g_view.x = x; g_view.y = -z; g_view.radius = radius;
	s_partsBefore.swap(s_partsNow);
	s_partsNow.clear();
	if (!W3DDisplay::m_3DScene) return;
	const Int player = rts::getObservedOrLocalPlayer()->getPlayerIndex();
	SceneIterator *it = W3DDisplay::m_3DScene->Create_Iterator();
	// Buildings that can cover units. The flags are from the engine's own check of what the camera sees.
	std::vector<SphereClass> covers;
	for (it->First(); !it->Is_Done(); it->Next())
	{
		const DrawableInfo *info = (const DrawableInfo *)it->Current_Item()->Get_User_Data();
		if (info && info->m_drawable && info->m_flags & DrawableInfo::ERF_POTENTIAL_OCCLUDER) covers.push_back(it->Current_Item()->Get_Bounding_Sphere());
	}
	for (it->First(); !it->Is_Done(); it->Next())
	{
		RenderObjClass *robj = it->Current_Item();
		if (!robj || !robj->Is_Not_Hidden_At_All()) continue;
		const SphereClass &sphere = robj->Get_Bounding_Sphere();
		if (!g_view.has(sphere.Center.X, sphere.Center.Y, sphere.Radius)) continue;
		const DrawableInfo *info = (const DrawableInfo *)robj->Get_User_Data();
		Drawable *d = info ? info->m_drawable : nullptr;
		uint32_t color = 0; float opacity = 1, glow = 0;
		s_kind = ZHE_KIND_PLAIN;
		bool only = false, covered = false; uint32_t coverColor = 0;
		if (d)
		{
			if (d->isDrawableEffectivelyHidden() || d->getFullyObscuredByShroud()) continue;
			opacity = d->getEffectiveOpacity();
			s_infantry = d->isKindOf(KINDOF_INFANTRY);
			glow = d->getSecondMaterialPassOpacity();
			only = glow != 0 && d->getStealthLook() == STEALTHLOOK_VISIBLE_DETECTED;
			if (d->isKindOf(KINDOF_STRUCTURE) && opacity >= 0.99f) s_kind = ZHE_KIND_BUILDING;
			if (Object *obj = d->getObject())
			{
				color = (uint32_t)obj->getIndicatorColor() & 0xFFFFFF;
				// Things that fly back into the fog stay visible for a moment after this.
				if (obj->getShroudedStatus(player) == OBJECTSHROUD_CLEAR) d->setShroudClearFrame(TheGameLogic->getFrame());
			}
			Color shown; // differs from the owner's for things in disguise
			if (d->getShownIndicatorColor(shown)) color = (uint32_t)shown & 0xFFFFFF;
			const Vector3 *a = d->getTintColor(), *b = d->getSelectionColor();
			if (a || b)
			{
				const Vector3 sum = (a ? *a : Vector3(0, 0, 0)) + (b ? *b : Vector3(0, 0, 0));
				const auto part = [](float v) { return (uint32_t)(std::clamp((v + 2) * 63.75f, 0.0f, 255.0f) + 0.5f); };
				s_tint = part(sum.X) << 16 | part(sum.Y) << 8 | part(sum.Z);
			}
		}
		if (d && info->m_flags & DrawableInfo::ERF_POTENTIAL_OCCLUDEE && d->getObject() && d->getObject()->getControllingPlayer())
		{
			for (const SphereClass &c : covers)
			{
				const float x = c.Center.X - sphere.Center.X, y = c.Center.Y - sphere.Center.Y, reach = c.Radius * 2.5f + sphere.Radius;
				if (x * x + y * y < reach * reach) { covered = true; break; }
			}
			const uint32_t own = (uint32_t)d->getObject()->getControllingPlayer()->getPlayerColor();
			const auto part = [&](int shift) { return (uint32_t)std::clamp((own >> shift & 255) * TheGlobalData->m_occludedLuminanceScale, 0.0f, 255.0f) << shift; };
			coverColor = part(16) | part(8) | part(0);
		}
		const uint64_t start = (uint64_t)robj->Get_Serial() << 10;
		uint64_t key = start;
		if (!only) collect(robj, color, opacity, key, out);
		// The same parts once more, so they get places of their own among the matrices.
		if (glow != 0) { s_kind = ZHE_KIND_GLOW; key = start + 256; collect(robj, 0, std::clamp(glow, 0.0f, 1.0f), key, out); }
		if (covered) { s_kind = ZHE_KIND_COVERED; key = start + 512; collect(robj, coverColor, 0.5f, key, out); }
		s_tint = ZHE_NO_TINT; s_infantry = false; s_kind = ZHE_KIND_PLAIN;
	}
	W3DDisplay::m_3DScene->Destroy_Iterator(it);
	collectScenery(out);
}

bool zheMesh(int id, ZheMesh &out)
{
	if (id < 0 || id >= (int)s_meshes.size()) return false;
	MeshModelClass *m = s_meshes[id];
	const int vertices = m->Get_Vertex_Count(), polygons = m->Get_Polygon_Count();
	snprintf(out.name, sizeof out.name, "%s", m->Get_Name());
	out.skinned = m->Get_Flag(MeshGeometryClass::SKIN) != 0;
	out.positions.clear(); out.normals.clear(); out.uvs.clear(); out.bones.clear(); out.surfaces.clear(); out.moreUvs.clear(); out.colors.clear();
	const Vector3 *pos = m->Get_Vertex_Array(), *normal = m->Get_Vertex_Normal_Array();
	const int pass = mainPass(m);
	const Vector2 *uv = m->Get_UV_Array(pass, 0);
	// Up to three different sets of texture coordinates. The first is the one of the main layer.
	std::vector<const Vector2 *> sets{uv};
	const auto setOf = [&](int p, int stage) {
		const Vector2 *a = m->Get_UV_Array(p, stage);
		if (!a) return 0;
		for (size_t i = 0; i < sets.size(); ++i) if (sets[i] == a) return (int)i;
		if (sets.size() == 3) return 0;
		sets.push_back(a);
		return (int)sets.size() - 1;
	};
	int movingPass = -1, movingStage = -1;
	if (!movingMapper(m, movingPass, movingStage)) movingPass = -1;
	const uint16 *bone = out.skinned ? m->Get_Vertex_Bone_Links() : nullptr;
	for (int i = 0; i < vertices; ++i)
	{
		out.positions.insert(out.positions.end(), {pos[i].X, pos[i].Z, -pos[i].Y});
		out.normals.insert(out.normals.end(), {normal[i].X, normal[i].Z, -normal[i].Y});
		if (uv) out.uvs.insert(out.uvs.end(), {uv[i].X, uv[i].Y}); else out.uvs.insert(out.uvs.end(), {0.0f, 0.0f});
		if (bone) out.bones.push_back(bone[i]);
	}
	const char *dot = strchr(out.name, '.');
	const bool houseMesh = strncasecmp(dot ? dot + 1 : out.name, "HOUSECOLOR", 10) == 0;
	std::map<std::string, size_t> groups;
	const TriIndex *tri = m->Get_Polygon_Array();
	for (int i = 0; i < polygons; ++i)
	{
		TextureClass *texture = m->Peek_Texture(i, pass, 0);
		const ShaderClass shader = m->Get_Shader(i, pass);
		int blend = ZHE_OPAQUE;
		if (shader.Get_Dst_Blend_Func() == ShaderClass::DSTBLEND_ONE) blend = ZHE_ADD;
		else if (shader.Get_Dst_Blend_Func() == ShaderClass::DSTBLEND_ONE_MINUS_SRC_COLOR) blend = ZHE_SCREEN;
		else if (shader.Get_Dst_Blend_Func() == ShaderClass::DSTBLEND_SRC_COLOR) blend = ZHE_MULTIPLY;
		else if (shader.Get_Dst_Blend_Func() != ShaderClass::DSTBLEND_ZERO) blend = ZHE_ALPHA;
		else if (shader.Get_Alpha_Test() != ShaderClass::ALPHATEST_DISABLE) blend = ZHE_CUTOUT;
		if (pass > 0) blend = ZHE_OPAQUE;
		static const char *look = getenv("ZHE_SHADER"); // prints how a part is drawn in the original
		if (look && i == 0 && strstr(out.name, look))
			printf("SHADER %s second %s texturing %d color %d alpha %d src %d dst %d\n", out.name, m->Peek_Texture(i, pass, 1) ? m->Peek_Texture(i, pass, 1)->Get_Texture_Name().str() : "-", (int)shader.Get_Texturing(), (int)shader.Get_Post_Detail_Color_Func(), (int)shader.Get_Post_Detail_Alpha_Func(), (int)shader.Get_Src_Blend_Func(), (int)shader.Get_Dst_Blend_Func());
		const bool twoSided = m->Get_Flag(MeshGeometryClass::TWO_SIDED) || shader.Get_Cull_Mode() == ShaderClass::CULL_MODE_DISABLE;
		const char *name = texture ? texture->Get_Texture_Name().str() : "";
		std::string key = std::string(name) + "|" + std::to_string(blend) + (twoSided ? "|2" : "|1");
		for (int p = 0; p < m->Get_Pass_Count(); ++p)
			key += "|" + std::to_string((uintptr_t)m->Peek_Material(tri[i].I, p)) + "," + std::to_string((uintptr_t)m->Peek_Texture(i, p, 0)) + "," + std::to_string((uintptr_t)m->Peek_Texture(i, p, 1)) + "," + std::to_string(m->Get_Shader(i, p).Get_Bits());
		auto it = groups.find(key);
		if (it == groups.end())
		{
			ZheSurface s;
			snprintf(s.texture, sizeof s.texture, "%s", name);
			TextureClass *second = m->Peek_Texture(i, pass, 1);
			const int secondAlpha = shader.Get_Post_Detail_Alpha_Func();
			const bool masked = second && (secondAlpha == ShaderClass::DETAILALPHA_DETAIL || secondAlpha == ShaderClass::DETAILALPHA_SCALE);
			snprintf(s.mask, sizeof s.mask, "%s", masked ? second->Get_Texture_Name().str() : "");
			s.blend = blend; s.twoSided = twoSided;
			s.house = houseMesh ? ZHE_HOUSE_TINT : ZHE_HOUSE_NONE;
			if (strncasecmp(name, "ZHCD", 4) == 0) s.house = ZHE_HOUSE_PALETTE;
			else if (strncasecmp(name, "ZHCA", 4) == 0) s.house = ZHE_HOUSE_ALPHA;
			for (int p = 0; p < m->Get_Pass_Count(); ++p)
			{
				ZhePass one = {};
				const ShaderClass how = m->Get_Shader(i, p);
				one.src = how.Get_Src_Blend_Func(); one.dst = how.Get_Dst_Blend_Func(); one.gradient = how.Get_Primary_Gradient();
				one.detailColor = how.Get_Post_Detail_Color_Func(); one.detailAlpha = how.Get_Post_Detail_Alpha_Func(); one.alphaTest = how.Get_Alpha_Test() != ShaderClass::ALPHATEST_DISABLE;
				VertexMaterialClass *material = m->Peek_Material(tri[i].I, p);
				for (int stage = 0; stage < 2; ++stage)
				{
					ZheStage &t = one.stages[stage];
					TextureClass *layer = how.Get_Texturing() == ShaderClass::TEXTURING_ENABLE ? m->Peek_Texture(i, p, stage) : nullptr;
					snprintf(t.texture, sizeof t.texture, "%s", layer ? layer->Get_Texture_Name().str() : "");
					TextureMapperClass *mapper = material ? material->Peek_Mapper(stage) : nullptr;
					t.mapping = mappingOf(mapper); t.uvs = setOf(p, stage); t.slides = p == movingPass && stage == movingStage;
					t.scale[0] = t.scale[1] = 1;
					if (mapper && t.mapping == ZHE_MAP_MESH) { Matrix4x4 matrix; mapper->Calculate_Texture_Matrix(matrix); t.scale[0] = matrix[0].X; t.scale[1] = matrix[1].Y; }
				}
				if (!one.stages[1].texture[0]) one.detailColor = one.detailAlpha = 0;
				one.opacity = 1; one.lit = false;
				for (int k = 0; k < 3; ++k) { one.ambient[k] = one.diffuse[k] = 1; one.emissive[k] = 0; }
				if (material)
				{
					Vector3 c;
					material->Get_Ambient(&c); one.ambient[0] = c.X; one.ambient[1] = c.Y; one.ambient[2] = c.Z;
					material->Get_Diffuse(&c); one.diffuse[0] = c.X; one.diffuse[1] = c.Y; one.diffuse[2] = c.Z;
					material->Get_Emissive(&c); one.emissive[0] = c.X; one.emissive[1] = c.Y; one.emissive[2] = c.Z;
					one.opacity = material->Get_Opacity(); one.lit = material->Get_Lighting();
					const bool colors = m->Get_Color_Array(0, false) != nullptr;
					one.ambientFromMesh = colors && material->Get_Ambient_Color_Source() == VertexMaterialClass::COLOR1;
					one.diffuseFromMesh = colors && material->Get_Diffuse_Color_Source() == VertexMaterialClass::COLOR1;
				}
				s.passes.push_back(one);
			}
			it = groups.emplace(key, out.surfaces.size()).first;
			out.surfaces.push_back(std::move(s));
		}
		std::vector<int32_t> &indices = out.surfaces[it->second].indices;
		// The two renderers disagree on which side of a triangle is the front.
		indices.insert(indices.end(), {tri[i].I, tri[i].K, tri[i].J});
	}
	for (int i = 0; sets.size() > 1 && i < vertices; ++i)
		for (size_t k = 1; k < 3; ++k) out.moreUvs.insert(out.moreUvs.end(), {k < sets.size() ? sets[k][i].X : 0.0f, k < sets.size() ? sets[k][i].Y : 0.0f});
	if (const unsigned *color = m->Get_Color_Array(0, false))
		for (int i = 0; i < vertices; ++i) for (int shift : {16, 8, 0, 24}) out.colors.push_back((uint8_t)(color[i] >> shift));
	return true;
}

bool zheTerrain(ZheTerrain &out)
{
	WorldHeightMap *map = TheTerrainVisual ? TheTerrainVisual->getLogicHeightMap() : nullptr;
	if (!map) return false;
	out.width = map->getXExtent(); out.height = map->getYExtent(); out.border = map->getBorderSize();
	out.cellSize = MAP_XY_FACTOR;
	out.heights.resize((size_t)out.width * out.height);
	for (int y = 0; y < out.height; ++y)
		for (int x = 0; x < out.width; ++x) out.heights[y * out.width + x] = map->getHeight(x, y) * MAP_HEIGHT_SCALE;
	return true;
}

bool zheTerrainPixels(int cellX, int cellY, int pixels, uint8_t *rgb)
{
	WorldHeightMap *map = TheTerrainVisual ? TheTerrainVisual->getLogicHeightMap() : nullptr;
	const UnsignedByte *data = map ? map->getPointerToTileData(cellX, cellY, pixels) : nullptr;
	if (!data) return false;
	// The tile starts with its bottom row, in blue, green, red, alpha order.
	for (int y = 0; y < pixels; ++y)
		for (int x = 0; x < pixels; ++x)
		{
			const UnsignedByte *p = data + ((pixels - 1 - y) * pixels + x) * 4;
			*rgb++ = p[2]; *rgb++ = p[1]; *rgb++ = p[0];
		}
	return true;
}

namespace
{
// The parts of the map that only its own drawing code could reach.
struct Tiles : WorldHeightMap
{
	static auto place() { return &Tiles::updateTileTexturePositions; }
	static auto textureHeight() { return &Tiles::m_terrainTexHeight; }
	static auto classes() { return &Tiles::m_textureClasses; }
	static auto classCount() { return &Tiles::m_numTextureClasses; }
	static auto sources() { return &Tiles::m_sourceTiles; }
	static auto first() { return &Tiles::m_tileNdxes; }
	static auto second() { return &Tiles::m_blendTileNdxes; }
	static auto third() { return &Tiles::m_extraBlendTileNdxes; }
	static auto blends() { return &Tiles::m_blendedTiles; }
	static auto cliffs() { return &Tiles::m_cliffInfoNdxes; }
};
enum { TILE = 64 }; // pixels of a tile in the original's files, which covers 2 x 2 cells
std::vector<int> s_layerTurn; // for each texture: how many of its tiles are one turn of its layer, in each direction

int classOf(WorldHeightMap *map, int tile)
{
	const TXTextureClass *classes = map->*Tiles::classes();
	for (int i = 0; i < map->*Tiles::classCount(); ++i) if (tile >> 2 >= classes[i].firstTile && tile >> 2 < classes[i].firstTile + classes[i].numTiles) return i;
	return 0;
}
} // namespace

bool zheGroundLayers(ZheGroundLayers &out)
{
	WorldHeightMap *map = TheTerrainVisual ? TheTerrainVisual->getLogicHeightMap() : nullptr;
	if (!map) return false;
	(map->*Tiles::place())(nullptr);
	map->*Tiles::textureHeight() = TEXTURE_WIDTH; // the coordinates are asked for as if the big texture was square
	const TXTextureClass *classes = map->*Tiles::classes();
	const int count = map->*Tiles::classCount();
	// Layers of one kind must be equally large. Two kinds: as large as the largest texture, and the smaller size that saves the most memory.
	int largest = 1, less = 1, least = INT_MAX;
	for (int i = 0; i < count; ++i) largest = std::max(largest, classes[i].width);
	for (int size = 1; size <= largest; ++size)
	{
		int cost = 0;
		for (int i = 0; i < count; ++i) cost += size % std::max(classes[i].width, 1) == 0 ? size * size : largest * largest;
		if (cost < least) { least = cost; less = size; }
	}
	s_layerTurn.assign(count, 1);
	out = ZheGroundLayers();
	for (int i = 0; i < count; ++i)
	{
		// Each texture gets a layer of its own and is repeated in it.
		const int tiles = std::max(classes[i].width, 1), pixels = tiles * TILE;
		const int layerTiles = less % tiles == 0 ? less : largest, size = layerTiles * TILE;
		std::vector<uint8_t> own((size_t)pixels * pixels * 4, 255), layer((size_t)size * size * 4);
		for (int ty = 0; ty < tiles; ++ty) for (int tx = 0; tx < tiles; ++tx)
		{
			TileData *tile = (map->*Tiles::sources())[classes[i].firstTile + tx + ty * tiles];
			const UnsignedByte *data = tile ? tile->getRGBDataForWidth(TILE) : nullptr; // bottom row first, blue green red alpha
			for (int y = 0; data && y < TILE; ++y) for (int x = 0; x < TILE; ++x)
			{
				const UnsignedByte *p = data + (y * TILE + x) * 4;
				uint8_t *o = &own[((size_t)(pixels - 1 - (ty * TILE + y)) * pixels + tx * TILE + x) * 4];
				o[0] = p[2]; o[1] = p[1]; o[2] = p[0];
			}
		}
		const bool even = layerTiles % tiles == 0;
		s_layerTurn[i] = even ? layerTiles : tiles;
		for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x)
		{
			const int sx = even ? x % pixels : x * pixels / size, sy = even ? y % pixels : y * pixels / size;
			memcpy(&layer[((size_t)y * size + x) * 4], &own[((size_t)sy * pixels + sx) * 4], 4);
		}
		out.rgba.push_back(std::move(layer)); out.sizes.push_back(size);
	}
	const size_t cells = (size_t)map->getXExtent() * map->getYExtent();
	for (size_t i = 0; i < cells; ++i)
	{
		const int second = (map->*Tiles::second())[i], third = (map->*Tiles::third())[i];
		if (third) ++out.third; else if (second) ++out.blended; else ++out.plain;
		if ((map->*Tiles::cliffs())[i]) ++out.stretched;
		if ((second && (map->*Tiles::blends())[second].customBlendEdgeClass >= 0) || (third && (map->*Tiles::blends())[third].customBlendEdgeClass >= 0)) ++out.edges;
	}
	return count > 0;
}

bool zheGroundPiece(int cellX, int cellY, int cells, ZheGroundPiece &out)
{
	out = ZheGroundPiece();
	WorldHeightMap *map = TheTerrainVisual ? TheTerrainVisual->getLogicHeightMap() : nullptr;
	if (!map || s_layerTurn.empty()) return false;
	const int width = map->getXExtent(), height = map->getYExtent(), border = map->getBorderSizeInline(), left = map->getDrawOrgX(), low = map->getDrawOrgY();
	const auto high = [&](int x, int y) { return map->getHeight(std::clamp(x, 0, width - 1), std::clamp(y, 0, height - 1)) * MAP_HEIGHT_SCALE; };
	const TXTextureClass *classes = map->*Tiles::classes();
	std::vector<std::vector<int32_t>> made((size_t)(cells + 1) * (cells + 1)); // for each point of the grid
	for (int y = cellY; y < std::min(cellY + cells, height - 1); ++y)
		for (int x = cellX; x < std::min(cellX + cells, width - 1); ++x)
		{
			const int at = y * width + x;
			float u[3][4] = {}, v[3][4] = {}; UnsignedByte alpha[2][4] = {}; Bool flip = FALSE, other = FALSE, cliff = FALSE;
			int layer[3] = {classOf(map, (map->*Tiles::first())[at]), 0, 0};
			map->getUVData(x - left, y - low, u[0], v[0]);
			map->getAlphaUVData(x - left, y - low, u[1], v[1], alpha[0], &flip);
			const int second = (map->*Tiles::second())[at], third = (map->*Tiles::third())[at];
			layer[1] = second ? classOf(map, (map->*Tiles::blends())[second].blendNdx) : layer[0];
			if (third && map->getExtraAlphaUVData(x, y, u[2], v[2], alpha[1], &other, &cliff)) layer[2] = classOf(map, (map->*Tiles::blends())[third].blendNdx);
			// A layer that covers nothing here is the same as the one below it: more corners are then alike.
			for (int k = 0; k < 2; ++k)
				if (!(alpha[k][0] | alpha[k][1] | alpha[k][2] | alpha[k][3])) { layer[k + 1] = layer[0]; std::copy(u[0], u[0] + 4, u[k + 1]); std::copy(v[0], v[0] + 4, v[k + 1]); }
			int32_t corner[4];
			for (int c = 0; c < 4; ++c)
			{
				const size_t had = out.positions.size() / 3;
				const int px = x + (c == 1 || c == 2), py = y + (c >= 2);
				out.positions.insert(out.positions.end(), {(px - border) * MAP_XY_FACTOR, high(px, py), -(py - border) * MAP_XY_FACTOR});
				const Vector3 n(high(px - 1, py) - high(px + 1, py), high(px, py - 1) - high(px, py + 1), 2 * MAP_XY_FACTOR);
				const float length = n.Length();
				out.normals.insert(out.normals.end(), {n.X / length, n.Z / length, -n.Y / length});
				for (int k = 0; k < 3; ++k)
				{
					const TXTextureClass &from = classes[layer[k]];
					// From places in the original's big texture to turns of this one.
					const float whole = (float)TILE_PIXEL_EXTENT * s_layerTurn[layer[k]];
					out.uvs[k].push_back((u[k][c] * TEXTURE_WIDTH - from.positionInTexture.x) / whole);
					out.uvs[k].push_back((v[k][c] * TEXTURE_WIDTH - from.positionInTexture.y) / whole);
				}
				for (int k = 0; k < 3; ++k) out.layers.push_back((uint8_t)layer[k]);
				out.blend.push_back(alpha[0][c]); out.blend.push_back(alpha[1][c]);
				// Neighbours share their corners where everything about them is equal. Only the cells around this point can have made such a corner.
				std::vector<int32_t> &here = made[(size_t)(py - cellY) * (cells + 1) + (px - cellX)];
				corner[c] = (int32_t)had;
				for (int32_t other : here)
				{
					const auto same = [&](const auto &list, int parts) { return std::equal(list.end() - parts, list.end(), list.begin() + (size_t)other * parts); };
					if (!same(out.layers, 3) || !same(out.blend, 2) || !same(out.uvs[0], 2) || !same(out.uvs[1], 2) || !same(out.uvs[2], 2)) continue;
					corner[c] = other; // position and light depend only on the point
					out.positions.resize(had * 3); out.normals.resize(had * 3); out.layers.resize(had * 3); out.blend.resize(had * 2);
					for (auto &list : out.uvs) list.resize(had * 2);
					break;
				}
				if (corner[c] == (int32_t)had) here.push_back((int32_t)had);
			}
			// The two renderers disagree on which side of a triangle is the front.
			if (flip) out.indices.insert(out.indices.end(), {corner[1], corner[0], corner[3], corner[1], corner[3], corner[2]});
			else out.indices.insert(out.indices.end(), {corner[0], corner[3], corner[2], corner[0], corner[2], corner[1]});
		}
	return !out.indices.empty();
}

bool zheSky(ZheSky &out)
{
	if (!TheGlobalData->m_drawSkyBox) return false;
	static RenderObjClass *sky = nullptr; static bool tried = false;
	if (!tried) { tried = true; sky = W3DDisplay::m_assetManager->Create_Render_Obj("new_skybox", TheGlobalData->m_skyBoxScale, 0); }
	if (!sky) return false;
	RenderObjClass *part = sky->Class_ID() == RenderObjClass::CLASSID_HLOD && sky->Get_Num_Sub_Objects() > 0 ? sky->Get_Sub_Object(0) : nullptr;
	MeshClass *mesh = (MeshClass *)(part ? part : sky);
	if (mesh->Class_ID() == RenderObjClass::CLASSID_MESH && mesh->Peek_Model()) out.mesh = meshId(mesh->Peek_Model());
	if (part) part->Release_Ref();
	out.height = TheGlobalData->m_skyBoxPositionZ;
	const WaterTransparencySetting *own = TheWaterTransparency.getNonOverloadedPointer(), *now = &**TheWaterTransparency;
	if (own != now)
		for (AsciiString WaterTransparencySetting::*side : {&WaterTransparencySetting::m_skyboxTextureN, &WaterTransparencySetting::m_skyboxTextureE, &WaterTransparencySetting::m_skyboxTextureS, &WaterTransparencySetting::m_skyboxTextureW, &WaterTransparencySetting::m_skyboxTextureT})
			out.textures.push_back({(own->*side).str(), (now->*side).str()});
	return out.mesh >= 0;
}

namespace
{
} // namespace

void zheScreen(ZheScreen &out)
{
	out = ZheScreen();
	if (!TheGameLogic->isInGame() || TheGameLogic->getGameMode() == GAME_SHELL) return;
	switch (TheScriptEngine->getFade())
	{
		case ScriptEngine::FADE_ADD: out.fade = 1; break;
		case ScriptEngine::FADE_SUBTRACT: out.fade = 2; break;
		case ScriptEngine::FADE_SATURATE: out.fade = 3; break;
		case ScriptEngine::FADE_MULTIPLY: out.fade = 4; break;
		default: break;
	}
	out.fadeValue = TheScriptEngine->getFadeValue();
	const W3DView::Filter &f = ((W3DView *)TheTacticalView)->getFilter();
	out.blur = f.blur; out.blurAdds = f.blurAdds; out.blurScene = f.blurScene;
	if (TheTacticalView->getViewFilterType() != FT_VIEW_BW_FILTER) return;
	const FilterModes mode = TheTacticalView->getViewFilterMode();
	if (mode == FM_VIEW_BW_RED_AND_WHITE) out.grayColor[1] = out.grayColor[2] = 0;
	if (mode == FM_VIEW_BW_GREEN_AND_WHITE) out.grayColor[0] = out.grayColor[2] = 0;
	out.gray = f.gray;
}

void zheWaterLook(ZheWaterLook &out)
{
	const WaterTransparencySetting &w = **TheWaterTransparency;
	out.texture = w.m_standingWaterTexture.str();
	out.fullDepth = w.m_transparentWaterDepth; out.opacity = w.m_minWaterOpacity; out.additive = w.m_additiveBlend;
	const RGBColor &c = w.m_standingWaterColor;
	const float own[3] = {c.red, c.green, c.blue};
	const bool lit = c.red == 1 && c.green == 1 && c.blue == 1, plain = c.red == 0 && c.green == 0 && c.blue == 0;
	for (int i = 0; i < 3; ++i) out.color[i] = plain ? 1 : own[i];
	if (!lit) return;
	// No colour set for this map: the light of the ground times the colour of the water at this time of day.
	const RGBColor &a = TheGlobalData->m_terrainAmbient[0];
	float shade[3] = {a.red, a.green, a.blue};
	for (Int i = 0; i < TheGlobalData->m_numGlobalLights; ++i)
	{
		const float down = -TheGlobalData->m_terrainLightPos[i].z; const RGBColor &d = TheGlobalData->m_terrainDiffuse[i];
		if (down > 0) { shade[0] += down * d.red; shade[1] += down * d.green; shade[2] += down * d.blue; }
	}
	const RGBAColorInt &w2 = WaterSettings[TheGlobalData->m_timeOfDay].m_waterDiffuseColor;
	const float water[3] = {w2.red / 255.0f, w2.green / 255.0f, w2.blue / 255.0f};
	for (int i = 0; i < 3; ++i) out.color[i] = std::min(shade[i] * water[i], 1.0f);
}

void zheWaves(std::vector<float> &out)
{
	out.clear();
	if (!TheGlobalData->m_showSoftWaterEdge || (**TheWaterTransparency).m_transparentWaterDepth == 0) return;
	AsciiString name = TheTerrainLogic->getSourceFilename();
	if (TheGameState->isInSaveDirectory(name)) name = TheGameState->getPristineMapName();
	FileSystem::removeExtension(name);
	name.concat(".wak");
	std::vector<uint8_t> file;
	if (!zheReadFile(name.str(), file)) return;
	constexpr size_t SIZE = 20; // start, end and kind of each wave, and their number at the end of the file
	static const float SECOND[] = {0, 6267, 6267, 6267, 5367}; // a second wave follows
	std::set<std::string> known;
	bool flip = false;
	for (size_t at = 0; at + SIZE + 4 <= file.size(); at += SIZE)
	{
		if (!known.insert(std::string((const char *)&file[at], SIZE)).second) continue;
		float p[4]; int32_t kind;
		memcpy(p, &file[at], sizeof p); memcpy(&kind, &file[at + 16], sizeof kind);
		const float dx = p[2] - p[0], dy = p[3] - p[1], length = sqrtf(dx * dx + dy * dy);
		if (kind < 0 || kind > 4 || !(length > 0)) continue;
		const float x = dx / length, y = dy / length;
		Real level = 0;
		TheTerrainLogic->isUnderwater(p[0] - x * 20, p[1] - y * 20, &level);
		flip = !flip;
		out.insert(out.end(), {p[0], level + 1.5f, p[1], x, y, 0, (float)kind, flip ? 1.0f : 0.0f});
		if (SECOND[kind] > 0) out.insert(out.end(), {p[0], level + 1.5f, p[1], x, y, SECOND[kind], (float)kind, flip ? 0.0f : 1.0f});
	}
}

void zheWater(std::vector<ZheWater> &out)
{
	out.clear();
	for (PolygonTrigger *t = PolygonTrigger::getFirstPolygonTrigger(); t; t = t->getNext())
	{
		if (!t->isWaterArea() || t->getNumPoints() < 3) continue;
		ZheWater w;
		w.level = (float)t->getPoint(0)->z;
		for (int i = 0; i < t->getNumPoints(); ++i) { w.points.push_back((float)t->getPoint(i)->x); w.points.push_back((float)-t->getPoint(i)->y); }
		out.push_back(std::move(w));
	}
}

bool zheMovingWater(ZheMovingWater &out)
{
	out = ZheMovingWater();
	const WaterSurface &w = TheTerrainLogic->waterSurface();
	if (!w.isEnabled()) return false;
	Vector3 first; Vector2 along, across;
	w.getPoints(first, along, across, out.perRow, out.heights);
	out.first[0] = first.X; out.first[1] = first.Z; out.first[2] = -first.Y;
	out.along[0] = along.X; out.along[1] = -along.Y; out.across[0] = across.X; out.across[1] = -across.Y;
	out.moving = w.isMoving();
	for (size_t i = 0; i < out.heights.size() && !out.shows; ++i)
	{
		const Vector2 at = Vector2(first.X, first.Y) + along * (Real)(i % out.perRow) + across * (Real)(i / out.perRow);
		out.shows = out.heights[i] > TheTerrainLogic->getGroundHeight(at.X, at.Y);
	}
	return true;
}

bool zheSnow(ZheSnow &out)
{
	const WeatherSetting &w = **TheWeatherSetting;
	if (!TheSnowManager || !w.m_snowEnabled || w.m_snowBoxDensity <= 0 || w.m_snowBoxDimensions <= 0) return false;
	out = {w.m_snowTexture.str(), w.m_snowBoxDimensions, 1 / w.m_snowBoxDensity, w.m_snowVelocity, w.m_snowAmplitude, w.m_snowFrequencyScaleX, w.m_snowFrequencyScaleY,
		w.m_snowPointSize, w.m_snowMinPointSize, w.m_snowMaxPointSize};
	return true;
}
float zheSnowTime() { return TheSnowManager && TheSnowManager->isVisible() ? TheSnowManager->getTime() : -1; }

bool zheReadFile(const char *name, std::vector<uint8_t> &out)
{
	File *file = TheFileSystem ? TheFileSystem->openFile(name, File::READ | File::BINARY) : nullptr;
	if (!file) return false;
	out.resize(file->size());
	const bool ok = out.empty() || file->read(out.data(), (Int)out.size()) == (Int)out.size();
	file->close();
	return ok;
}

bool zheFog(ZheFog &out)
{
	if (!ThePartitionManager || !ThePartitionManager->hasCells()) return false;
	const Player *player = rts::getObservedOrLocalPlayer_Safe();
	if (!player) return false;
	const int across = ThePartitionManager->getCellCountX(), up = ThePartitionManager->getCellCountY();
	out.width = across + 2; out.height = up + 2; out.cellSize = ThePartitionManager->getCellSize();
	out.levels.assign((size_t)out.width * out.height, TheHostApp.borderFog < 0 ? TheGlobalData->m_shroudAlpha : (uint8_t)TheHostApp.borderFog);
	for (int y = 0; y < up; ++y)
		for (int x = 0; x < across; ++x)
		{
			const CellShroudStatus s = ThePartitionManager->getShroudStatusForPlayer(player->getPlayerIndex(), x, y);
			out.levels[(size_t)(y + 1) * out.width + x + 1] = s == CELLSHROUD_CLEAR ? TheGlobalData->m_clearAlpha : s == CELLSHROUD_FOGGED ? TheGlobalData->m_fogAlpha : TheGlobalData->m_shroudAlpha;
		}
	return true;
}

void zheLights(ZheLights &out)
{
	const GlobalData::TerrainLighting *sets[2] = {TheGlobalData->m_terrainLighting[TheGlobalData->m_timeOfDay], TheGlobalData->m_terrainObjectsLighting[TheGlobalData->m_timeOfDay]};
	for (int set = 0; set < 2; ++set)
	{
		const RGBColor &a = sets[set][0].ambient; // the others have none
		out.ambient[set][0] = a.red; out.ambient[set][1] = a.green; out.ambient[set][2] = a.blue;
		for (int i = 0; i < 3; ++i)
		{
			const GlobalData::TerrainLighting &l = sets[set][i];
			// Objects are lit along the direction. The ground takes the numbers as they are, which makes some maps a little darker or brighter.
			const float length = set == 0 ? 1.0f : std::max(sqrtf(l.lightPos.x * l.lightPos.x + l.lightPos.y * l.lightPos.y + l.lightPos.z * l.lightPos.z), 0.0001f);
			if (i >= TheGlobalData->m_numGlobalLights || (set == 1 && l.diffuse.red < 0.05f && l.diffuse.green < 0.05f && l.diffuse.blue < 0.05f)) { out.lights[set][i] = {{0, 0, 0}, {0, 0, 0}}; continue; }
			out.lights[set][i] = {{l.diffuse.red, l.diffuse.green, l.diffuse.blue}, {l.lightPos.x / length, l.lightPos.z / length, -l.lightPos.y / length}};
		}
	}
	out.infantry = TheGlobalData->m_scriptOverrideInfantryLightScale != -1.0f ? TheGlobalData->m_scriptOverrideInfantryLightScale : TheGlobalData->m_infantryLightScale[TheGlobalData->m_timeOfDay];
	const UnsignedInt shadow = 0xa0a0a0;
	for (int i = 0; i < 3; ++i) out.shadow[i] = ((shadow >> (16 - i * 8)) & 255) / 255.0f;
	out.clouds = TheGlobalData->m_useCloudMap && TheGlobalData->m_timeOfDay != TIME_OF_DAY_NIGHT ? "TSCloudMed.tga" : "";
	const AsciiString own = TheTerrainRenderObject ? TheTerrainRenderObject->getMacroTextureName() : AsciiString::TheEmptyString;
	out.pattern = !TheGlobalData->m_useLightMap ? "" : own.isEmpty() ? "TSNoiseUrb.tga" : own.str();
}

bool zheReadTexture(const std::string &name, std::vector<uint8_t> &out, bool &dds)
{
	const std::string base = name.substr(0, name.rfind('.'));
	for (const char *end : {".dds", ".tga"})
	{
		FileClass *file = _TheFileFactory->Get_File((base + end).c_str());
		if (!file) continue;
		bool ok = file->Is_Available() && file->Open(FileClass::READ);
		if (ok) { out.resize(file->Size()); ok = !out.empty() && file->Read(out.data(), (int)out.size()) == (int)out.size(); file->Close(); }
		_TheFileFactory->Return_File(file);
		if (ok) { dds = out.size() > 4 && memcmp(out.data(), "DDS ", 4) == 0; if (dds) TheHostApp.bar.paint(name, out); return true; } // the name does not tell
	}
	return false;
}
