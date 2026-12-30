// SPDX-License-Identifier: GPL-3.0-or-later
// The ZeroHour class that Godot scripts use.
#include "zhe_api.h"

#include <algorithm>
#include <chrono>
#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <map>
#include <set>
#include <string>

using namespace godot;

class ZeroHour : public RefCounted
{
	GDCLASS(ZeroHour, RefCounted)

	ZheScene m_scene;
	ZheEffects m_effects;
	std::set<int> m_layers; // that were given to the program
	ZheTerrain m_terrain;
	uint32_t m_terrainVersion = 0;
	double m_stepMs = 0, m_sceneMs = 0;

	static void _bind_methods()
	{
		ClassDB::bind_method(D_METHOD("start", "options"), &ZeroHour::start);
		ClassDB::bind_method(D_METHOD("tick"), &ZeroHour::tick);
		ClassDB::bind_method(D_METHOD("player"), &ZeroHour::player);
		ClassDB::bind_method(D_METHOD("objects"), &ZeroHour::objects);
		ClassDB::bind_method(D_METHOD("buttons", "object"), &ZeroHour::buttons);
		ClassDB::bind_method(D_METHOD("select", "ids"), &ZeroHour::select);
		ClassDB::bind_method(D_METHOD("move", "x", "z"), &ZeroHour::move);
		ClassDB::bind_method(D_METHOD("attack_move", "x", "z"), &ZeroHour::attack_move);
		ClassDB::bind_method(D_METHOD("attack", "object"), &ZeroHour::attack);
		ClassDB::bind_method(D_METHOD("stop"), &ZeroHour::stop);
		ClassDB::bind_method(D_METHOD("sell"), &ZeroHour::sell);
		ClassDB::bind_method(D_METHOD("rally", "building", "x", "z"), &ZeroHour::rally);
		ClassDB::bind_method(D_METHOD("produce", "thing"), &ZeroHour::produce);
		ClassDB::bind_method(D_METHOD("upgrade", "object", "id"), &ZeroHour::upgrade);
		ClassDB::bind_method(D_METHOD("can_place", "builder", "thing", "x", "z", "angle"), &ZeroHour::can_place);
		ClassDB::bind_method(D_METHOD("construct", "thing", "x", "z", "angle"), &ZeroHour::construct);
		ClassDB::bind_method(D_METHOD("frame"), &ZeroHour::frame);
		ClassDB::bind_method(D_METHOD("checksum"), &ZeroHour::checksum);
		ClassDB::bind_method(D_METHOD("timings"), &ZeroHour::timings);
		ClassDB::bind_method(D_METHOD("scene", "milliseconds", "x", "z", "radius"), &ZeroHour::scene);
		ClassDB::bind_method(D_METHOD("mesh", "id"), &ZeroHour::mesh);
		ClassDB::bind_method(D_METHOD("terrain"), &ZeroHour::terrain);
		ClassDB::bind_method(D_METHOD("effects"), &ZeroHour::effects);
		ClassDB::bind_method(D_METHOD("ground_version", "kind"), &ZeroHour::ground_version);
		ClassDB::bind_method(D_METHOD("ground", "kind"), &ZeroHour::ground);
		ClassDB::bind_method(D_METHOD("terrain_mesh", "cell_x", "cell_y", "cells"), &ZeroHour::terrain_mesh);
		ClassDB::bind_method(D_METHOD("terrain_changes", "cells"), &ZeroHour::terrain_changes);
		ClassDB::bind_method(D_METHOD("terrain_image", "cell_x", "cell_y", "cells", "pixels_per_cell"), &ZeroHour::terrain_image);
		ClassDB::bind_method(D_METHOD("ground_layers"), &ZeroHour::ground_layers);
		ClassDB::bind_method(D_METHOD("ground_piece", "cell_x", "cell_y", "cells"), &ZeroHour::ground_piece);
		ClassDB::bind_method(D_METHOD("map_lights"), &ZeroHour::map_lights);
		ClassDB::bind_method(D_METHOD("water"), &ZeroHour::water);
		ClassDB::bind_method(D_METHOD("read_file", "name"), &ZeroHour::read_file);
	}

	friend class ZeroHourApp;
	static double now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

	template <class T, class S> static T packed(const std::vector<S> &v)
	{
		T out; out.resize((int64_t)v.size());
		if (!v.empty()) memcpy(out.ptrw(), v.data(), v.size() * sizeof(S));
		return out;
	}

public:
	// options: game_dir, base_dir, user_dir, map, humans, computers, slot, seed, relay (host:port), token (hex).
	// Returns an empty string on success, otherwise what went wrong.
	String start(const Dictionary &o)
	{
		const auto text = [&](const char *key) { return std::string(String(o.get(key, "")).utf8().get_data()); };
		ZheMatch m;
		m.gameDir = text("game_dir"); m.baseDir = text("base_dir"); m.userDir = text("user_dir"); m.map = text("map");
		m.humans = o.get("humans", 0); m.computers = o.get("computers", 2); m.localSlot = o.get("slot", 0); m.seed = o.get("seed", 1);
		const std::string relay = text("relay");
		const size_t colon = relay.rfind(':');
		if (colon != std::string::npos) { m.relayHost = relay.substr(0, colon); m.relayPort = relay.substr(colon + 1); m.token = strtoull(text("token").c_str(), nullptr, 16); }
		char error[512] = "";
		if (zheStart(m, error, sizeof error)) return "";
		return String::utf8(error[0] ? error : "unknown error");
	}
	// Turns that were run: usually 1, 0 while waiting, -1 when the match is over.
	int tick() { const double t = now(); const int ran = zheTick(); m_stepMs = now() - t; return ran; }

	Dictionary player() const
	{
		Dictionary d; ZhePlayer p;
		if (!zhePlayer(p)) return d;
		d["slot"] = p.slot; d["money"] = p.money; d["power_made"] = p.powerMade; d["power_used"] = p.powerUsed; d["side"] = String::utf8(p.side);
		return d;
	}
	Array objects() const
	{
		Array out; std::vector<ZheObject> all; zheObjects(all);
		for (const ZheObject &o : all)
		{
			Dictionary d;
			d["id"] = (int64_t)o.id; d["slot"] = o.slot; d["own"] = o.own; d["can_move"] = o.canMove; d["can_produce"] = o.canProduce; d["can_build"] = o.canBuild; d["building"] = o.building;
			d["position"] = Vector3(o.x, o.y, o.z); d["radius"] = o.radius; d["health"] = o.health; d["max_health"] = o.maxHealth;
			out.push_back(d);
		}
		return out;
	}
	Array buttons(int64_t object) const
	{
		Array out; std::vector<ZheButton> all; zheButtons((uint32_t)object, all);
		for (const ZheButton &b : all)
		{
			Dictionary d; d["slot"] = b.slot; d["kind"] = b.kind; d["thing"] = b.thing; d["cost"] = b.cost; d["available"] = b.available;
			d["name"] = String::utf8(b.name); d["label"] = String::utf8(b.label); out.push_back(d);
		}
		return out;
	}
	bool select(const PackedInt64Array &ids) { std::vector<uint32_t> v; for (int64_t i = 0; i < ids.size(); ++i) v.push_back((uint32_t)ids[i]); return zheSelect(v); }
	bool move(double x, double z) { return zheMove((float)x, (float)z); }
	bool attack_move(double x, double z) { return zheAttackMove((float)x, (float)z); }
	bool attack(int64_t object) { return zheAttack((uint32_t)object); }
	bool stop() { return zheStop(); }
	bool sell() { return zheSell(); }
	bool rally(int64_t building, double x, double z) { return zheRally((uint32_t)building, (float)x, (float)z); }
	bool produce(int thing) { return zheProduce(thing); }
	bool upgrade(int64_t object, int id) { return zheUpgrade((uint32_t)object, id); }
	bool can_place(int64_t builder, int thing, double x, double z, double angle) { return zheCanPlace((uint32_t)builder, thing, (float)x, (float)z, (float)angle); }
	bool construct(int thing, double x, double z, double angle) { return zheConstruct(thing, (float)x, (float)z, (float)angle); }
	int64_t frame() const { return zheFrame(); }
	int64_t checksum() const { return zheChecksum(); }
	Vector2 timings() const { return Vector2((float)m_stepMs, (float)m_sceneMs); }

	// Everything visible: "meshes" is {mesh id: MultiMesh buffer with colour and custom data}, "matrices" is 3 pixels of 4 floats
	// per matrix. Custom data: first matrix now, first matrix in the previous scene or -1, opacity.
	Dictionary scene(double milliseconds, double x, double z, double radius)
	{
		const double t = now();
		zheScene((float)milliseconds, (float)x, (float)z, (float)radius, m_scene);
		const Dictionary out = scene_lists(m_scene);
		m_sceneMs = now() - t;
		return out;
	}
	// fade: parts that are partly see-through are listed under -1 - mesh id, other kinds (ZheKind) under mesh id + kind * KIND.
	enum { KIND = 1 << 24 };
	static Dictionary scene_lists(const ZheScene &scene, bool fade = false)
	{
		std::map<int, std::vector<float>> groups;
		for (const ZheInstance &i : scene.instances)
		{
			std::vector<float> &g = groups[!fade ? i.mesh : i.kind ? i.mesh + i.kind * KIND : i.opacity < 0.99f ? -1 - i.mesh : i.mesh];
			g.insert(g.end(), {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, ((i.color >> 16) & 255) / 255.0f, ((i.color >> 8) & 255) / 255.0f, (i.color & 255) / 255.0f, i.opacity + (i.infantry ? 2.0f : 0.0f),
				(float)i.now, (float)i.before, (float)i.slide, (float)i.tint});
		}
		Dictionary meshes, out;
		for (const auto &g : groups) meshes[g.first] = packed<PackedFloat32Array>(g.second);
		out["meshes"] = meshes;
		out["matrices"] = packed<PackedFloat32Array>(scene.matrices);
		return out;
	}

	static Ref<ArrayMesh> build(const ZheGeometry &g)
	{
		const int64_t n = (int64_t)g.positions.size() / 3;
		PackedVector3Array positions, normals; PackedVector2Array uvs; positions.resize(n); normals.resize(n); uvs.resize(n);
		memcpy(uvs.ptrw(), g.uvs.data(), g.uvs.size() * sizeof(float));
		for (int64_t i = 0; i < n; ++i) { positions[i] = Vector3(g.positions[i * 3], g.positions[i * 3 + 1], g.positions[i * 3 + 2]); normals[i] = g.normals.empty() ? Vector3(0, 1, 0) : Vector3(g.normals[i * 3], g.normals[i * 3 + 1], g.normals[i * 3 + 2]); }
		Array arrays; arrays.resize(Mesh::ARRAY_MAX);
		arrays[Mesh::ARRAY_VERTEX] = positions; arrays[Mesh::ARRAY_NORMAL] = normals; arrays[Mesh::ARRAY_TEX_UV] = uvs; arrays[Mesh::ARRAY_INDEX] = packed<PackedInt32Array>(g.indices);
		int64_t flags = 0;
		if (!g.colors.empty())
		{
			PackedColorArray colors; colors.resize(n);
			for (int64_t i = 0; i < n; ++i) colors[i] = Color(g.colors[i * 4], g.colors[i * 4 + 1], g.colors[i * 4 + 2], g.colors[i * 4 + 3]);
			arrays[Mesh::ARRAY_COLOR] = colors;
		}
		if (!g.sides.empty())
		{
			arrays[Mesh::ARRAY_CUSTOM0] = packed<PackedFloat32Array>(g.sides);
			flags = (int64_t)Mesh::ARRAY_CUSTOM_RGBA_FLOAT << Mesh::ARRAY_FORMAT_CUSTOM0_SHIFT;
		}
		Ref<ArrayMesh> mesh; mesh.instantiate();
		mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays, Array(), Dictionary(), BitField<Mesh::ArrayFormat>(flags));
		return mesh;
	}
	static Array list(const std::vector<ZheGeometry> &all)
	{
		Array out;
		for (const ZheGeometry &g : all)
		{
			if (g.indices.empty()) continue;
			Dictionary d; d["texture"] = String::utf8(g.texture.c_str()); d["blend"] = g.blend; d["mesh"] = build(g); out.push_back(d);
		}
		return out;
	}

	// The picture for a layer of the sorted particles: all have one size.
	static Ref<Image> layer_image(const std::string &file)
	{
		std::vector<uint8_t> data; bool dds = false;
		Ref<Image> image; image.instantiate();
		const bool read = zheReadTexture(file, data, dds);
		const PackedByteArray bytes = packed<PackedByteArray>(data);
		if (!read || (dds ? image->load_dds_from_buffer(bytes) : image->load_tga_from_buffer(bytes)) != OK || image->is_empty() || (image->is_compressed() && image->decompress() != OK))
		{
			printf("texture missing: %s\n", file.c_str());
			return Image::create(256, 256, true, Image::FORMAT_RGBA8); // nothing to see
		}
		image->clear_mipmaps();
		image->convert(Image::FORMAT_RGBA8);
		if (image->get_width() != 256 || image->get_height() != 256) image->resize(256, 256, Image::INTERPOLATE_BILINEAR);
		image->generate_mipmaps();
		return image;
	}

	// Call after scene. {sprites: [{texture, blend, flat, buffer: MultiMesh buffer}], lines: [{texture, blend, mesh}], layers: {number: Image}, each only once}
	// The transform columns hold: previous position, (size, previous size, angle), (layer, 1 if it adds), position.
	Dictionary effects()
	{
		zheEffects(m_effects);
		Array sprites;
		Dictionary layers;
		for (const ZheSprites &b : m_effects.sprites)
		{
			for (const auto &l : b.layers) if (m_layers.insert(l.first).second) layers[l.first] = layer_image(l.second);
			if (b.data.empty()) continue;
			PackedFloat32Array buffer; buffer.resize((int64_t)b.data.size());
			float *o = buffer.ptrw();
			for (size_t i = 0; i < b.data.size(); i += 16, o += 16)
			{
				const float *p = &b.data[i];
				const float v[16] = {p[4], p[3], p[9], p[0], p[5], p[7], p[10], p[1], p[6], p[8], 0, p[2], p[12], p[13], p[14], p[15]};
				memcpy(o, v, sizeof v);
			}
			Dictionary d; d["texture"] = String::utf8(b.texture.c_str()); d["blend"] = b.blend; d["flat"] = b.flat; d["buffer"] = buffer; sprites.push_back(d);
		}
		Dictionary out; out["sprites"] = sprites; out["layers"] = layers; out["lines"] = list(m_effects.lines);
		return out;
	}

	int64_t ground_version(int kind) const { return zheGroundVersion(kind); }
	// kind: 0 roads, 1 scorch marks, 2 bridges. [{texture, blend, mesh}]
	Array ground(int kind) { std::vector<ZheGeometry> all; zheGround(kind, all); return list(all); }

	// A piece of the ground as of the last terrain() or terrain_changes().
	Ref<ArrayMesh> terrain_mesh(int cellX, int cellY, int cells) const
	{
		const ZheTerrain &t = m_terrain;
		Ref<ArrayMesh> mesh; mesh.instantiate();
		const int nx = std::min(cells, t.width - 1 - cellX), ny = std::min(cells, t.height - 1 - cellY);
		if (nx <= 0 || ny <= 0) return mesh;
		const auto at = [&](int x, int y) { return t.heights[(size_t)std::clamp(y, 0, t.height - 1) * t.width + std::clamp(x, 0, t.width - 1)]; };
		PackedVector3Array positions, normals; PackedVector2Array uvs; PackedInt32Array index;
		for (int y = cellY; y <= cellY + ny; ++y)
			for (int x = cellX; x <= cellX + nx; ++x)
			{
				positions.push_back(Vector3((x - t.border) * t.cellSize, at(x, y), -(y - t.border) * t.cellSize));
				normals.push_back(Vector3(at(x - 1, y) - at(x + 1, y), 2 * t.cellSize, at(x, y + 1) - at(x, y - 1)).normalized());
				uvs.push_back(Vector2((float)(x - cellX) / cells, 1.0f - (float)(y - cellY) / cells));
			}
		for (int y = 0; y < ny; ++y)
			for (int x = 0; x < nx; ++x)
			{
				const int i = y * (nx + 1) + x;
				for (int k : {i, i + nx + 1, i + 1, i + 1, i + nx + 1, i + nx + 2}) index.push_back(k);
			}
		Array arrays; arrays.resize(Mesh::ARRAY_MAX);
		arrays[Mesh::ARRAY_VERTEX] = positions; arrays[Mesh::ARRAY_NORMAL] = normals; arrays[Mesh::ARRAY_TEX_UV] = uvs; arrays[Mesh::ARRAY_INDEX] = index;
		mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
		return mesh;
	}
	// First cells of the pieces that must be made again, because building flattens the ground.
	Array terrain_changes(int cells)
	{
		Array out;
		if (m_terrainVersion == zheTerrainVersion()) return out;
		m_terrainVersion = zheTerrainVersion();
		ZheTerrain t;
		if (!zheTerrain(t)) return out;
		t.heights.swap(m_terrain.heights);
		for (int cy = 0; cy < t.height - 1; cy += cells)
			for (int cx = 0; cx < t.width - 1; cx += cells)
			{
				bool same = true;
				// One cell more on each side, for the slopes at the edge.
				const int x0 = std::max(cx - 1, 0), x1 = std::min(cx + cells + 1, t.width - 1);
				for (int y = std::max(cy - 1, 0); same && y <= std::min(cy + cells + 1, t.height - 1); ++y)
					same = memcmp(&t.heights[(size_t)y * t.width + x0], &m_terrain.heights[(size_t)y * t.width + x0], (x1 - x0 + 1) * sizeof(float)) == 0;
				if (!same) out.push_back(Vector2i(cx, cy));
			}
		return out;
	}

	template <class T> static Vector3 vector(const T &v) { return Vector3(v[0], v[1], v[2]); }
	// {name, skinned, mesh: ArrayMesh, surfaces: [{texture, mask, blend, two_sided, house, passes: [...]}]}
	// UV has the texture coordinates of the main layer, CUSTOM0 two more sets, CUSTOM1 the colours of the points.
	Dictionary mesh(int id)
	{
		Dictionary out; ZheMesh m;
		if (!zheMesh(id, m)) return out;
		Array arrays; arrays.resize(Mesh::ARRAY_MAX);
		const int64_t n = (int64_t)m.positions.size() / 3;
		PackedVector3Array positions, normals; PackedVector2Array uvs; positions.resize(n); normals.resize(n); uvs.resize(n);
		PackedVector2Array bones; bones.resize(m.skinned ? n : 0);
		for (int64_t i = 0; i < n; ++i)
		{
			positions[i] = Vector3(m.positions[i * 3], m.positions[i * 3 + 1], m.positions[i * 3 + 2]);
			normals[i] = Vector3(m.normals[i * 3], m.normals[i * 3 + 1], m.normals[i * 3 + 2]);
			uvs[i] = Vector2(m.uvs[i * 2], m.uvs[i * 2 + 1]);
			if (m.skinned) bones[i] = Vector2(m.bones[i], 0);
		}
		arrays[Mesh::ARRAY_VERTEX] = positions; arrays[Mesh::ARRAY_NORMAL] = normals; arrays[Mesh::ARRAY_TEX_UV] = uvs;
		if (m.skinned) arrays[Mesh::ARRAY_TEX_UV2] = bones;
		int64_t flags = 0;
		if (!m.moreUvs.empty()) { arrays[Mesh::ARRAY_CUSTOM0] = packed<PackedFloat32Array>(m.moreUvs); flags |= (int64_t)Mesh::ARRAY_CUSTOM_RGBA_FLOAT << Mesh::ARRAY_FORMAT_CUSTOM0_SHIFT; }
		if (!m.colors.empty()) { arrays[Mesh::ARRAY_CUSTOM1] = packed<PackedByteArray>(m.colors); flags |= (int64_t)Mesh::ARRAY_CUSTOM_RGBA8_UNORM << Mesh::ARRAY_FORMAT_CUSTOM1_SHIFT; }
		Ref<ArrayMesh> mesh; mesh.instantiate();
		Array surfaces;
		for (const ZheSurface &s : m.surfaces)
		{
			arrays[Mesh::ARRAY_INDEX] = packed<PackedInt32Array>(s.indices);
			mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays, Array(), Dictionary(), BitField<Mesh::ArrayFormat>(flags));
			Dictionary d; d["texture"] = String::utf8(s.texture); d["mask"] = String::utf8(s.mask); d["blend"] = s.blend; d["two_sided"] = s.twoSided; d["house"] = s.house;
			Array passes;
			for (const ZhePass &p : s.passes)
			{
				Dictionary e; Array stages;
				for (const ZheStage &t : p.stages)
				{
					Dictionary g; g["texture"] = String::utf8(t.texture); g["mapping"] = t.mapping; g["uvs"] = t.uvs; g["slides"] = t.slides; g["scale"] = Vector2(t.scale[0], t.scale[1]);
					stages.push_back(g);
				}
				e["stages"] = stages; e["src"] = p.src; e["dst"] = p.dst; e["gradient"] = p.gradient; e["detail_color"] = p.detailColor; e["detail_alpha"] = p.detailAlpha; e["alpha_test"] = p.alphaTest;
				e["lit"] = p.lit; e["ambient_from_mesh"] = p.ambientFromMesh; e["diffuse_from_mesh"] = p.diffuseFromMesh;
				e["ambient"] = vector(p.ambient); e["diffuse"] = vector(p.diffuse); e["emissive"] = vector(p.emissive); e["opacity"] = p.opacity;
				passes.push_back(e);
			}
			d["passes"] = passes;
			surfaces.push_back(d);
		}
		out["name"] = String::utf8(m.name); out["skinned"] = m.skinned; out["mesh"] = mesh; out["surfaces"] = surfaces;
		return out;
	}

	// The textures of the ground, of at most two sizes, and how many cells use them in which way.
	Dictionary ground_layers()
	{
		Dictionary out; ZheGroundLayers l;
		if (!zheGroundLayers(l)) return out;
		Array images;
		for (size_t i = 0; i < l.rgba.size(); ++i)
		{
			Ref<Image> image = Image::create_from_data(l.sizes[i], l.sizes[i], false, Image::FORMAT_RGBA8, packed<PackedByteArray>(l.rgba[i]));
			image->generate_mipmaps();
			images.push_back(image);
		}
		out["images"] = images; out["plain"] = l.plain; out["blended"] = l.blended; out["third"] = l.third; out["stretched"] = l.stretched; out["edges"] = l.edges;
		return out;
	}
	// A piece of the ground, after ground_layers(). UV, UV2, CUSTOM0.xy: coordinates in the three layers. CUSTOM1: their numbers. COLOR.rg: how much the second and third cover.
	Ref<ArrayMesh> ground_piece(int cellX, int cellY, int cells) const
	{
		Ref<ArrayMesh> mesh; mesh.instantiate();
		ZheGroundPiece g;
		if (!zheGroundPiece(cellX, cellY, cells, g)) return mesh;
		const int64_t n = (int64_t)g.positions.size() / 3;
		PackedVector3Array positions, normals; PackedVector2Array uvs, uvs2; PackedColorArray colors; PackedByteArray layers;
		positions.resize(n); normals.resize(n); uvs.resize(n); uvs2.resize(n); colors.resize(n); layers.resize(n * 4);
		for (int64_t i = 0; i < n; ++i)
		{
			positions[i] = vector(&g.positions[i * 3]); normals[i] = vector(&g.normals[i * 3]);
			uvs[i] = Vector2(g.uvs[0][i * 2], g.uvs[0][i * 2 + 1]); uvs2[i] = Vector2(g.uvs[1][i * 2], g.uvs[1][i * 2 + 1]);
			colors[i] = Color(g.blend[i * 2] / 255.0f, g.blend[i * 2 + 1] / 255.0f, 0, 1);
			for (int k = 0; k < 4; ++k) layers[i * 4 + k] = k < 3 ? g.layers[i * 3 + k] : 0;
		}
		Array arrays; arrays.resize(Mesh::ARRAY_MAX);
		arrays[Mesh::ARRAY_VERTEX] = positions; arrays[Mesh::ARRAY_NORMAL] = normals; arrays[Mesh::ARRAY_TEX_UV] = uvs; arrays[Mesh::ARRAY_TEX_UV2] = uvs2; arrays[Mesh::ARRAY_COLOR] = colors;
		arrays[Mesh::ARRAY_CUSTOM0] = packed<PackedFloat32Array>(g.uvs[2]); arrays[Mesh::ARRAY_CUSTOM1] = layers; arrays[Mesh::ARRAY_INDEX] = packed<PackedInt32Array>(g.indices);
		mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays, Array(), Dictionary(), BitField<Mesh::ArrayFormat>((int64_t)Mesh::ARRAY_CUSTOM_RG_FLOAT << Mesh::ARRAY_FORMAT_CUSTOM0_SHIFT | (int64_t)Mesh::ARRAY_CUSTOM_RGBA8_UNORM << Mesh::ARRAY_FORMAT_CUSTOM1_SHIFT));
		return mesh;
	}
	// The light of the map, for the ground and for objects: ambient, then colour and direction of three lamps, then what a shadow leaves. infantry: times the lamps.
	static Array lights(ZheLights &l)
	{
		zheLights(l);
		Array out;
		for (int set = 0; set < 2; ++set)
		{
			Array s; s.push_back(vector(l.ambient[set]));
			for (const ZheLight &i : l.lights[set]) { s.push_back(vector(i.color)); s.push_back(vector(i.direction)); }
			s.push_back(vector(l.shadow));
			out.push_back(s);
		}
		return out;
	}
	Array map_lights() { ZheLights l; return lights(l); }

	Dictionary terrain()
	{
		Dictionary out; ZheTerrain &t = m_terrain;
		if (!zheTerrain(t)) return out;
		m_terrainVersion = zheTerrainVersion();
		out["width"] = t.width; out["height"] = t.height; out["border"] = t.border; out["cell_size"] = t.cellSize; out["heights"] = packed<PackedFloat32Array>(t.heights);
		return out;
	}

	// A square of cells. Row 0 of the image is the far (highest y) side.
	Ref<Image> terrain_image(int cellX, int cellY, int cells, int pixels)
	{
		PackedByteArray data; data.resize((int64_t)cells * pixels * cells * pixels * 3); data.fill(0);
		uint8_t *out = data.ptrw();
		std::vector<uint8_t> tile((size_t)pixels * pixels * 3);
		const size_t stride = (size_t)cells * pixels * 3;
		for (int y = 0; y < cells; ++y)
			for (int x = 0; x < cells; ++x)
				if (zheTerrainPixels(cellX + x, cellY + y, pixels, tile.data()))
					for (int row = 0; row < pixels; ++row)
						memcpy(out + ((size_t)(cells - 1 - y) * pixels + row) * stride + (size_t)x * pixels * 3, &tile[(size_t)row * pixels * 3], (size_t)pixels * 3);
		return Image::create_from_data(cells * pixels, cells * pixels, false, Image::FORMAT_RGB8, data);
	}

	// [{level, points: PackedVector2Array of x and z}]
	Array water()
	{
		Array out; std::vector<ZheWater> all; zheWater(all);
		for (const ZheWater &w : all)
		{
			PackedVector2Array points;
			for (size_t i = 0; i + 1 < w.points.size(); i += 2) points.push_back(Vector2(w.points[i], w.points[i + 1]));
			Dictionary d; d["level"] = w.level; d["points"] = points; out.push_back(d);
		}
		return out;
	}

	PackedByteArray read_file(const String &name)
	{
		std::vector<uint8_t> data;
		if (!zheReadFile(name.utf8().get_data(), data)) return PackedByteArray();
		return packed<PackedByteArray>(data);
	}
};

#include "zhe_godot_app.h"

static void initialize(ModuleInitializationLevel level) { if (level == MODULE_INITIALIZATION_LEVEL_SCENE) { GDREGISTER_CLASS(ZeroHour); GDREGISTER_CLASS(ZeroHourApp); } }
static void uninitialize(ModuleInitializationLevel) {}

extern "C" GDExtensionBool GDE_EXPORT zhe_library_init(GDExtensionInterfaceGetProcAddress get, GDExtensionClassLibraryPtr library, GDExtensionInitialization *init)
{
	GDExtensionBinding::InitObject object(get, library, init);
	object.register_initializer(initialize);
	object.register_terminator(uninitialize);
	object.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);
	return object.init();
}
