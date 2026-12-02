#pragma once

#include <cstdint>
#include <vector>


namespace serialization {
	enum class Direction {
		incoming,
		outgoing,
	};

	struct Packet {
		Direction direction = Direction::incoming;
		int64_t timestamp = 0;
		std::vector<uint8_t> data;
	};

	struct PacketList {
		std::vector<Packet> packets;
	};

	// A game message after decryption (before any field XOR), recorded with "Record raw capture" so a new game
	// version's layout can be worked out offline.
	struct DecodedMessage {
		uint32_t cmd = 0;
		std::vector<uint8_t> body;
	};

	struct DecodedList {
		uint32_t loginCmd = 0;// command that carried the login, as found this run
		std::vector<DecodedMessage> messages;
	};
}// namespace serialization