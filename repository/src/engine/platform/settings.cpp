// Trim, Parse and Read are copied from pt-pc (https://github.com/LoreanXavier/pt-pc) src/engine/platform/settings.cpp
// at commit 8966e89 (namespace pt -> sif, pt::AsciiLower -> std::tolower). MIT License, Copyright (c) 2026
// LoreanXavier; see THIRD_PARTY.md. The SIF settings keys below are new.
#include "engine/platform/settings.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <map>

#include "engine/core/log.h"

namespace sif {
namespace {

using Values = std::map<std::string, std::string>;

std::string Trim(const std::string& text) {
    const size_t begin = text.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) {
        return {};
    }
    const size_t end = text.find_last_not_of(" \t\r\n");
    return text.substr(begin, end - begin + 1);
}

Values Parse(std::istream& in) {
    Values values;
    std::string section;
    std::string line;
    while (std::getline(in, line)) {
        line = Trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#') {
            continue;
        }
        if (line.front() == '[' && line.back() == ']') {
            section = Trim(line.substr(1, line.size() - 2));
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        std::string value = Trim(line.substr(eq + 1));
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
            value = value.substr(1, value.size() - 2);
        }
        values[section + "." + Trim(line.substr(0, eq))] = value;
    }
    return values;
}

void Read(const Values& values, const char* key, int& out) {
    if (auto it = values.find(key); it != values.end()) {
        try {
            out = std::stoi(it->second);
        } catch (...) {
            LogWarn("settings: {} = '{}' is not a number", key, it->second);
        }
    }
}

void Read(const Values& values, const char* key, float& out) {
    if (auto it = values.find(key); it != values.end()) {
        try {
            out = std::stof(it->second);
        } catch (...) {
            LogWarn("settings: {} = '{}' is not a number", key, it->second);
        }
    }
}

void Read(const Values& values, const char* key, bool& out) {
    if (auto it = values.find(key); it != values.end()) {
        std::string v = it->second;
        std::transform(v.begin(), v.end(), v.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        out = v == "1" || v == "true" || v == "yes" || v == "on";
    }
}

void Read(const Values& values, const char* key, std::string& out) {
    if (auto it = values.find(key); it != values.end()) {
        out = it->second;
    }
}

}

bool LoadAppSettings(const std::filesystem::path& path, AppSettings& out) {
    std::ifstream in(path);
    if (!in) {
        return false;
    }
    const Values v = Parse(in);
    Read(v, "display.width", out.display.width);
    Read(v, "display.height", out.display.height);
    Read(v, "display.fullscreen", out.display.fullscreen);
    Read(v, "display.vsync", out.display.vsync);
    Read(v, "audio.volume", out.audio.volume);
    Read(v, "audio.output_device", out.audio.output_device);
    Read(v, "audio.buffer_frames", out.audio.buffer_frames);
    Read(v, "game.folder", out.game.folder);
    Read(v, "game.dlc_folder", out.game.dlc_folder);
    Read(v, "game.language", out.game.language);
    Read(v, "timing.audio_offset_ms", out.timing.audio_offset_ms);
    Read(v, "timing.input_offset_ms", out.timing.input_offset_ms);
    Read(v, "play.note_speed", out.play.note_speed);
    Read(v, "play.brightness", out.play.brightness);
    Read(v, "play.button_marks", out.play.button_marks);
    Read(v, "play.vibration", out.play.vibration);
    if (!v.contains("play.note_speed") && v.contains("play.approach_ms")) {
        // settings from before F3: the old travel time becomes the nearest level of the middle row (1700 .. 800 ms)
        int ms = 1300;
        Read(v, "play.approach_ms", ms);
        static constexpr int kRow[5] = {1700, 1500, 1300, 1050, 800};
        for (int k = 0; k < 5; ++k) {
            if (std::abs(kRow[k] - ms) < std::abs(kRow[out.play.note_speed] - ms)) out.play.note_speed = k;
        }
    }
    Read(v, "controls.pad_lanes", out.controls.pad_lanes);
    Read(v, "controls.pad_lanes_home_easy", out.controls.pad_lanes_home_easy);
    Read(v, "controls.pad_lanes_home_hard", out.controls.pad_lanes_home_hard);
    out.play.note_speed = std::clamp(out.play.note_speed, 0, 4);
    out.play.brightness = std::clamp(out.play.brightness, 0, 3);
    out.display.width = std::clamp(out.display.width, 320, 16384);
    out.display.height = std::clamp(out.display.height, 240, 16384);
    out.audio.volume = std::clamp(out.audio.volume, 0.0f, 1.0f);
    out.audio.buffer_frames = std::clamp(out.audio.buffer_frames, 32, 8192);
    return true;
}

bool SaveAppSettings(const std::filesystem::path& path, const AppSettings& s) {
    std::ofstream f(path, std::ios::trunc);
    if (!f) {
        return false;
    }
    f << "[display]\nwidth = " << s.display.width << "\nheight = " << s.display.height
      << "\nfullscreen = " << s.display.fullscreen << "\nvsync = " << (s.display.vsync ? 1 : 0) << "\n\n";
    f << "[audio]\nvolume = " << s.audio.volume << "\noutput_device = \"" << s.audio.output_device
      << "\"\nbuffer_frames = " << s.audio.buffer_frames << "\n\n";
    f << "[game]\nfolder = \"" << s.game.folder << "\"\ndlc_folder = \"" << s.game.dlc_folder << "\"\nlanguage = \""
      << s.game.language << "\"\n\n";
    f << "[timing]\naudio_offset_ms = " << s.timing.audio_offset_ms << "\ninput_offset_ms = " << s.timing.input_offset_ms
      << "\n\n";
    f << "[play]\nnote_speed = " << s.play.note_speed << "\nbrightness = " << s.play.brightness
      << "\nbutton_marks = " << (s.play.button_marks ? 1 : 0) << "\nvibration = " << (s.play.vibration ? 1 : 0) << "\n\n";
    f << "[controls]\npad_lanes = \"" << s.controls.pad_lanes << "\"\npad_lanes_home_easy = \""
      << s.controls.pad_lanes_home_easy << "\"\npad_lanes_home_hard = \"" << s.controls.pad_lanes_home_hard << "\"\n";
    return static_cast<bool>(f);
}

}
