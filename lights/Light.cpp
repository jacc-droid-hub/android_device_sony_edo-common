/*
 * Copyright (C) 2014, 2017-2018 The  Linux Foundation. All rights reserved.
 * Not a contribution
 * Copyright (C) 2008 The Android Open Source Project
 * Copyright (C) 2018 The LineageOS Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#define LOG_TAG "LightsService"

#include "Light.h"
#include <android-base/logging.h>
#include <android-base/stringprintf.h>
#include <algorithm>
#include <array>
#include <fstream>

namespace android {
namespace hardware {
namespace light {
namespace V2_0 {
namespace implementation {

/*
 * Write value to path and close file.
 */
template <typename T>
static void set(const std::string& path, const T& value) {
    std::ofstream file(path);
    file << value;
    file.flush();
    if (file.fail()) {
        PLOG(ERROR) << "Failed to write " << value << " to " << path;
    }
}

template <typename T>
static T get(const std::string& path, const T& def) {
    std::ifstream file(path);
    T result;

    file >> result;
    return file.fail() ? def : result;
}

static int rgbToBrightness(const LightState& state) {
    int color = state.color & 0x00ffffff;
    return ((77 * ((color >> 16) & 0x00ff))
            + (150 * ((color >> 8) & 0x00ff))
            + (29 * (color & 0x00ff))) >> 8;
}

Light::Light() {
    mLights.emplace(Type::ATTENTION, std::bind(&Light::handleRgb, this, std::placeholders::_1, 0));
    mLights.emplace(Type::BACKLIGHT, std::bind(&Light::handleBacklight, this, std::placeholders::_1));
    mLights.emplace(Type::BATTERY, std::bind(&Light::handleRgb, this, std::placeholders::_1, 2));
    mLights.emplace(Type::NOTIFICATIONS, std::bind(&Light::handleRgb, this, std::placeholders::_1, 1));
}

void Light::handleBacklight(const LightState& state) {
    mBacklightState = state;
    mHasBacklightState = true;

    int maxBrightness = get("/sys/class/backlight/panel0-backlight/max_brightness", -1);
    if (maxBrightness < 0) {
        maxBrightness = 255;
    }
    int sentBrightness = std::min(rgbToBrightness(state), mThermalLimit);
    int brightness = sentBrightness * maxBrightness / 255;
    LOG(DEBUG) << "Writing backlight brightness " << brightness
               << " (orig " << sentBrightness << ")";
    set("/sys/class/backlight/panel0-backlight/brightness", brightness);
}

void Light::handleRgb(const LightState& state, size_t index) {
    mLightStates.at(index) = state;

    LightState stateToUse = mLightStates.front();
    for (const auto& lightState : mLightStates) {
        if (lightState.color & 0xffffff) {
            stateToUse = lightState;
            break;
        }
    }

    // Channel order matters for the kernel's shared rgb node; keep it fixed.
    static const std::array<std::string, 3> kColors = {"red", "green", "blue"};
    std::array<int, 3> values = {
            static_cast<int>((stateToUse.color >> 16) & 0xff),
            // lower green and blue brightness to adjust for the (lower) brightness of red
            static_cast<int>(((stateToUse.color >> 8) & 0xff) / 2),
            static_cast<int>((stateToUse.color & 0xff) / 2),
    };

    int onMs = stateToUse.flashMode == Flash::TIMED ? stateToUse.flashOnMs : 0;
    int offMs = stateToUse.flashMode == Flash::TIMED ? stateToUse.flashOffMs : 0;

    auto makeLedPath = [](const std::string& led, const std::string& op) -> std::string {
        return "/sys/class/leds/" + led + "/" + op;
    };

    // Sony's leds-qti-tri-led limits current per colour: max_single_brightness when one
    // colour is lit, max_mix_brightness when colours are mixed. Scale 0-255 into that.
    int lit = 0;
    for (int v : values) {
        if (v > 0) lit++;
    }
    std::array<int, 3> levels;
    for (size_t i = 0; i < kColors.size(); i++) {
        int max = get(makeLedPath(kColors[i],
                lit > 1 ? "max_mix_brightness" : "max_single_brightness"), -1);
        if (max <= 0) {
            max = get(makeLedPath(kColors[i], "max_brightness"), 255);
        }
        levels[i] = values[i] * max / 255;
        if (values[i] > 0 && levels[i] == 0) levels[i] = 1;
    }

    // sync_state: 0 = not blinking, 1 = configure to blink, 2 = blinking. Writing 0
    // always stops any running blink first.
    static const std::string kSyncState = "/sys/class/leds/rgb/sync_state";
    set(kSyncState, 0);

    if (onMs > 0 && offMs > 0 && lit > 0) {
        set(kSyncState, 1);
        for (size_t i = 0; i < kColors.size(); i++) {
            set(makeLedPath(kColors[i], "brightness"), levels[i]);
            if (levels[i] == 0) continue;
            // Two-step pattern: lit, then off. The PWM is 9-bit (0-511) while brightness
            // is 0-255, so double the pattern value to blink as bright as solid.
            // The first entry is the low index, so its pause (pause_lo) is the on time.
            // Pauses above 255 are taken as milliseconds by the driver.
            set(makeLedPath(kColors[i], "lut_pwm"),
                std::to_string(std::min(levels[i] * 2, 511)) + ",0");
            set(makeLedPath(kColors[i], "pause_lo_multi"), onMs);
            set(makeLedPath(kColors[i], "pause_hi_multi"), offMs);
        }
        set("/sys/class/leds/rgb/start_blink", 1);
    } else {
        for (size_t i = 0; i < kColors.size(); i++) {
            set(makeLedPath(kColors[i], "brightness"), levels[i]);
        }
    }

    LOG(DEBUG) << base::StringPrintf(
        "handleRgb: mode=%d, color=%08X, onMs=%d, offMs=%d",
        static_cast<std::underlying_type<Flash>::type>(stateToUse.flashMode), stateToUse.color,
        onMs, offMs);
}

Return<Status> Light::setLight(Type type, const LightState& state) {
    auto it = mLights.find(type);

    if (it == mLights.end()) {
        return Status::LIGHT_NOT_SUPPORTED;
    }

    /*
     * Lock global mutex until light state is updated.
     */
    std::lock_guard<std::mutex> lock(mLock);

    it->second(state);

    return Status::SUCCESS;
}

void Light::setThermalLimit(int limit) {
    std::lock_guard<std::mutex> lock(mLock);

    if (limit == mThermalLimit) {
        return;
    }
    LOG(INFO) << "Thermal backlight limit " << mThermalLimit << " -> " << limit;
    mThermalLimit = limit;
    if (mHasBacklightState) {
        handleBacklight(LightState(mBacklightState));
    }
}

Return<void> Light::getSupportedTypes(getSupportedTypes_cb _hidl_cb) {
    std::vector<Type> types;

    for (auto const& light : mLights) {
        types.push_back(light.first);
    }

    _hidl_cb(types);

    return Void();
}

}  // namespace implementation
}  // namespace V2_0
}  // namespace light
}  // namespace hardware
}  // namespace android
