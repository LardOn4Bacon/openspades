#pragma once

#include <string>
#include <vector>

namespace spades {
	namespace gui {
		// Rank of a GUID when several virtual pads are present. Higher wins.
		// Equal rank keeps the earlier device.
		enum class ControllerPreference { None = 0, Fallback = 1, Series = 2, Elite = 3 };

		struct ControllerCandidate {
			std::string guid;
			bool gameController = false;
		};

		// SDL packs USB vendor 045e as 5e04 and the product little-endian.
		// InputPlumber xbox-elite is 045e:0b00 (000b). xbox-series is 045e:0b12 (120b).
		// The name is not consulted: "Xbox Series" also appears on other pads.
		inline ControllerPreference PreferenceForGuid(const std::string &guid) {
			std::string lower;
			lower.reserve(guid.size());
			for (unsigned char c : guid) {
				if (c >= 'A' && c <= 'Z')
					lower.push_back(static_cast<char>(c - 'A' + 'a'));
				else
					lower.push_back(static_cast<char>(c));
			}
			if (lower.find("5e040000000b") != std::string::npos)
				return ControllerPreference::Elite;
			if (lower.find("5e040000120b") != std::string::npos)
				return ControllerPreference::Series;
			return ControllerPreference::None;
		}

		inline int ChooseControllerIndex(const std::vector<ControllerCandidate> &devices) {
			int chosen = -1;
			int best = static_cast<int>(ControllerPreference::None);
			for (int i = 0; i < static_cast<int>(devices.size()); ++i) {
				if (!devices[static_cast<std::size_t>(i)].gameController)
					continue;
				int rank = static_cast<int>(PreferenceForGuid(devices[static_cast<std::size_t>(i)].guid));
				if (rank == static_cast<int>(ControllerPreference::None))
					rank = static_cast<int>(ControllerPreference::Fallback);
				if (rank > best) {
					best = rank;
					chosen = i;
				}
			}
			return chosen;
		}
	} // namespace gui
} // namespace spades
