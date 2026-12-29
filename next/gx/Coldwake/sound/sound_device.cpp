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

// Files and loudspeakers, with miniaudio and FFmpeg.

#include "Lib/BaseType.h"
#define MINIAUDIO_IMPLEMENTATION
#include "MiniAudioMusicStream.h"
#include "MiniAudioStream.h"
#include "sound/sound.h"
#include "sound/sound_device.h"
#include "sound/sound_mixer.h"

#include "Common/FileSystem.h"
#include "Common/HostApp.h"
#include "Common/file.h"
#include "FFmpegVideo/FFmpegFile.h"
#include "GeneralsX/Diagnostics/PerfStats.h"

#include <algorithm>
#include <cctype>

extern "C" {
#include <libavcodec/avcodec.h>
}

using GeneralsX::Audio::Miniaudio::MiniAudioMusicStream;
using GeneralsX::Audio::Miniaudio::MiniAudioStream;
namespace PerfStats = GeneralsX::Diagnostics::PerfStats;

namespace sound
{
static constexpr size_t KEEP = 64u << 20, KEEP_ONE = 4u << 20; // bytes of decoded sounds that are kept, together and each

struct Device::Sample
{
	std::vector<uint8_t> bytes;
	ma_format format = ma_format_unknown;
	ma_uint32 channels = 0, rate = 0;
	ma_uint64 frames = 0;
};

struct Device::Parts
{
	ma_log log;
	ma_context context;
	ma_engine engine;
	ma_sound_group groups[KINDS];
	std::unique_ptr<MiniAudioStream> movie;
	std::vector<MiniAudioMusicStream *> music;                       // that plays
	std::list<std::unique_ptr<MiniAudioMusicStream>> finishing;      // that is over, but its thread may still be reading
	typedef std::pair<std::string, std::shared_ptr<const Sample>> Kept;
	std::list<Kept> kept; // the last one used first
	std::unordered_map<std::string, std::list<Kept>::iterator> keptByName;
	size_t keptBytes = 0;
};

struct Voice::Parts // the sound goes first, then what it reads from
{
	std::shared_ptr<const Device::Sample> sample;
	std::unique_ptr<MiniAudioMusicStream> music;
	ma_audio_buffer_ref buffer;
	ma_sound sound;
	bool ready = false;
};

Voice::Voice(Device &device) : m_device(device), m(new Parts) {}

Voice::~Voice()
{
	if (m->ready) ma_sound_uninit(&m->sound);
	if (m->sample) ma_audio_buffer_ref_uninit(&m->buffer);
	if (!m->music) return;
	auto &music = m_device.m->music;
	music.erase(std::remove(music.begin(), music.end(), m->music.get()), music.end());
	m->music->stop();
	m_device.m->finishing.push_back(std::move(m->music));
}

bool Voice::start() { return ma_sound_start(&m->sound) == MA_SUCCESS; }
void Voice::pause() { ma_sound_stop(&m->sound); }
void Voice::rewind() { ma_sound_seek_to_pcm_frame(&m->sound, 0); }
bool Voice::plays() const { return ma_sound_is_playing(&m->sound); }
int Voice::passes() const { return m->music ? m->music->passes() : 0; }
bool Voice::broken() const { return m->music && m->music->failed(); }
void Voice::setVolume(Real volume) { ma_sound_set_volume(&m->sound, volume); }
void Voice::setPlace(const Coord3D &at) { ma_sound_set_position(&m->sound, at.x, at.y, at.z); }
void Voice::setRange(Real nearest, Real farthest) { ma_sound_set_min_distance(&m->sound, nearest); ma_sound_set_max_distance(&m->sound, farthest); }
void Voice::repeat() { ma_sound_set_looping(&m->sound, MA_TRUE); }
Real Voice::volume() const { return ma_sound_get_volume(&m->sound); }
void Voice::place(Real &x, Real &y, Real &z) const { const ma_vec3f p = ma_sound_get_position(&m->sound); x = p.x; y = p.y; z = p.z; }
void Voice::range(Real &nearest, Real &farthest) const { nearest = ma_sound_get_min_distance(&m->sound); farthest = ma_sound_get_max_distance(&m->sound); }

Device::Device() = default;
Device::~Device() { close(); }

bool Device::open(bool heard)
{
	std::unique_ptr<Parts> p(new Parts);
	if (ma_log_init(nullptr, &p->log) != MA_SUCCESS) return false;
	ma_context_config wanted = ma_context_config_init();
	wanted.pLog = &p->log;
	static const ma_backend nowhere[] = {ma_backend_null};
	if (ma_context_init(heard ? nullptr : nowhere, heard ? 0 : 1, &wanted, &p->context) != MA_SUCCESS) { ma_log_uninit(&p->log); return false; }
	ma_engine_config engine = ma_engine_config_init();
	engine.pContext = &p->context;
	mixer::configure(engine);
	if (ma_engine_init(&engine, &p->engine) != MA_SUCCESS) { ma_context_uninit(&p->context); ma_log_uninit(&p->log); return false; }
	for (ma_sound_group &g : p->groups) ma_sound_group_init(&p->engine, 0, nullptr, &g);
	m = std::move(p);
	return true;
}

void Device::close() // every voice must be gone
{
	if (!m) return;
	m->movie.reset();
	m->finishing.clear();
	for (int i = KINDS; i-- > 0;) ma_sound_group_uninit(&m->groups[i]);
	ma_engine_uninit(&m->engine);
	ma_context_uninit(&m->context);
	ma_log_uninit(&m->log);
	m.reset();
}

std::shared_ptr<const Device::Sample> Device::decode(const AsciiString &name)
{
	File *file = TheFileSystem->openFile(name.str(), File::NONE);
	FFmpegFile reader;
	if (!file || !reader.open(file)) return nullptr; // the reader closes the file in any case
	const auto s = std::make_shared<Sample>();
	reader.setFrameCallback([&s](AVFrame *frame, int, int type, void *) {
		if (type != AVMEDIA_TYPE_AUDIO || frame->nb_samples <= 0) return;
		const AVSampleFormat format = (AVSampleFormat)frame->format;
		const int size = av_get_bytes_per_sample(format);
		s->format = size == 1 ? ma_format_u8 : size == 2 ? ma_format_s16 : size == 4 ? ma_format_f32 : ma_format_unknown;
		s->channels = frame->ch_layout.nb_channels;
		s->rate = frame->sample_rate;
		const size_t before = s->bytes.size(), more = (size_t)frame->nb_samples * s->channels * size;
		s->bytes.resize(before + more);
		if (av_sample_fmt_is_planar(format)) ma_interleave_pcm_frames(s->format, s->channels, frame->nb_samples, (const void **)frame->extended_data, &s->bytes[before]);
		else memcpy(&s->bytes[before], frame->data[0], more);
	});
	while (reader.decodePacket()) {}
	reader.close();
	if (s->bytes.empty() || s->rate == 0 || s->format == ma_format_unknown) return nullptr;
	s->frames = s->bytes.size() / ma_get_bytes_per_frame(s->format, s->channels);
	return s;
}

std::shared_ptr<const Device::Sample> Device::sample(const AsciiString &file)
{
	std::string name = file.str();
	for (char &c : name) c = (char)tolower((unsigned char)c);
	const auto it = m->keptByName.find(name);
	if (it != m->keptByName.end())
	{
		PerfStats::incAudioCacheHit();
		m->kept.splice(m->kept.begin(), m->kept, it->second);
		return it->second->second;
	}
	PerfStats::incAudioDecode();
	const std::shared_ptr<const Sample> s = decode(file);
	if (!s || s->bytes.size() > KEEP_ONE) return s;
	m->kept.emplace_front(name, s);
	m->keptByName[name] = m->kept.begin();
	for (m->keptBytes += s->bytes.size(); m->keptBytes > KEEP; m->kept.pop_back())
	{
		m->keptBytes -= m->kept.back().second->bytes.size();
		m->keptByName.erase(m->kept.back().first);
	}
	return s;
}

std::unique_ptr<Voice> Device::load(const AsciiString &file, Kind kind)
{
	if (!m || file.isEmpty()) return nullptr;
	std::unique_ptr<Voice> v(new Voice(*this));
	Voice::Parts &p = *v->m;
	ma_data_source *source;
	if (kind == MUSIC) // is read while it plays
	{
		File *opened = TheFileSystem->openFile(file.str(), File::INDEPENDENT_STREAM);
		if (!opened) return nullptr;
		p.music.reset(new MiniAudioMusicStream);
		if (!p.music->open(opened)) return nullptr;
		m->music.push_back(p.music.get());
		source = p.music->source();
	}
	else
	{
		p.sample = sample(file);
		if (!p.sample) return nullptr;
		ma_audio_buffer_ref_init(p.sample->format, p.sample->channels, p.sample->bytes.data(), p.sample->frames, &p.buffer);
		p.buffer.sampleRate = p.sample->rate;
		source = &p.buffer;
	}
	const ma_uint32 flags = kind == PLACED ? 0 : MA_SOUND_FLAG_NO_SPATIALIZATION | MA_SOUND_FLAG_NO_PITCH;
	p.ready = ma_sound_init_from_data_source(&m->engine, source, flags, &m->groups[kind], &p.sound) == MA_SUCCESS;
	return p.ready ? std::move(v) : nullptr;
}

void Device::listen(const Coord3D &at, const Coord3D &towards)
{
	if (!m) return;
	ma_engine_listener_set_position(&m->engine, 0, at.x, at.y, at.z);
	ma_engine_listener_set_direction(&m->engine, 0, towards.x, towards.y, towards.z);
}

void Device::roundEnds()
{
	if (!m) return;
	m->finishing.remove_if([](const std::unique_ptr<MiniAudioMusicStream> &s) { return s->finished(); });
	mixer::roundEnds(m->engine, m->music);
}

GeneralsX::Audio::IAudioStream *Device::movie()
{
	if (m && !m->movie)
	{
		m->movie.reset(new MiniAudioStream);
		m->movie->setEngine(&m->engine);
	}
	return m ? m->movie.get() : nullptr;
}

void Device::movieEnds() { if (m) m->movie.reset(); }

// miniaudio reads through the game's archives
static ma_result openFile(ma_vfs *, const char *name, ma_uint32, ma_vfs_file *file) { return (*file = TheFileSystem->openFile(name, File::NONE)) ? MA_SUCCESS : MA_ERROR; }
static ma_result closeFile(ma_vfs *, ma_vfs_file file) { ((File *)file)->close(); return MA_SUCCESS; }
static ma_result fileInfo(ma_vfs *, ma_vfs_file file, ma_file_info *info) { info->sizeInBytes = ((File *)file)->size(); return MA_SUCCESS; }
static ma_result tellFile(ma_vfs *, ma_vfs_file file, ma_int64 *at) { *at = ((File *)file)->position(); return MA_SUCCESS; }
static ma_result readFile(ma_vfs *, ma_vfs_file file, void *to, size_t bytes, size_t *read)
{
	const Int n = ((File *)file)->read(to, (Int)bytes);
	if (read) *read = n < 0 ? 0 : n;
	return MA_SUCCESS;
}
static ma_result seekFile(ma_vfs *, ma_vfs_file file, ma_int64 offset, ma_seek_origin from)
{
	((File *)file)->seek((Int)offset, from == ma_seek_origin_start ? File::START : from == ma_seek_origin_end ? File::END : File::CURRENT);
	return MA_SUCCESS;
}

Real Device::milliseconds(const AsciiString &file)
{
	if (file.isEmpty()) return 0.0f;
	ma_vfs_callbacks archives = {};
	archives.onOpen = openFile; archives.onClose = closeFile; archives.onInfo = fileInfo; archives.onTell = tellFile; archives.onRead = readFile; archives.onSeek = seekFile;
	ma_decoder decoder;
	const ma_decoder_config config = ma_decoder_config_init_default();
	if (ma_decoder_init_vfs(&archives, file.str(), &config, &decoder) != MA_SUCCESS) return 0.0f;
	ma_uint64 frames = 0;
	const bool known = ma_decoder_get_length_in_pcm_frames(&decoder, &frames) == MA_SUCCESS;
	const ma_uint32 rate = decoder.outputSampleRate ? decoder.outputSampleRate : 44100;
	ma_decoder_uninit(&decoder);
	return known ? (float)frames / (float)rate * 1000.0f : 0.0f;
}
}
