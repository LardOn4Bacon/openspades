/*
 Copyright (c) 2026 the OpenSpades contributors

 This file is part of OpenSpades.

 OpenSpades is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 OpenSpades is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with OpenSpades.  If not, see <http://www.gnu.org/licenses/>.

 */

#pragma once

#include <algorithm>
#include <cmath>

namespace spades {
	namespace gui {
		// Jibb Smart, "Good Gyro Controls Part 2: The Flick Stick"
		// https://gyrowiki.jibbsmart.com/blog:good-gyro-controls-part-2:the-flick-stick
		// Stick X is right. Stick Y is forward (up on the stick). SDL's Y axis is down, so the
		// caller passes -sdlY. The return is radians of yaw this frame, in that article's sign:
		// a stick to the right is negative. The game negates it so look-right stays positive.
		struct FlickStick {
			float progress = 1.f;
			float size = 0.f;
			float lastX = 0.f;
			float lastY = 0.f;
			float buffer[4] = {0.f, 0.f, 0.f, 0.f};
			int index = 0;
		};

		constexpr float kFlickTurnSmooth = 0.1f;

		inline float FlickWrapPi(float angle) {
			const float pi = 3.14159265358979323846f;
			while (angle >= pi)
				angle -= pi * 2.f;
			while (angle < -pi)
				angle += pi * 2.f;
			return angle;
		}

		inline float FlickWarpEaseOut(float input) {
			float flipped = 1.f - input;
			return 1.f - flipped * flipped;
		}

		inline void FlickZeroSmoothing(FlickStick &stick) {
			for (float &sample : stick.buffer)
				sample = 0.f;
		}

		inline float FlickSmoothed(FlickStick &stick, float input) {
			stick.index = (stick.index + 1) % 4;
			stick.buffer[stick.index] = input;
			float average = 0.f;
			for (float sample : stick.buffer)
				average += sample;
			return average / 4.f;
		}

		// Large turns pass through. Turns under kFlickTurnSmooth/2 are averaged. The mix keeps
		// the total displacement equal to the raw turn once the buffer catches up.
		inline float FlickTieredTurn(FlickStick &stick, float input) {
			float threshold1 = kFlickTurnSmooth * 0.5f;
			float threshold2 = kFlickTurnSmooth;
			float direct = (std::fabs(input) - threshold1) / (threshold2 - threshold1);
			if (direct < 0.f)
				direct = 0.f;
			if (direct > 1.f)
				direct = 1.f;
			return input * direct + FlickSmoothed(stick, input * (1.f - direct));
		}

		inline float FlickStickStep(FlickStick &stick, float x, float y, float dt, float flickTime,
		                            float threshold) {
			float result = 0.f;
			float lastLength = std::sqrt(stick.lastX * stick.lastX + stick.lastY * stick.lastY);
			float length = std::sqrt(x * x + y * y);
			bool started = false;
			if (length >= threshold) {
				if (lastLength < threshold) {
					stick.progress = 0.f;
					stick.size = std::atan2(-x, y);
					started = true;
				} else {
					float stickAngle = std::atan2(-x, y);
					float lastAngle = std::atan2(-stick.lastX, stick.lastY);
					result += FlickTieredTurn(stick, FlickWrapPi(stickAngle - lastAngle));
				}
			} else if (lastLength >= threshold) {
				FlickZeroSmoothing(stick);
			}

			if (!(flickTime > 0.f)) {
				if (started)
					result += stick.size;
			} else {
				float lastProgress = stick.progress;
				if (lastProgress < flickTime) {
					stick.progress = std::min(stick.progress + (dt > 0.f ? dt : 0.f), flickTime);
					float lastPer = lastProgress / flickTime;
					float thisPer = stick.progress / flickTime;
					result += (FlickWarpEaseOut(thisPer) - FlickWarpEaseOut(lastPer)) * stick.size;
				}
			}
			stick.lastX = x;
			stick.lastY = y;
			return result;
		}
	}
}
