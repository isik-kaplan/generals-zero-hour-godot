// SPDX-License-Identifier: GPL-3.0-or-later
#include "ticket.h"
#include "monocypher/monocypher-ed25519.h"
#include <cstring>

namespace lockstep
{
bool readTicket(const uint8_t *data, size_t size, uint64_t connection, const uint8_t key[32], int64_t now, Person &out)
{
	if (size < kMinTicket || size > kMaxTicket || data[0] != 2 || size != kMinTicket - 3 + data[25]) return false;
	uint64_t expiry = 0;
	for (int i = 1; i < 9; ++i) expiry = expiry << 8 | data[i];
	if (now < 0 || expiry <= (uint64_t)now || expiry > (uint64_t)now + 600) return false; // it is valid for five minutes; the clocks may differ a little
	const char *name = (const char *)data + 26; const size_t length = data[25];
	for (size_t i = 0; i < length; ++i) if (!name[i] || !strchr("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-", name[i])) return false;
	static const char purpose[] = "coldwake match ticket"; // with the zero at its end
	uint8_t message[sizeof purpose + kMaxTicket - 64 + 8];
	const size_t body = size - 64;
	memcpy(message, purpose, sizeof purpose); memcpy(message + sizeof purpose, data, body);
	for (int i = 0; i < 8; ++i) message[sizeof purpose + body + i] = (uint8_t)(connection >> (56 - 8 * i));
	if (crypto_ed25519_check(data + body, key, message, sizeof purpose + body + 8) != 0) return false;
	memcpy(out.id, data + 9, 16); out.name.assign(name, length);
	return true;
}

bool readKey(const char *hex, uint8_t key[32])
{
	if (strlen(hex) != 64) return false;
	for (int i = 0; i < 64; ++i)
	{
		const char *digits = "0123456789abcdef", *d = strchr(digits, hex[i]);
		if (!d) return false;
		key[i / 2] = (uint8_t)(key[i / 2] << 4 | (d - digits));
	}
	return true;
}
} // namespace lockstep
