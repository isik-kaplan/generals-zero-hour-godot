/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

#include "Lib/BaseType.h"
#include "FFmpegVideo/FFmpegFile.h"
#include <miniaudio.h>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace GeneralsX
{
namespace Audio
{
namespace Miniaudio
{

// GeneralsX @bugfix Codex 25/11/2026 Decode music on a worker to prevent track changes from stalling the game thread.
class MiniAudioMusicStream
{
public:
	~MiniAudioMusicStream();
	// Takes ownership of a reader with its own cursor, including on failure.
	bool open(File *file);
	void stop();
	bool finished() const { return !m_thread.joinable() || m_finished.load(); }
	ma_data_source *source() { return &m_ring; }
	bool failed() const { return m_failed.load(); }
	int passes() const; // how often it was played to its end, as heard and not as decoded

private:
	void decode();
	void writeFrame(AVFrame *frame);

	FFmpegFile m_decoder;
	ma_pcm_rb m_ring{};
	bool m_ringInitialized = false;
	bool m_wroteFrames = false;
	std::atomic<ma_uint64> m_written{0}, m_passFrames{0}; // all frames so far, and those of one pass once it is known
	std::thread m_thread;
	std::atomic<bool> m_stop{false};
	std::atomic<bool> m_failed{false};
	std::atomic<bool> m_finished{false};
	std::mutex m_mutex;
	std::condition_variable m_wake;
};

} // namespace Miniaudio
} // namespace Audio
} // namespace GeneralsX
