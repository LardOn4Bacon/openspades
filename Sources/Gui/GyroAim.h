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

#include <cmath>

namespace spades {
	namespace gui {
		// SDL_SENSOR_GYRO / SDL_SENSOR_ACCEL payload, after SDL_GameControllerSetSensorEnabled.
		// data[] is the SDL frame: +Y is up (SDL_sensor.h, SDL 2.32.10). Gyro is rad/s.
		// hasGyro false is a controller with no sensor. Aim stays at zero.
		enum class GyroMode { Off = 0, Always = 1, Ads = 2, Toggle = 3, Ratchet = 4 };
		enum class GyroSpace { Local = 0, Player = 1 };

		struct GyroSample {
			bool hasGyro = false;
			float gyro[3] = {0.f, 0.f, 0.f};
			bool hasAccel = false;
			float accel[3] = {0.f, 0.f, 0.f};
		};

		struct GyroConfig {
			GyroMode mode = GyroMode::Off;
			GyroSpace space = GyroSpace::Local;
			float sensitivity = 1.f;
			float deadzone = 0.02f; // rad/s, after bias removal
			float smooth = 0.f;     // 0 follows the sample, 1 holds the previous
			bool invertYaw = false;
			bool invertPitch = false;
			bool adsHeld = false;
			bool ratchetHeld = false;
			bool toggledOn = false;
		};

		struct GyroFilter {
			float bias[3] = {0.f, 0.f, 0.f};
			float restAccum[3] = {0.f, 0.f, 0.f};
			int restSamples = 0;
			float restTime = 0.f;
			float smoothYaw = 0.f;
			float smoothPitch = 0.f;
			bool smoothInit = false;
		};

		struct AimPixels {
			float x = 0.f;
			float y = 0.f;
		};

		// A resting handheld sits under this. Samples quieter than it train the bias.
		constexpr float kGyroRestRate = 0.05f;
		constexpr float kGyroRestSeconds = 0.4f;

		inline bool GyroActive(const GyroConfig &cfg) {
			switch (cfg.mode) {
				case GyroMode::Always: return true;
				case GyroMode::Ads: return cfg.adsHeld;
				case GyroMode::Toggle: return cfg.toggledOn;
				case GyroMode::Ratchet: return cfg.ratchetHeld;
				case GyroMode::Off: break;
			}
			return false;
		}

		// Mode Ads follows the alt-attack control on the frame it is held.
		// When that control is the left trigger, the live axis is the hold.
		// cg_holdAimDownSight only decides whether the weapon key toggles; it is
		// not a second gate on the gyro. A button bind uses the latched edge.
		inline bool GyroAdsHeld(bool altIsLeftTrigger, bool leftTriggerDown, bool latched) {
			return altIsLeftTrigger ? leftTriggerDown : latched;
		}

		inline float GyroLength3(const float v[3]) {
			return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
		}

		// Magnitude deadzone. A rate inside it becomes zero. Larger rates keep their direction
		// and lose the deadzone from the length.
		inline void ApplyGyroDeadzone(float v[3], float deadzone) {
			float mag = GyroLength3(v);
			if (!(deadzone > 0.f) || mag > deadzone) {
				if (mag > deadzone && deadzone > 0.f && mag > 0.f) {
					float scale = (mag - deadzone) / mag;
					v[0] *= scale;
					v[1] *= scale;
					v[2] *= scale;
				}
				return;
			}
			v[0] = v[1] = v[2] = 0.f;
		}

		inline void GyroCalibrate(GyroFilter &filter, const float raw[3], float dt) {
			float mag = GyroLength3(raw);
			if (mag < kGyroRestRate) {
				filter.restAccum[0] += raw[0];
				filter.restAccum[1] += raw[1];
				filter.restAccum[2] += raw[2];
				filter.restSamples += 1;
				filter.restTime += dt > 0.f ? dt : 0.f;
				if (filter.restTime >= kGyroRestSeconds && filter.restSamples > 0) {
					float n = static_cast<float>(filter.restSamples);
					filter.bias[0] = filter.restAccum[0] / n;
					filter.bias[1] = filter.restAccum[1] / n;
					filter.bias[2] = filter.restAccum[2] / n;
				}
				return;
			}
			filter.restAccum[0] = filter.restAccum[1] = filter.restAccum[2] = 0.f;
			filter.restSamples = 0;
			filter.restTime = 0.f;
		}

		// Local: yaw is SDL Y (up), pitch is SDL X (right).
		// Player: yaw is the part of the gyro along the accelerometer (up, including gravity).
		// Pitch is the part around device +X after that axis is projected off the up vector.
		// A missing or tiny accelerometer uses the local axes.
		inline void GyroYawPitch(const GyroSample &sample, GyroSpace space, const float corrected[3],
		                         float &yaw, float &pitch) {
			yaw = corrected[1];
			pitch = corrected[0];
			if (space != GyroSpace::Player || !sample.hasAccel)
				return;
			float upLen = GyroLength3(sample.accel);
			if (!(upLen > 1.f))
				return;
			float ux = sample.accel[0] / upLen;
			float uy = sample.accel[1] / upLen;
			float uz = sample.accel[2] / upLen;
			yaw = corrected[0] * ux + corrected[1] * uy + corrected[2] * uz;
			float rx = 1.f - ux * ux;
			float ry = 0.f - uy * ux;
			float rz = 0.f - uz * ux;
			float rLen = std::sqrt(rx * rx + ry * ry + rz * rz);
			if (rLen > 0.2f) {
				rx /= rLen;
				ry /= rLen;
				rz /= rLen;
				pitch = corrected[0] * rx + corrected[1] * ry + corrected[2] * rz;
			}
		}

		// unitPerRadian is how many output units one radian of rotation becomes. The game passes 1,
		// so the result is radians of yaw (x) and pitch (y). dt is the frame time in seconds.
		inline AimPixels GyroAimStep(const GyroSample &sample, const GyroConfig &cfg, GyroFilter &filter,
		                             float dt, float unitPerRadian) {
			AimPixels out;
			if (!sample.hasGyro || !(dt > 0.f))
				return out;
			GyroCalibrate(filter, sample.gyro, dt);
			if (!GyroActive(cfg))
				return out;
			float corrected[3] = {sample.gyro[0] - filter.bias[0], sample.gyro[1] - filter.bias[1],
			                      sample.gyro[2] - filter.bias[2]};
			ApplyGyroDeadzone(corrected, cfg.deadzone);
			float yaw = 0.f;
			float pitch = 0.f;
			GyroYawPitch(sample, cfg.space, corrected, yaw, pitch);
			float sens = cfg.sensitivity;
			if (!(sens > 0.f))
				sens = 1.f;
			float follow = 1.f - cfg.smooth;
			if (follow < 0.f)
				follow = 0.f;
			if (follow > 1.f)
				follow = 1.f;
			if (!filter.smoothInit || follow >= 1.f) {
				filter.smoothYaw = yaw;
				filter.smoothPitch = pitch;
				filter.smoothInit = true;
			} else {
				filter.smoothYaw += (yaw - filter.smoothYaw) * follow;
				filter.smoothPitch += (pitch - filter.smoothPitch) * follow;
			}
			float yawSign = cfg.invertYaw ? -1.f : 1.f;
			float pitchSign = cfg.invertPitch ? -1.f : 1.f;
			float scale = sens * unitPerRadian * dt;
			out.x = filter.smoothYaw * yawSign * scale;
			out.y = filter.smoothPitch * pitchSign * scale;
			return out;
		}
	}
}
