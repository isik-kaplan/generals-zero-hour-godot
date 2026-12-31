// SPDX-License-Identifier: GPL-3.0-or-later
// Particles, lines, roads, scorch marks and bridges, as data for the program that draws them.
#include "PreRTS.h"

#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/HostApp.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/Drawable.h"
#include "GameClient/Shadow.h"
#include "W3DDevice/GameClient/Scenery.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "W3DDevice/GameClient/W3DBridgeBuffer.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/W3DDynamicLight.h"
#include "W3DDevice/GameClient/W3DRoadBuffer.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "W3DDevice/GameClient/W3DScorch.h"
#include "W3DDevice/GameClient/W3DTerrainTracks.h"
#include "W3DDevice/GameClient/W3DView.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "WW3D2/camera.h"
#include "WW3D2/dx8fvf.h"
#include "WW3D2/line3d.h"
#include "WW3D2/segline.h"
#include "WW3D2/texture.h"
#include "WW3D2/ww3d.h"

#include "zhe_api.h"
#include "zhe_effects.h"
#include <list>
#include <map>

ZheView g_view;

namespace
{
const CameraClass *cameraOfPlayer() { return TheHostApp.runsUi && TheTacticalView ? static_cast<W3DView *>(TheTacticalView)->get3DCamera() : nullptr; }

class HostParticles : public ParticleSystemManager
{
public:
	Int getOnScreenParticleCount() override { return m_onScreenParticleCount; }
	void doParticles(RenderInfoClass &) override {}
	void queueParticleRender() override {}
	// As in EA's game: poison and radiation on the ground grow no thicker while more than MaxFieldParticleCount of their particles are seen,
	// that is, lie in the box around all that the camera sees down to the lowest ground.
	void countFieldParticles()
	{
		m_fieldParticleCount = 0;
		const CameraClass *camera = cameraOfPlayer();
		AABoxClass box;
		if (camera && TheTerrainRenderObject) TheTerrainRenderObject->getMaximumVisibleBox(camera->Get_Frustum(), &box, TRUE);
		else camera = nullptr;
		for (ParticleSystem *sys : getAllParticleSystems())
		{
			if (!sys || sys->getPriority() != AREA_EFFECT || !sys->isFieldParticle() || sys->isUsingDrawables() || sys->isUsingSmudge()) continue;
			for (Particle *p = sys->getFirstParticle(); p; p = p->m_systemNext)
			{
				const Coord3D &at = *p->getPosition();
				const Real size = p->getSize();
				m_fieldParticleCount += camera ? fabsf(at.x - box.Center.X) <= box.Extent.X + size && fabsf(at.y - box.Center.Y) <= box.Extent.Y + size && fabsf(at.z - box.Center.Z) <= box.Extent.Z + size : g_view.has(at.x, at.y, size);
			}
		}
	}
};

int blendOf(const ShaderClass &shader)
{
	switch (shader.Get_Dst_Blend_Func())
	{
		case ShaderClass::DSTBLEND_ONE: return ZHE_ADD;
		case ShaderClass::DSTBLEND_SRC_COLOR: return ZHE_MULTIPLY;
		case ShaderClass::DSTBLEND_ONE_MINUS_SRC_COLOR: return ZHE_SCREEN;
		case ShaderClass::DSTBLEND_ZERO: return shader.Get_Alpha_Test() != ShaderClass::ALPHATEST_DISABLE ? ZHE_CUTOUT : ZHE_ALPHA;
		default: return ZHE_ALPHA;
	}
}
int blendOf(ParticleSystemInfo::ParticleShaderType type)
{
	switch (type)
	{
		case ParticleSystemInfo::ADDITIVE: return ZHE_ADD;
		case ParticleSystemInfo::MULTIPLY: return ZHE_MULTIPLY;
		case ParticleSystemInfo::ALPHA_TEST: return ZHE_CUTOUT;
		default: return ZHE_ALPHA;
	}
}

using Lines = std::map<std::pair<std::string, int>, ZheGeometry>;
struct LinePoint { Vector3 position; Vector4 color; float width, v; };

ZheGeometry &lineBatch(Lines &lines, const char *texture, int blend)
{
	ZheGeometry &g = lines[{texture, blend}];
	g.texture = texture; g.blend = blend;
	return g;
}

void addRibbon(ZheGeometry &g, const std::vector<LinePoint> &points)
{
	if (points.size() < 2) return;
	const int32_t first = (int32_t)(g.positions.size() / 3);
	for (size_t i = 0; i < points.size(); ++i)
	{
		const LinePoint &p = points[i];
		const Vector3 dir = points[std::min(i + 1, points.size() - 1)].position - points[i ? i - 1 : 0].position;
		for (int side = 0; side < 2; ++side)
		{
			g.positions.insert(g.positions.end(), {p.position.X, p.position.Z, -p.position.Y});
			g.uvs.insert(g.uvs.end(), {(float)side, p.v});
			g.colors.insert(g.colors.end(), {p.color.X, p.color.Y, p.color.Z, p.color.W});
			g.sides.insert(g.sides.end(), {dir.X, dir.Z, -dir.Y, (side ? 0.5f : -0.5f) * p.width});
		}
		if (i == 0) continue;
		const int32_t a = first + (int32_t)i * 2 - 2;
		g.indices.insert(g.indices.end(), {a, a + 1, a + 2, a + 2, a + 1, a + 3});
	}
}

// Which layer a texture has among the sorted particles, ZHE_LAYERS when all are taken.
int layerOf(const std::string &texture)
{
	static std::map<std::string, int> layers;
	const auto known = layers.find(texture);
	if (known != layers.end()) return known->second;
	if (layers.size() >= ZHE_LAYERS) return ZHE_LAYERS;
	const int layer = (int)layers.size();
	return layers[texture] = layer;
}

void collectParticles(ZheEffects &out, Lines &lines)
{
	// As in the original, whatever turns to the viewer and is see-through is drawn from far to near.
	const CameraClass *camera = cameraOfPlayer();
	const Vector3 eye = camera ? camera->Get_Position() : Vector3(0, 0, 1000);
	const Vector3 ahead = camera ? -camera->Get_Transform().Get_Z_Vector() : Vector3(0, 0.6f, -0.8f);
	ZheSprites sorted = {"", ZHE_SORTED, false, {}, {}};
	static bool first = true;
	if (first) // all of them once: reading one in the middle of a battle takes up to 10 ms
		for (auto t = TheParticleSystemManager->beginParticleSystemTemplate(); t != TheParticleSystemManager->endParticleSystemTemplate(); ++t)
		{
			const ParticleSystemInfo &info = t->second->getInfo();
			const int blend = blendOf(info.m_shaderType), layer = (info.m_particleType == ParticleSystemInfo::PARTICLE || info.m_particleType == ParticleSystemInfo::VOLUME_PARTICLE)
				&& info.m_particleAlignment == ParticleSystemInfo::PARTICLE_ALIGNMENT_BILLBOARD && (blend == ZHE_ALPHA || blend == ZHE_ADD) ? layerOf(info.m_particleTypeName.str()) : ZHE_LAYERS;
			if (layer < ZHE_LAYERS) sorted.layers[layer] = info.m_particleTypeName.str();
		}
	first = false;
	std::vector<std::pair<float, size_t>> order; // how far, and where in loose
	std::vector<float> loose;
	std::map<std::tuple<std::string, int, bool>, size_t> batches;
	std::vector<LinePoint> streak;
	for (ParticleSystem *sys : TheParticleSystemManager->getAllParticleSystems())
	{
		if (!sys || sys->isUsingDrawables() || (sys->isUsingSmudge() && !TheGlobalData->m_useHeatEffects) || !sys->getFirstParticle()) continue;
		const int blend = sys->isUsingSmudge() ? ZHE_HAZE : blendOf(sys->getShaderType());
		const bool streaks = sys->isUsingStreak() && sys->getParticleCount() > 1; // a single one is drawn like any other particle
		if (streaks)
		{
			streak.clear();
			for (Particle *p = sys->getFirstParticle(); p; p = p->m_systemNext)
			{
				const Coord3D *at = p->getPosition();
				if (!g_view.has(at->x, at->y, 200)) continue;
				const RGBColor *c = p->getColor();
				// The oldest point fades out, so the end is not cut off.
				streak.push_back({Vector3(at->x, at->y, at->z), streak.empty() ? Vector4(0, 0, 0, 0) : Vector4(c->red, c->green, c->blue, p->getAlpha()), p->getSize(), (float)(p->getPersonality() & 1)});
			}
			addRibbon(lineBatch(lines, sys->getParticleTypeName().str(), blend), streak);
			continue;
		}
		const char *texture = blend == ZHE_HAZE ? "" : sys->getParticleTypeName().str();
		const bool flat = blend != ZHE_HAZE && sys->getParticleAlignment() != ParticleSystemInfo::PARTICLE_ALIGNMENT_BILLBOARD;
		const int layer = !flat && (blend == ZHE_ALPHA || blend == ZHE_ADD) ? layerOf(texture) : ZHE_LAYERS;
		const int depth = sys->isUsingVolumeParticles() ? (int)std::min(sys->getVolumeParticleDepth(), 16u) : 1; // so many pictures close behind each other
		size_t batch = SIZE_MAX;
		for (Particle *p = sys->getFirstParticle(); p; p = p->m_systemNext)
		{
			const Coord3D at = *p->getPosition();
			const Real size = p->getSize();
			const Coord3D before = p->m_hostSeen ? p->m_hostPosition : at;
			const Real sizeBefore = p->m_hostSeen ? p->m_hostSize : size;
			p->m_hostPosition = at; p->m_hostSize = size; p->m_hostSeen = TRUE;
			if (!g_view.has(at.x, at.y, size)) continue;
			if (layer < ZHE_LAYERS)
			{
				if (batch == SIZE_MAX) { sorted.layers[layer] = texture; batch = 0; }
				const RGBColor *c = p->getColor();
				Vector3 toEye = eye - Vector3(at.x, at.y, at.z);
				toEye.Normalize();
				for (int t = 0; t < std::max(depth, 1); ++t)
				{
					const Vector3 s = toEye * (t * size * 0.1f / std::max(depth, 1));
					order.push_back({Vector3::Dot_Product(Vector3(at.x, at.y, at.z) + s, ahead), loose.size()});
					loose.insert(loose.end(), {at.x + s.X, at.z + s.Z, -at.y - s.Y, size, before.x + s.X, before.z + s.Z, -before.y - s.Y, sizeBefore, p->getAngle(), (float)layer, blend == ZHE_ADD ? 1.0f : 0.0f, 0,
						c->red, c->green, c->blue, p->getAlpha()});
				}
				continue;
			}
			if (batch == SIZE_MAX)
			{
				const auto added = batches.emplace(std::make_tuple(std::string(texture), blend, flat), out.sprites.size());
				if (added.second) out.sprites.push_back({texture, blend, flat, {}, {}});
				batch = added.first->second;
			}
			std::vector<float> &d = out.sprites[batch].data;
			const RGBColor *c = p->getColor();
			d.insert(d.end(), {at.x, at.z, -at.y, size, before.x, before.z, -before.y, sizeBefore, p->getAngle(), 0, 0, 0, c->red, c->green, c->blue, p->getAlpha()});
		}
	}
	if (order.empty() && sorted.layers.empty()) return;
	std::sort(order.begin(), order.end(), [](const auto &a, const auto &b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
	sorted.data.reserve(loose.size());
	for (const auto &o : order) sorted.data.insert(sorted.data.end(), loose.begin() + o.second, loose.begin() + o.second + 16);
	out.sprites.push_back(std::move(sorted));
}

void collectLines(Lines &lines)
{
	SceneIterator *it = W3DDisplay::m_3DScene->Create_Iterator();
	const float seconds = WW3D::Get_Logic_Time_Milliseconds() / 1000.0f;
	for (it->First(); !it->Is_Done(); it->Next())
	{
		RenderObjClass *robj = it->Current_Item();
		if (!robj || !robj->Is_Not_Hidden_At_All()) continue;
		std::vector<LinePoint> points;
		if (robj->Class_ID() == RenderObjClass::CLASSID_LINE3D)
		{
			const Line3DClass *line = (const Line3DClass *)robj;
			const Matrix3D &m = robj->Get_Transform();
			const Vector3 a = m.Get_Translation();
			if (!g_view.has(a.X, a.Y, 200)) continue;
			const Vector4 c = line->Get_Color();
			points = {{a, c, line->Get_Width(), 0}, {a + m.Get_X_Vector() * line->Get_Length(), c, line->Get_Width(), 1}};
			addRibbon(lineBatch(lines, "", ZHE_ALPHA), points);
		}
		else if (robj->Class_ID() == RenderObjClass::CLASSID_SEGLINE)
		{
			SegmentedLineClass *line = (SegmentedLineClass *)robj;
			Vector3 color; line->Get_Color(color);
			const Vector2 rate = line->Get_UV_Offset_Rate();
			TextureClass *texture = line->Get_Texture(); // holds a reference
			for (int i = 0; i < line->Get_Num_Points(); ++i)
			{
				Vector3 local, at; line->Get_Point_Location(i, local);
				Matrix3D::Transform_Vector(robj->Get_Transform(), local, &at);
				float v = line->Get_Texture_Mapping_Mode() == SegLineRendererClass::TILED_TEXTURE_MAP ? i * line->Get_Texture_Tile_Factor() : 0.0f;
				points.push_back({at, Vector4(color.X, color.Y, color.Z, line->Get_Opacity()), line->Get_Width(), v + fmodf(rate.V * seconds, 1.0f)});
			}
			bool seen = false;
			for (const LinePoint &p : points) seen = seen || g_view.has(p.position.X, p.position.Y, 200);
			if (seen) addRibbon(lineBatch(lines, texture ? texture->Get_Texture_Name().str() : "", blendOf(line->Get_Shader())), points);
			REF_PTR_RELEASE(texture);
		}
	}
	W3DDisplay::m_3DScene->Destroy_Iterator(it);
}

// The way of selected units while Alt is held, else the way from a selected building to where its units gather.
// The original draws straight lines through everything; these follow the ground, so that no hill hides them.
void addPath(Lines &lines, const std::vector<Coord3D> &path, const Vector4 &color, float width, size_t firstNode)
{
	std::vector<LinePoint> points;
	float v = 0;
	const auto above = [](float x, float y, float z) { return std::max(z, TheTerrainLogic->getGroundHeight(x, y)) + 1.5f; };
	for (size_t i = 0; i < path.size(); ++i)
	{
		const Coord3D &to = path[i], &from = path[i ? i - 1 : 0];
		const int parts = i ? std::max(1, (int)(hypotf(to.x - from.x, to.y - from.y) / MAP_XY_FACTOR)) : 1;
		for (int k = 1; k <= parts; ++k)
		{
			const float f = (float)k / parts, x = from.x + (to.x - from.x) * f, y = from.y + (to.y - from.y) * f;
			points.push_back({Vector3(x, y, above(x, y, from.z + (to.z - from.z) * f)), color, width, v});
			v += 0.25f;
		}
	}
	addRibbon(lineBatch(lines, "EXLaser.tga", ZHE_ADD), points);
	for (size_t i = firstNode; i < path.size(); ++i) // a small disc at each turn
	{
		ZheGeometry &g = lineBatch(lines, "", ZHE_ADD);
		const int32_t middle = (int32_t)(g.positions.size() / 3);
		const float z = above(path[i].x, path[i].y, path[i].z);
		for (int k = 0; k <= 12; ++k)
		{
			const float a = k * (2 * PI / 12), r = k ? 2.2f : 0.0f;
			g.positions.insert(g.positions.end(), {path[i].x + r * cosf(a), z, -(path[i].y + r * sinf(a))});
			g.uvs.insert(g.uvs.end(), {0.5f, 0.5f});
			g.colors.insert(g.colors.end(), {color.X, color.Y, color.Z, color.W});
			g.sides.insert(g.sides.end(), {0, 0, 0, 0});
			if (k) g.indices.insert(g.indices.end(), {middle, middle + k, middle + k % 12 + 1});
		}
	}
}

std::vector<Coord3D> wayOf(const Object *o, bool alsoGoal)
{
	std::vector<Coord3D> path;
	const AIUpdateInterface *ai = o->getAI();
	if (!ai) return path;
	const Int count = ai->friend_getWaypointGoalPathSize(), at = ai->friend_getCurrentGoalPathIndex();
	if (at >= 0 && at < count) { for (Int i = at; i < count; ++i) if (const Coord3D *p = ai->friend_getGoalPathPosition(i)) path.push_back(*p); }
	else if (alsoGoal && ai->getGoalPosition()->length() > 1) path.push_back(*ai->getGoalPosition());
	if (!path.empty()) path.insert(path.begin(), *o->getPosition());
	return path;
}

// From the door to the gathering point, around the corners of the building when that lies behind it.
std::vector<Coord3D> rallyWay(Object *o)
{
	std::vector<Coord3D> path;
	ExitInterface *exit = o->getObjectExitInterface();
	const Coord3D *rally = exit ? exit->getRallyPoint() : nullptr;
	Coord3D door, front;
	if (!rally || !exit->getNaturalRallyPoint(front, FALSE)) return path;
	if (!exit->getExitPosition(door)) door = *o->getPosition();
	path.push_back(door);
	const float ox = front.x - door.x, oy = front.y - door.y, out = hypotf(ox, oy);
	if (out > 0.1f)
	{
		path.push_back(front);
		const auto behind = [&](float x, float y, float fromX, float fromY) { return (x - fromX) * ox + (y - fromY) * oy < 0; };
		if (behind(rally->x, rally->y, front.x, front.y))
		{
			const Coord3D *c = o->getPosition();
			const float a = o->getOrientation(), along = o->getGeometryInfo().getMajorRadius(), across = o->getGeometryInfo().getMinorRadius();
			Coord3D doorSide, backSide; float nearest[2] = {1e9f, 1e9f};
			for (int k = 0; k < 4; ++k)
			{
				const float u = k & 1 ? along : -along, w = k & 2 ? across : -across;
				Coord3D p; p.set(c->x + u * cosf(a) - w * sinf(a), c->y + u * sinf(a) + w * cosf(a), c->z);
				const bool back = behind(p.x, p.y, c->x, c->y);
				const float d = hypotf(rally->x - p.x, rally->y - p.y);
				if (d < nearest[back]) { nearest[back] = d; (back ? backSide : doorSide) = p; }
			}
			if (nearest[0] < 1e9f)
			{
				path.push_back(doorSide);
				if (nearest[1] < 1e9f && behind(rally->x, rally->y, doorSide.x, doorSide.y) && behind(rally->x, rally->y, backSide.x, backSide.y)) path.push_back(backSide);
			}
		}
	}
	path.push_back(*rally);
	return path;
}

void collectPaths(Lines &lines)
{
	if (!TheInGameUI || !TheTerrainLogic) return;
	const Vector4 blue(0.25f, 0.5f, 1.0f, 1.0f);
	const bool planning = TheInGameUI->isInWaypointMode();
	for (const Drawable *d : *TheInGameUI->getAllSelectedDrawables())
	{
		Object *o = const_cast<Object *>(d->getObject());
		if (!o) continue;
		if (planning)
		{
			if (!o->isKindOf(KINDOF_IGNORED_IN_GUI)) addPath(lines, wayOf(o, false), blue, 1.5f, 1);
			continue;
		}
		if (o->getControllingPlayer() != rts::getObservedOrLocalPlayer()) continue;
		if (o->isKindOf(KINDOF_REVEALS_ENEMY_PATHS)) // a Listening Outpost shows where the enemy under the mouse is going
		{
			const Drawable *under = TheGameClient->findDrawableByID(TheInGameUI->getMousedOverDrawableID());
			const Object *enemy = under ? under->getObject() : nullptr;
			if (enemy && enemy->getRelationship(o) == ENEMIES)
			{
				Coord3D apart = *o->getPosition(); apart.sub(*enemy->getPosition());
				if (apart.length() <= o->getVisionRange()) addPath(lines, wayOf(enemy, true), Vector4(0.95f, 0.5f, 0.0f, 1.0f), 3.0f, 1);
			}
			break;
		}
		addPath(lines, rallyWay(o), blue, 1.5f, 1);
	}
}

// What tanks and trucks leave on the ground.
void collectTracks(Lines &lines)
{
	if (!TheTerrainTracksRenderObjClassSystem) return;
	TheTerrainTracksRenderObjClassSystem->update();
	const RGBColor &a = TheGlobalData->m_terrainAmbient[0], &d = TheGlobalData->m_terrainDiffuse[0];
	const float light[3] = {std::min(a.red + d.red / 2, 1.0f), std::min(a.green + d.green / 2, 1.0f), std::min(a.blue + d.blue / 2, 1.0f)};
	bool joined = false;
	TheTerrainTracksRenderObjClassSystem->forEachEdge([&](TextureClass *texture, const Vector3 *at, const Vector2 *uv, Real alpha, bool starts)
	{
		if (!g_view.has(at[0].X, at[0].Y, 60)) { joined = false; return; }
		ZheGeometry &g = lineBatch(lines, texture->Get_Texture_Name().str(), ZHE_TRACK);
		const int32_t n = (int32_t)(g.positions.size() / 3);
		for (int side = 0; side < 2; ++side)
		{
			g.positions.insert(g.positions.end(), {at[side].X, at[side].Z, -at[side].Y});
			g.uvs.insert(g.uvs.end(), {uv[side].X, uv[side].Y});
			g.colors.insert(g.colors.end(), {light[0], light[1], light[2], alpha});
			g.sides.insert(g.sides.end(), {0, 0, 0, 0});
		}
		if (joined && !starts) g.indices.insert(g.indices.end(), {n - 2, n - 1, n, n, n - 1, n + 1});
		joined = true;
	});
}

// Pictures on the ground: target circles, and the marks under units.
class HostDecals : public ProjectedShadowManager
{
public:
	class Decal : public Shadow
	{
	public:
		Decal(HostDecals &owner, RenderObjClass *robj, const ShadowTypeInfo &info) : robj(robj), m_owner(owner)
		{
			texture = std::string(info.m_ShadowName) + ".tga";
			m_type = info.m_type;
			m_isEnabled = TRUE; m_isInvisibleEnabled = FALSE;
			m_x = m_y = m_z = 0;
			Real x = info.m_sizeX, y = info.m_sizeY;
			if (robj && (!x || !y))
			{
				AABoxClass box; robj->Get_Obj_Space_Bounding_Box(box);
				if (!x) x = box.Extent.X * 2;
				if (!y) y = box.Extent.Y * 2;
			}
			setSize(x, y);
			offsetU = info.m_offsetX * m_oowDecalSizeX; offsetV = info.m_offsetY * m_oowDecalSizeY;
		}
		Decal(HostDecals &owner, const ShadowTypeInfo &info, Real x, Real y, Real angle) : Decal(owner, nullptr, info)
		{
			m_x = x; m_y = y; m_localAngle = angle;
			// lit like the ground
			const auto &a = TheGlobalData->m_terrainAmbient[0], &d = TheGlobalData->m_terrainDiffuse[0];
			const auto part = [](Real v) { return (int)(std::min(v, 1.0f) * 255); };
			m_diffuse = GameMakeColor(part(a.red + d.red), part(a.green + d.green), part(a.blue + d.blue), 255);
		}
		void release() override { m_owner.m_all.remove(this); delete this; }
#if defined(RTS_DEBUG)
		void getRenderCost(RenderCost &) const override {}
#endif
		void collect(Lines &lines) const
		{
			if (!m_isEnabled || m_isInvisibleEnabled || m_decalSizeX <= 0 || m_decalSizeY <= 0) return;
			WorldHeightMap *map = TheTerrainRenderObject ? TheTerrainRenderObject->getMap() : nullptr;
			if (!map) return;
			Real x = m_x, y = m_y, angle = m_localAngle, layer = 0;
			if (robj)
			{
				const Vector3 at = robj->Get_Position(), along = robj->Get_Transform().Get_X_Vector();
				x = at.X; y = at.Y; angle = atan2f(along.Y, along.X);
				const DrawableInfo *info = (const DrawableInfo *)robj->Get_User_Data();
				const Object *object = info && info->m_drawable ? info->m_drawable->getObject() : nullptr;
				if (object && object->getLayer() != LAYER_GROUND) layer = TheTerrainLogic->getLayerHeight(x, y, object->getLayer()) + 0.5f; // on a bridge
			}
			const Real c = cosf(angle), s = sinf(angle), size = m_decalSizeX + m_decalSizeY;
			if (!g_view.has(x, y, size)) return;
			// The square around the turned picture, in cells of the ground. The shader leaves out what is beside the picture.
			const Real reach = 0.5f * sqrtf(m_decalSizeX * m_decalSizeX + m_decalSizeY * m_decalSizeY) + std::max(fabsf(offsetU) * m_decalSizeX, fabsf(offsetV) * m_decalSizeY);
			const int border = map->getBorderSizeInline();
			const int x0 = std::max(0, (int)floorf((x - reach) / MAP_XY_FACTOR) + border), x1 = std::min(map->getXExtent() - 1, (int)ceilf((x + reach) / MAP_XY_FACTOR) + border);
			const int y0 = std::max(0, (int)floorf((y - reach) / MAP_XY_FACTOR) + border), y1 = std::min(map->getYExtent() - 1, (int)ceilf((y + reach) / MAP_XY_FACTOR) + border);
			if (x1 <= x0 || y1 <= y0) return;
			ZheGeometry &g = lineBatch(lines, texture.c_str(), m_type & SHADOW_ADDITIVE_DECAL ? ZHE_DECAL_ADD : ZHE_DECAL_ALPHA);
			const int32_t first = (int32_t)(g.positions.size() / 3), row = x1 - x0 + 1;
			const uint32_t color = (uint32_t)m_diffuse;
			for (int j = y0; j <= y1; ++j) for (int i = x0; i <= x1; ++i)
			{
				const Real wx = (Real)(i - border) * MAP_XY_FACTOR, wy = (Real)(j - border) * MAP_XY_FACTOR, dx = wx - x, dy = wy - y;
				const Real wz = std::max(layer, map->getHeight(i, j) * MAP_HEIGHT_SCALE + 0.3f);
				g.positions.insert(g.positions.end(), {wx, wz, -wy});
				g.uvs.insert(g.uvs.end(), {(dx * c + dy * s) * m_oowDecalSizeX + offsetU + 0.5f, (dx * s - dy * c) * m_oowDecalSizeY + offsetV + 0.5f});
				g.colors.insert(g.colors.end(), {(color >> 16 & 255) / 255.0f, (color >> 8 & 255) / 255.0f, (color & 255) / 255.0f, (color >> 24) / 255.0f});
				g.sides.insert(g.sides.end(), {0, 0, 0, 0});
			}
			for (int j = 0; j < y1 - y0; ++j) for (int i = 0; i < x1 - x0; ++i)
			{
				const int32_t a = first + j * row + i, b = a + 1, d = a + row, e = d + 1;
				if (map->getFlipState(x0 + i, y0 + j)) g.indices.insert(g.indices.end(), {b, d, a, b, e, d});
				else g.indices.insert(g.indices.end(), {a, e, d, a, b, e});
			}
		}
		RenderObjClass *robj;
		std::string texture;
		Real offsetU, offsetV;
	private:
		HostDecals &m_owner;
	};
	Shadow *addDecal(RenderObjClass *robj, Shadow::ShadowTypeInfo *info) override { return robj && info ? add(robj, *info) : nullptr; }
	Shadow *addDecal(Shadow::ShadowTypeInfo *info) override { return info ? add(nullptr, *info) : nullptr; }
	void collect(Lines &lines)
	{
		for (const Decal *d : m_all) d->collect(lines);
		for (const Bib &b : TheBibs)
		{
			Shadow::ShadowTypeInfo info;
			info.m_type = SHADOW_ALPHA_DECAL; info.m_sizeX = b.sizeX; info.m_sizeY = b.sizeY;
			strcpy(info.m_ShadowName, b.red ? "TBRedBib" : "TBBib");
			Decal(*this, info, b.x, b.y, b.angle).collect(lines);
		}
	}

private:
	Shadow *add(RenderObjClass *robj, const Shadow::ShadowTypeInfo &info) { m_all.push_back(new Decal(*this, robj, info)); return m_all.back(); }
	std::list<Decal *> m_all;
};
HostDecals s_decals;

ZheGeometry &geometry(std::vector<ZheGeometry> &out, const char *texture)
{
	for (ZheGeometry &g : out) if (g.texture == texture) return g;
	out.emplace_back();
	out.back().texture = texture;
	return out.back();
}

void addPoint(ZheGeometry &g, float x, float y, float z, float u, float v)
{
	g.positions.insert(g.positions.end(), {x, z, -y});
	g.uvs.insert(g.uvs.end(), {u, v});
}

// Roads have the light of the nearest corner of the ground's grid.
void addGroundNormal(ZheGeometry &g, float x, float y)
{
	WorldHeightMap *map = TheTerrainRenderObject->getMap();
	const int border = map ? map->getBorderSizeInline() : 0, i = (int)(x / MAP_XY_FACTOR + 0.5f) + border, j = (int)(y / MAP_XY_FACTOR + 0.5f) + border;
	const auto at = [&](int a, int b) { return map ? map->getHeight(std::clamp(a, 0, map->getXExtent() - 1), std::clamp(b, 0, map->getYExtent() - 1)) * MAP_HEIGHT_SCALE : 0.0f; };
	Vector3 n(at(i - 1, j) - at(i + 1, j), at(i, j - 1) - at(i, j + 1), 2 * MAP_XY_FACTOR);
	n.Normalize();
	g.normals.insert(g.normals.end(), {n.X, n.Z, -n.Y});
}

void addTriangles(ZheGeometry &g, int32_t first, const UnsignedShort *index, int count)
{
	for (int i = 0; i + 2 < count; i += 3) g.indices.insert(g.indices.end(), {first + index[i], first + index[i + 2], first + index[i + 1]});
}

void roads(std::vector<ZheGeometry> &out)
{
	W3DRoadBuffer *buffer = TheTerrainRenderObject->getRoadBuffer();
	if (!buffer) return;
	std::vector<VertexFormatXYZDUV1> vertices;
	std::vector<UnsignedShort> indices;
	for (int corner = SEGMENT; corner < NUM_JOINS; ++corner)
		for (int i = 0; i < buffer->getNumRoads(); ++i)
		{
			RoadSegment &road = buffer->getRoad(i);
			if (road.m_type != corner || road.GetNumVertex() <= 0) continue;
			vertices.resize(road.GetNumVertex()); indices.resize(road.GetNumIndex());
			road.GetVertices(vertices.data(), (Int)vertices.size());
			road.GetIndices(indices.data(), (Int)indices.size(), 0);
			ZheGeometry &g = geometry(out, buffer->getTextureName(road.m_uniqueID).str());
			const int32_t first = (int32_t)(g.positions.size() / 3);
			for (const VertexFormatXYZDUV1 &v : vertices) { addPoint(g, v.x, v.y, v.z, v.u1, v.v1); addGroundNormal(g, v.x, v.y); }
			addTriangles(g, first, indices.data(), (int)indices.size());
		}
}

W3DScorch *scorches(bool fixed) { return dynamic_cast<W3DScorch *>(TheTerrainRenderObject->getScorches(fixed)); }

void scorchMarks(std::vector<ZheGeometry> &out)
{
	WorldHeightMap *map = TheTerrainRenderObject->getMap();
	if (!map) return;
	ZheGeometry &g = geometry(out, "EXScorch01.tga");
	const int border = map->getBorderSizeInline(), width = map->getXExtent(), height = map->getYExtent();
	for (int fixed = 1; fixed >= 0; --fixed)
	{
		const W3DScorch *marks = scorches(fixed != 0);
		if (!marks) continue;
		for (const auto &s : marks->getAll())
		{
			// The part of the ground grid under the mark, with the mark's picture spread over it. The picture holds 3x3 marks.
			const int minX = std::max((int)floorf((s.location.X - s.radius) / MAP_XY_FACTOR), -border), minY = std::max((int)floorf((s.location.Y - s.radius) / MAP_XY_FACTOR), -border);
			const int maxX = std::min((int)ceilf((s.location.X + s.radius) / MAP_XY_FACTOR), width - border - 1), maxY = std::min((int)ceilf((s.location.Y + s.radius) / MAP_XY_FACTOR), height - border - 1);
			if (maxX <= minX || maxY <= minY) continue;
			const int32_t first = (int32_t)(g.positions.size() / 3), row = maxX - minX + 1;
			for (int y = minY; y <= maxY; ++y)
				for (int x = minX; x <= maxX; ++x)
				{
					const float px = x * MAP_XY_FACTOR, py = y * MAP_XY_FACTOR;
					addPoint(g, px, py, map->getHeight(x + border, y + border) * MAP_HEIGHT_SCALE + 0.1f,
						(s.scorchType % 3 * 1.5f + 0.5f + (px - s.location.X) / (2 * s.radius)) / 4, (s.scorchType / 3 * 1.5f + 0.5f + (py - s.location.Y) / (2 * s.radius)) / 4);
				}
			for (int32_t y = 0; y < maxY - minY; ++y)
				for (int32_t x = 0; x < maxX - minX; ++x)
				{
					const int32_t a = first + y * row + x;
					g.indices.insert(g.indices.end(), {a, a + row, a + 1, a + 1, a + row, a + row + 1});
				}
		}
	}
}

uint32_t s_bridgeVersion = 1;
uint32_t bridgeVersion()
{
	W3DBridgeBuffer *buffer = TheTerrainRenderObject->getBridgeBuffer();
	if (!buffer) return 0;
	for (Bridge *bridge = TheTerrainLogic->getFirstBridge(); bridge; bridge = bridge->getNext())
	{
		BridgeInfo info;
		bridge->getBridgeInfo(&info);
		if (info.bridgeIndex < 0 || info.bridgeIndex >= buffer->getNumBridges()) continue;
		W3DBridge &shown = buffer->getBridge(info.bridgeIndex);
		if (shown.getDamageState() == info.curDamageState) continue;
		const BodyDamageType old = shown.getDamageState();
		if (!shown.load(info.curDamageState)) shown.load(old);
		shown.setDamageState(info.curDamageState);
		++s_bridgeVersion;
	}
	return s_bridgeVersion;
}

void bridges(std::vector<ZheGeometry> &out)
{
	W3DBridgeBuffer *buffer = TheTerrainRenderObject->getBridgeBuffer();
	if (!buffer) return;
	std::vector<VertexFormatXYZNDUV1> vertices(W3DBridgeBuffer::MAX_BRIDGE_VERTEX + 4);
	std::vector<UnsignedShort> indices(W3DBridgeBuffer::MAX_BRIDGE_INDEX + 4);
	for (int i = 0; i < buffer->getNumBridges(); ++i) // their colour is the light on them
	{
		W3DBridge &bridge = buffer->getBridge(i);
		Int numIndex = 0, numVertex = 0;
		bridge.getIndicesNVertices(indices.data(), vertices.data(), &numIndex, &numVertex, nullptr);
		if (!numVertex || !bridge.getTexture()) continue;
		ZheGeometry &g = geometry(out, bridge.getTexture()->Get_Texture_Name().str());
		g.blend = ZHE_CUTOUT;
		const int32_t first = (int32_t)(g.positions.size() / 3);
		for (int v = 0; v < numVertex; ++v) { addPoint(g, vertices[v].x, vertices[v].y, vertices[v].z, vertices[v].u1, vertices[v].v1); const uint32_t c = vertices[v].diffuse; g.colors.insert(g.colors.end(), {(c >> 16 & 255) / 255.0f, (c >> 8 & 255) / 255.0f, (c & 255) / 255.0f, 1}); }
		addTriangles(g, first, indices.data(), numIndex);
	}
}
} // namespace

void zheInstallEffects()
{
	TheHostApp.draws = true;
	TheHostApp.originalArchivesOnly = getenv("ZHE_MODS") == nullptr;
	TheProjectedShadowManager = &s_decals;
	TheHostApp.createParticles = []() -> ParticleSystemManager * { return NEW HostParticles; };
}

void zheStepEffects()
{
	if (const Player *local = ThePlayerList->getLocalPlayer()) TheParticleSystemManager->setLocalPlayerIndex(local->getPlayerIndex());
	TheParticleSystemManager->update();
}

void zheFlashes(std::vector<float> &out)
{
	out.clear();
	if (!W3DDisplay::m_3DScene) return;
	RefRenderObjListIterator it(W3DDisplay::m_3DScene->getDynamicLights());
	for (it.First(); !it.Is_Done(); it.Next())
	{
		W3DDynamicLight *light = (W3DDynamicLight *)it.Peek_Obj();
		light->catchUp();
		if (!light->isEnabled()) continue;
		const Vector3 at = light->Get_Position();
		double inner, outer; light->Get_Far_Attenuation_Range(inner, outer);
		Vector3 color; light->Get_Diffuse(&color);
		if (light->Get_Type() != LightClass::DIRECTIONAL && outer > 0.1 && outer > inner && g_view.has(at.X, at.Y, (float)outer))
			out.insert(out.end(), {at.X, at.Z, -at.Y, (float)std::max(inner, 0.0), color.X, color.Y, color.Z, (float)outer});
	}
}

void zheEffects(ZheEffects &out)
{
	out.sprites.clear(); out.lines.clear();
	if (!TheParticleSystemManager || !W3DDisplay::m_3DScene) return;
	Lines lines;
	if (HostParticles *particles = dynamic_cast<HostParticles *>(TheParticleSystemManager)) particles->countFieldParticles();
	collectParticles(out, lines);
	collectLines(lines);
	collectPaths(lines);
	collectTracks(lines);
	s_decals.collect(lines);
	for (auto &l : lines) if (!l.second.indices.empty()) out.lines.push_back(std::move(l.second));
}

uint32_t zheTerrainVersion() { return TheHostApp.terrainVersion; }

uint32_t zheGroundVersion(int kind)
{
	if (!TheTerrainRenderObject) return 0;
	if (kind == ZHE_BRIDGES) return bridgeVersion();
	if (kind == ZHE_ROADS) return 1;
	uint32_t v = TheHostApp.terrainVersion;
	for (int fixed = 0; fixed < 2; ++fixed)
		if (const W3DScorch *marks = scorches(fixed != 0))
			for (const auto &s : marks->getAll()) v = v * 31 + (uint32_t)(int)s.location.X * 7 + (uint32_t)(int)s.location.Y;
	return v;
}

void zheGround(int kind, std::vector<ZheGeometry> &out)
{
	out.clear();
	if (!TheTerrainRenderObject) return;
	if (kind == ZHE_ROADS) roads(out);
	else if (kind == ZHE_SCORCHES) scorchMarks(out);
	else if (kind == ZHE_BRIDGES) bridges(out);
}
