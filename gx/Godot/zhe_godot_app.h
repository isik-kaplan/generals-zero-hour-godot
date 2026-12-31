// SPDX-License-Identifier: GPL-3.0-or-later
// The ZeroHourApp class: the whole game on its own thread. Part of zhe_godot.cpp.
#include "zhe_app.h"
#include "zhe_replay.h"
#include "zhe_stats.h"
#include <atomic>
#if defined(__linux__)
#include <fcntl.h>
#endif
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <set>
#include <thread>

class ZeroHourApp : public RefCounted
{
	GDCLASS(ZeroHourApp, RefCounted)

	enum { CHUNK = 32 };
	std::thread m_thread;
	std::mutex m_lock;
	std::condition_variable m_taken;
	Dictionary m_frame; // finished and not taken yet
	bool m_waiting = false, m_stop = false;
	std::atomic<bool> m_running{false};
	String m_error;
	// Only for the engine's thread:
	Ref<ZeroHour> m_engine;
	uint32_t m_skyMap = 0;
	std::set<std::string> m_textures;
	std::set<int> m_meshes;
	std::set<std::string> m_cursors;
	uint32_t m_map = 0;
	unsigned m_barColors = 0;
	int64_t m_ground[3] = {-1, -1, -1};
	ZheFog m_fog;
	bool m_missedStep = false;
	bool m_snows = false;
	bool m_waterMoves = true; // the last picture had moving water, or there was none yet on this map
	double m_lastFrame = 0;

	static void _bind_methods()
	{
		ClassDB::bind_method(D_METHOD("start", "options"), &ZeroHourApp::start);
		ClassDB::bind_method(D_METHOD("take"), &ZeroHourApp::take);
		ClassDB::bind_method(D_METHOD("input", "kind", "x", "y", "code", "down", "twice"), &ZeroHourApp::input);
		ClassDB::bind_method(D_METHOD("bar_text", "text"), &ZeroHourApp::bar_text);
		ClassDB::bind_method(D_METHOD("set_bar", "text", "side"), &ZeroHourApp::set_bar);
		ClassDB::bind_method(D_METHOD("keys_text", "text"), &ZeroHourApp::keys_text);
		ClassDB::bind_method(D_METHOD("set_keys", "text"), &ZeroHourApp::set_keys);
		ClassDB::bind_method(D_METHOD("set_key_names", "names"), &ZeroHourApp::set_key_names);
		ClassDB::bind_method(D_METHOD("key_name", "code"), &ZeroHourApp::key_name);
		ClassDB::bind_method(D_METHOD("key_list"), &ZeroHourApp::key_list);
		ClassDB::bind_method(D_METHOD("is_running"), &ZeroHourApp::is_running);
		ClassDB::bind_method(D_METHOD("error"), &ZeroHourApp::error);
		ClassDB::bind_method(D_METHOD("quit"), &ZeroHourApp::quit);
		ClassDB::bind_method(D_METHOD("still_hosting"), &ZeroHourApp::still_hosting);
		ClassDB::bind_method(D_METHOD("online"), &ZeroHourApp::online);
		ClassDB::bind_method(D_METHOD("replay_parts", "file"), &ZeroHourApp::replay_parts);
		ClassDB::bind_method(D_METHOD("account", "state", "name", "uploads", "message"), &ZeroHourApp::account);
		ClassDB::bind_method(D_METHOD("ticket", "bytes"), &ZeroHourApp::ticket);
		ClassDB::bind_method(D_METHOD("swap_folders", "one", "other"), &ZeroHourApp::swap_folders);
	}

	void need(const std::string &file, Dictionary &out)
	{
		if (file.empty() || !m_textures.insert(file).second) return;
		std::vector<uint8_t> data; bool dds = false;
		Ref<Image> image;
		if (zheReadTexture(file, data, dds))
		{
			image.instantiate();
			const PackedByteArray bytes = ZeroHour::packed<PackedByteArray>(data);
			if ((dds ? image->load_dds_from_buffer(bytes) : image->load_tga_from_buffer(bytes)) != OK) image.unref();
			else if (!image->has_mipmaps() && !image->is_compressed()) image->generate_mipmaps();
		}
		out[String::utf8(file.c_str())] = image; // null when it cannot be read
	}

	Array chunks(const std::vector<Vector2i> &cells)
	{
		Array out;
		for (const Vector2i &c : cells) { Dictionary d; d["cell"] = c; d["mesh"] = m_engine->ground_piece(c.x, c.y, CHUNK); out.push_back(d); }
		return out;
	}

	void new_map(Dictionary &out, Dictionary &textures)
	{
		const Dictionary t = m_engine->terrain();
		std::vector<Vector2i> cells;
		for (int y = 0; y < (int)t["height"] - 1; y += CHUNK) for (int x = 0; x < (int)t["width"] - 1; x += CHUNK) cells.push_back(Vector2i(x, y));
		out["ground_layers"] = m_engine->ground_layers();
		out["chunks"] = chunks(cells);
		out["water"] = m_engine->water();
		m_waterMoves = true;
		const double cell = t["cell_size"]; const int border = t["border"];
		out["land"] = Vector2(((int)t["width"] - 1 - 2 * border) * cell, ((int)t["height"] - 1 - 2 * border) * cell);
		ZheWaterLook w; zheWaterLook(w);
		Dictionary look;
		look["texture"] = String(w.texture.c_str()); look["color"] = Vector3(w.color[0], w.color[1], w.color[2]); look["full_depth"] = w.fullDepth; look["opacity"] = w.opacity; look["additive"] = w.additive;
		for (const char *t : {w.texture.c_str(), "WaterSurfaceBubbles.tga", "Noise0000.tga", "wave256.tga"}) need(t, textures);
		out["water_look"] = look;
		std::vector<float> waves; zheWaves(waves);
		out["waves"] = ZeroHour::packed<PackedFloat32Array>(waves);
		ZheSnow s;
		m_snows = zheSnow(s);
		if (m_snows)
		{
			Dictionary snow;
			snow["texture"] = String(s.texture.c_str()); snow["box"] = s.box; snow["spacing"] = s.spacing; snow["velocity"] = s.velocity; snow["sway"] = Vector3(s.sway, s.swayX, s.swayY);
			snow["size"] = Vector3(s.size, s.least, s.most);
			need(s.texture, textures);
			out["snow"] = snow;
		}
		ZheLights l;
		out["lights"] = ZeroHour::lights(l); out["infantry"] = l.infantry;
		// Shadows of clouds and a pattern that hides the repeating ground textures
		out["clouds"] = String(l.clouds.c_str()); out["pattern"] = String(l.pattern.c_str());
		need(l.clouds, textures); need(l.pattern, textures);
		for (int64_t &g : m_ground) g = -1;
		m_fog.levels.clear();
	}

	// The circle on the ground that the camera can see.
	static void seen(const ZheCameraView &c, float &x, float &z, float &radius)
	{
		const float *m = c.transform;
		const float height = std::max(m[7], 20.0f);
		float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
		for (int i = 0; i < 4; ++i)
		{
			const float px = i & 1 ? c.right : c.left, py = i & 2 ? c.top : c.bottom;
			const float dx = m[0] * px + m[1] * py - m[2], dy = m[4] * px + m[5] * py - m[6], dz = m[8] * px + m[9] * py - m[10];
			const float flat = std::max(sqrtf(dx * dx + dz * dz), 0.0001f);
			const float along = std::min(dy < -0.001f ? height / -dy : 1e9f, 2500.0f / flat);
			x0 = std::min(x0, m[3] + dx * along); x1 = std::max(x1, m[3] + dx * along);
			z0 = std::min(z0, m[11] + dz * along); z1 = std::max(z1, m[11] + dz * along);
		}
		x = (x0 + x1) / 2; z = (z0 + z1) / 2; radius = sqrtf((x1 - x0) * (x1 - x0) + (z1 - z0) * (z1 - z0)) / 2 + 100;
	}

	void world(const ZheAppFrame &f, Dictionary &d, Dictionary &textures)
	{
		float x, z, radius;
		seen(f.camera, x, z, radius);
		const double t = ZeroHour::now();
		ZheScene scene;
		zheWorld(x, z, radius, scene);
		const Dictionary lists = ZeroHour::scene_lists(scene, true);
		d["meshes"] = lists["meshes"]; d["matrices"] = lists["matrices"];
		const Array ids = Dictionary(lists["meshes"]).keys();
		Dictionary fresh;
		for (int64_t i = 0; i < ids.size(); ++i)
		{
			const int id = (int)ids[i], real = id < 0 ? -1 - id : id % ZeroHour::KIND;
			if (!m_meshes.insert(id).second) continue;
			const Dictionary mesh = m_engine->mesh(real);
			fresh[id] = mesh;
			const Array surfaces = mesh["surfaces"];
			for (int64_t s = 0; s < surfaces.size(); ++s)
			{
				const Array passes = Dictionary(surfaces[s])["passes"];
				for (int64_t p = 0; p < passes.size(); ++p) need_all(Dictionary(passes[p])["stages"], textures);
			}
		}
		d["new_meshes"] = fresh;
		const Dictionary effects = m_engine->effects();
		d["effects"] = effects;
		std::vector<float> flashes; zheFlashes(flashes);
		d["flashes"] = ZeroHour::packed<PackedFloat32Array>(flashes);
		// Moving water: heights as a picture, while they move and once more when they rest
		ZheMovingWater water;
		if (zheMovingWater(water) && (water.moving || m_waterMoves))
		{
			Dictionary w;
			w["shows"] = water.shows; w["heights"] = Image::create_from_data(water.perRow, (int)water.heights.size() / water.perRow, false, Image::FORMAT_RF, ZeroHour::packed<PackedFloat32Array>(water.heights).to_byte_array());
			w["first"] = Vector3(water.first[0], water.first[1], water.first[2]); w["along"] = Vector2(water.along[0], water.along[1]); w["across"] = Vector2(water.across[0], water.across[1]);
			d["moving_water"] = w;
			m_waterMoves = water.moving;
		}
		ZheScreen screen; zheScreen(screen);
		d["fade"] = screen.fade; d["fade_value"] = screen.fadeValue; d["gray"] = screen.gray; d["blur"] = screen.blur; d["blur_adds"] = screen.blurAdds; d["blur_scene"] = screen.blurScene; d["gray_color"] = Vector3(screen.grayColor[0], screen.grayColor[1], screen.grayColor[2]);
		ZheSky sky;
		if (zheSky(sky))
		{
			d["sky"] = sky.height;
			if (m_skyMap != f.map) // the mesh, once for every map
			{
				m_skyMap = f.map;
				const Dictionary mesh = m_engine->mesh(sky.mesh);
				Array files;
				const Array surfaces = mesh["surfaces"];
				for (int64_t s = 0; s < surfaces.size(); ++s)
				{
					std::string file = String(Dictionary(surfaces[s])["texture"]).utf8().get_data();
					for (const auto &t : sky.textures) if (String(t.first.c_str()).nocasecmp_to(file.c_str()) == 0) { file = t.second; break; }
					files.push_back(String(file.c_str()));
					need(file, textures);
				}
				d["sky_mesh"] = mesh["mesh"]; d["sky_textures"] = files;
			}
		}
		for (const char *kind : {"sprites", "lines"}) need_all(effects[kind], textures);
		const Array changed = m_engine->terrain_changes(CHUNK);
		if (!changed.is_empty())
		{
			std::vector<Vector2i> cells;
			for (int64_t i = 0; i < changed.size(); ++i) cells.push_back(changed[i]);
			d["chunks"] = chunks(cells);
		}
		Dictionary ground;
		for (int kind = 0; kind < 3; ++kind)
		{
			const int64_t version = m_engine->ground_version(kind);
			if (version == m_ground[kind]) continue;
			m_ground[kind] = version;
			const Array all = m_engine->ground(kind);
			need_all(all, textures);
			ground[kind] = all;
		}
		d["ground"] = ground;
		ZheFog fog;
		if (zheFog(fog) && fog.levels != m_fog.levels)
		{
			m_fog = fog;
			d["fog"] = Image::create_from_data(fog.width, fog.height, false, Image::FORMAT_R8, ZeroHour::packed<PackedByteArray>(fog.levels));
			d["fog_size"] = Vector2(fog.width * fog.cellSize, fog.height * fog.cellSize);
			d["fog_border"] = fog.cellSize;
		}
		d["scene_ms"] = ZeroHour::now() - t;
	}
	void need_all(const Array &all, Dictionary &textures)
	{
		for (int64_t i = 0; i < all.size(); ++i) need(String(Dictionary(all[i])["texture"]).utf8().get_data(), textures);
	}

	void publish(ZheAppFrame &f)
	{
		Dictionary d;
		bool waiting;
		{
			std::unique_lock<std::mutex> lock(m_lock);
			// A slow picture must not slow the game down, so a match goes on after one step.
			m_taken.wait_for(lock, std::chrono::milliseconds(f.world ? 30 : 250), [&] { return !m_waiting || m_stop; });
			if (m_stop) { zheStopRecording(); std::_Exit(0); } // the player closed the window, maybe during a match
			waiting = m_waiting; // nobody looks: only what must not get lost is added
			if (waiting) d = m_frame; // stays locked out of take() because of m_waiting = false below
			if (waiting) m_waiting = false;
		}
		Dictionary textures = d.get("textures", Dictionary()), images = d.get("images", Dictionary());
		Array dropped = d.get("dropped", Array());
		for (ZheUiImage &i : f.images) images[i.id] = Image::create_from_data(i.width, i.height, false, Image::FORMAT_RGBA8, ZeroHour::packed<PackedByteArray>(i.rgba));
		for (uint32_t id : f.dropped) { dropped.push_back(id); images.erase(id); }
		if (f.world && f.map != m_map) // what belongs to the map before is given back; what is needed again is sent again
		{
			m_textures.clear(); m_meshes.clear(); m_skyMap = decltype(m_skyMap)();
			textures.clear(); d.erase("meshes"); d["forget"] = true; // a picture nobody took is of the old map
		}
		if (m_barColors != zheBarColors()) // the bar's pictures are sent again in their new colours
		{
			m_barColors = zheBarColors();
			for (auto it = m_textures.begin(); it != m_textures.end();) it = String(it->c_str()).to_lower().begins_with("sbar") ? m_textures.erase(it) : std::next(it);
		}
		Array ui;
		for (const ZheUiBatch &b : f.ui)
		{
			if (b.indices.empty()) continue;
			need(b.texture, textures);
			const int64_t n = (int64_t)b.vertices.size();
			PackedVector2Array points, uvs; PackedColorArray colors; points.resize(n); uvs.resize(n); colors.resize(n);
			Vector2 *p = points.ptrw(), *u = uvs.ptrw(); Color *c = colors.ptrw();
			for (int64_t i = 0; i < n; ++i)
			{
				const ZheUiVertex &v = b.vertices[i];
				p[i] = Vector2(v.x, v.y); u[i] = Vector2(v.u, v.v);
				c[i] = Color((v.argb >> 16 & 255) / 255.0f, (v.argb >> 8 & 255) / 255.0f, (v.argb & 255) / 255.0f, (v.argb >> 24) / 255.0f);
			}
			Array e;
			e.push_back(b.pixels ? Variant((int64_t)b.pixels) : Variant(String::utf8(b.texture.c_str())));
			e.push_back(b.blend + (b.gray ? 3 : 0)); e.push_back(ZeroHour::packed<PackedInt32Array>(b.indices)); e.push_back(points); e.push_back(colors); e.push_back(uvs);
			ui.push_back(e);
		}
		d["ui"] = ui; d["images"] = images; d["dropped"] = dropped;
		if (f.world && f.map != m_map)
		{
			m_map = f.map;
			new_map(d, textures); d["new_map"] = true;
		}
		m_missedStep = m_missedStep || f.step;
		if (f.world && m_missedStep && !waiting) { world(f, d, textures); m_missedStep = false; }
		d["textures"] = textures;
		d["world"] = f.world; d["phase"] = f.phase; d["cursor"] = String::utf8(f.cursor.c_str()); d["typing"] = f.typing; d["menu"] = f.menu; if (f.barPage) d["bar_page"] = true; d["sun_shadows"] = f.sunShadows; d["brightness"] = f.brightness; d["sounds"] = f.sounds; d["frame"] = f.step30;
		if (!f.screenshot.empty()) d["screenshot"] = String::utf8(f.screenshot.c_str());
		if (!f.cursor.empty() && m_cursors.insert(f.cursor).second) d["cursor_file"] = m_engine->read_file(String::utf8(("Data/Cursors/" + f.cursor + ".ani").c_str()));
		if (m_snows) d["snow_time"] = zheSnowTime();
		if (f.camera.valid)
		{
			const float *m = f.camera.transform;
			d["camera"] = Transform3D(Basis(m[0], m[1], m[2], m[4], m[5], m[6], m[8], m[9], m[10]), Vector3(m[3], m[7], m[11]));
			d["view"] = Vector4(f.camera.left, f.camera.right, f.camera.bottom, f.camera.top);
		}
		const double t = ZeroHour::now();
		d["engine_ms"] = t - m_lastFrame; // includes the wait for the previous picture to be taken
		m_lastFrame = t;
		std::lock_guard<std::mutex> lock(m_lock);
		m_frame = d; m_waiting = true;
	}

public:
	~ZeroHourApp() override { if (m_thread.joinable()) m_thread.detach(); }

	// options: game_dir, base_dir, user_dir, width, height, fps, args
	void start(const Dictionary &o)
	{
		if (m_running || m_thread.joinable()) return;
		const auto text = [&](const char *key) { return std::string(String(o.get(key, "")).utf8().get_data()); };
		ZheAppOptions a;
		a.gameDir = text("game_dir"); a.baseDir = text("base_dir"); a.userDir = text("user_dir"); a.oldOptions = text("old_options"); a.ownBar = text("own_bar"); a.server = text("server"); a.room = text("room");
		a.width = o.get("width", 1600); a.height = o.get("height", 900); a.fps = o.get("fps", 60); a.sound = o.get("sound", 0);
		const PackedStringArray args = o.get("args", PackedStringArray());
		for (int64_t i = 0; i < args.size(); ++i) a.args.push_back(args[i].utf8().get_data());
		const Dictionary agreed = o.get("agreed", Dictionary()); // for tests
		if (!agreed.is_empty())
			a.agreed = {String(agreed["map"]).utf8().get_data(), (int)agreed["seat"], (int)agreed["people"], (int)agreed["computers"], (int)agreed["seed"], (int)agreed["loss"]};
		m_engine.instantiate();
		m_running = true;
		m_thread = std::thread([this, a] {
			std::string error;
			if (!zheRunApp(a, [this](ZheAppFrame &f) { publish(f); }, error)) { std::lock_guard<std::mutex> lock(m_lock); m_error = String::utf8(error.c_str()); }
			m_running = false;
		});
	}
	// The newest picture, or an empty dictionary when there is no new one.
	Dictionary take()
	{
		std::lock_guard<std::mutex> lock(m_lock);
		if (!m_waiting) return Dictionary();
		m_waiting = false;
		m_taken.notify_one();
		const Dictionary out = m_frame;
		m_frame = Dictionary();
		return out;
	}
	// kind: 0 move, 1 button, 2 wheel, 3 key, 4 character, 5 focus, 6 quit, 8 online lobby. See zhe_app.h.
	void input(int kind, int x, int y, int code, bool down, bool twice) { ZheInput i; i.kind = kind; i.x = x; i.y = y; i.code = code; i.down = down; i.twice = twice; zheInput(i); }
	String bar_text(const String &text) { return String(zheBarText(text.utf8().get_data()).c_str()); }
	void set_bar(const String &text, int side) { zheSetBar(text.utf8().get_data(), side); }
	// The player's keys, see KeySettings.h and zhe_app.h.
	String keys_text(const String &text) { return String(zheKeysText(text.utf8().get_data()).c_str()); }
	void set_keys(const String &text) { zheSetKeys(text.utf8().get_data()); }
	void set_key_names(const PackedStringArray &names)
	{
		std::vector<std::wstring> all;
		for (int64_t i = 0; i < names.size() && i < 256; ++i) all.push_back(names[i].wide_string().get_data());
		zheSetKeyNames(all);
	}
	String key_name(int code) { return String(zheKeyName(code).c_str()); }
	Array key_list()
	{
		Array all;
		for (const ZheKeyEntry &e : zheKeyList())
		{
			Dictionary d; PackedInt32Array sets;
			for (int s : e.sets) sets.push_back(s);
			d["name"] = String(e.name.c_str()); d["text"] = String(e.text.c_str()); d["own"] = String(e.own.c_str()); d["where"] = e.where; d["held"] = e.held; d["fixed"] = e.fixed;
			d["power"] = e.power; d["armies"] = e.armies; d["sets"] = sets;
			all.push_back(d);
		}
		return all;
	}
	bool is_running() const { return m_running; }
	bool still_hosting() { return zheStillHosting(); }
	// For the player's account, see ZheOnline.
	Dictionary online()
	{
		const ZheOnline o = zheOnline();
		Dictionary d;
		d["wish"] = o.wish; d["connection"] = String(o.connection.c_str()); d["known"] = o.known; d["playing"] = o.playing;
		if (!o.key.empty()) { d["key"] = String(o.key.c_str()); d["report"] = String::utf8(o.report.c_str()); d["ended"] = o.ended; d["replay"] = String::utf8(o.replay.c_str()); }
		return d;
	}
	// A replay as the website wants it: without what players saw, and that of the first player in it (its own recording holds one) by itself.
	Array replay_parts(const String &file)
	{
		ZheBytes all, replay; Array parts;
		if (zheReadFile(file.utf8().get_data(), 64u << 20, all) && !zheSetReplayViews(all, {}, replay)) replay = all;
		const std::vector<ZheReplayView> views = zheReplayViews(all);
		parts.push_back(ZeroHour::packed<PackedByteArray>(replay)); parts.push_back(ZeroHour::packed<PackedByteArray>(views.empty() ? ZheBytes() : views[0].data));
		return parts;
	}
	void account(int state, const String &name, int uploads, const String &message) { zheAccount(state, name.utf8().get_data(), uploads, message.utf8().get_data()); }
	void ticket(const PackedByteArray &bytes) { zheTicket(std::vector<uint8_t>(bytes.ptr(), bytes.ptr() + bytes.size())); }
	// For updates: two folders change places in one step, so that the program is whole even if the power fails. False where the system cannot.
	bool swap_folders(const String &one, const String &other)
	{
		const CharString a = one.utf8(), b = other.utf8();
#if defined(__APPLE__)
		return renamex_np(a.get_data(), b.get_data(), RENAME_SWAP) == 0;
#elif defined(__linux__)
		return renameat2(AT_FDCWD, a.get_data(), AT_FDCWD, b.get_data(), RENAME_EXCHANGE) == 0;
#else
		return false;
#endif
	}
	String error() { std::lock_guard<std::mutex> lock(m_lock); return m_error; }
	// Ends the whole program at the engine's next picture. Waits for that, so that Godot does not end it while a replay is written.
	void quit()
	{
		{ std::lock_guard<std::mutex> lock(m_lock); m_stop = true; }
		m_taken.notify_one();
		for (int i = 0; m_running && i < 300; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
};
