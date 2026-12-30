// SPDX-License-Identifier: GPL-3.0-or-later
// Coldwake: puts a finished file in the place of the old one, so that nobody ever finds half a file there.
#pragma once
#include <chrono>
#include <filesystem>
#include <string>
#include <system_error>
#include <thread>

/// On Windows this is refused for a moment while another program, such as a virus scanner, looks at the old file: then it tries again,
/// for less than half a second. If it cannot be done the old file stays as it is, the new one is deleted and the answer is false.
inline bool replaceFile(const std::string &finished, const std::string &place)
{
	std::error_code e;
	for (int tries = 0; tries < 30; ++tries)
	{
		if (tries) std::this_thread::sleep_for(std::chrono::milliseconds(10)); // Windows makes up to 16 of it
		std::filesystem::rename(finished, place, e);
		if (!e) return true;
	}
	std::filesystem::remove(finished, e);
	return false;
}
