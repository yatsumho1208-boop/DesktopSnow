#include "desktopsnow/settings/SettingsStorage.hpp"
#include "desktopsnow/core/Logger.hpp"

#include <cctype>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <shlobj.h>
#include <sstream>
#include <variant>

namespace desktopsnow {

namespace {

// Minimal zero-dependency RFC 8259 JSON parser & writer.
struct JsonValue {
    enum class Type { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    bool boolVal = false;
    double numVal = 0.0;
    std::string strVal;
    std::vector<JsonValue> arrVal;
    std::vector<std::pair<std::string, JsonValue>> objVal;

    const JsonValue* Find(const std::string& key) const {
        if (type != Type::Object) return nullptr;
        for (const auto& kv : objVal) {
            if (kv.first == key) return &kv.second;
        }
        return nullptr;
    }

    bool AsBool(bool def) const { return type == Type::Bool ? boolVal : def; }
    float AsFloat(float def) const { return type == Type::Number ? static_cast<float>(numVal) : def; }
    int AsInt(int def) const { return type == Type::Number ? static_cast<int>(numVal) : def; }
    uint64_t AsU64(uint64_t def) const { return type == Type::Number ? static_cast<uint64_t>(numVal) : def; }
    uint32_t AsU32(uint32_t def) const { return type == Type::Number ? static_cast<uint32_t>(numVal) : def; }
    std::string AsString(const std::string& def) const { return type == Type::String ? strVal : def; }
};

class JsonParser {
public:
    explicit JsonParser(const std::string& s) : s_(s) {}

    bool Parse(JsonValue& out) {
        SkipWs();
        if (!ParseValue(out)) return false;
        SkipWs();
        return pos_ == s_.size();
    }

private:
    void SkipWs() {
        while (pos_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[pos_]))) {
            ++pos_;
        }
    }

    bool Consume(char c) {
        SkipWs();
        if (pos_ < s_.size() && s_[pos_] == c) {
            ++pos_;
            return true;
        }
        return false;
    }

    bool ParseValue(JsonValue& out) {
        SkipWs();
        if (pos_ >= s_.size()) return false;
        char c = s_[pos_];
        if (c == '{') return ParseObject(out);
        if (c == '[') return ParseArray(out);
        if (c == '"') {
            out.type = JsonValue::Type::String;
            return ParseString(out.strVal);
        }
        if (c == 't' && s_.compare(pos_, 4, "true") == 0) {
            pos_ += 4;
            out.type = JsonValue::Type::Bool;
            out.boolVal = true;
            return true;
        }
        if (c == 'f' && s_.compare(pos_, 5, "false") == 0) {
            pos_ += 5;
            out.type = JsonValue::Type::Bool;
            out.boolVal = false;
            return true;
        }
        if (c == 'n' && s_.compare(pos_, 4, "null") == 0) {
            pos_ += 4;
            out.type = JsonValue::Type::Null;
            return true;
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            return ParseNumber(out);
        }
        return false;
    }

    bool ParseString(std::string& out) {
        if (pos_ >= s_.size() || s_[pos_] != '"') return false;
        ++pos_;
        out.clear();
        while (pos_ < s_.size()) {
            char c = s_[pos_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= s_.size()) return false;
                char esc = s_[pos_++];
                switch (esc) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        if (pos_ + 4 > s_.size()) return false;
                        unsigned int code = 0;
                        for (int i = 0; i < 4; ++i) {
                            char h = s_[pos_++];
                            code <<= 4;
                            if (h >= '0' && h <= '9') code |= static_cast<unsigned int>(h - '0');
                            else if (h >= 'a' && h <= 'f') code |= static_cast<unsigned int>(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') code |= static_cast<unsigned int>(h - 'A' + 10);
                            else return false;
                        }
                        if (code < 0x80) {
                            out.push_back(static_cast<char>(code));
                        } else if (code < 0x800) {
                            out.push_back(static_cast<char>(0xC0 | (code >> 6)));
                            out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
                        } else {
                            out.push_back(static_cast<char>(0xE0 | (code >> 12)));
                            out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
                            out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
                        }
                        break;
                    }
                    default: return false;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool ParseNumber(JsonValue& out) {
        const char* start = s_.c_str() + pos_;
        char* endPtr = nullptr;
        double v = std::strtod(start, &endPtr);
        if (endPtr == start) return false;
        pos_ = static_cast<size_t>(endPtr - s_.c_str());
        out.type = JsonValue::Type::Number;
        out.numVal = v;
        return true;
    }

    bool ParseArray(JsonValue& out) {
        if (!Consume('[')) return false;
        out.type = JsonValue::Type::Array;
        out.arrVal.clear();
        SkipWs();
        if (pos_ < s_.size() && s_[pos_] == ']') {
            ++pos_;
            return true;
        }
        while (pos_ < s_.size()) {
            JsonValue elem;
            if (!ParseValue(elem)) return false;
            out.arrVal.push_back(std::move(elem));
            SkipWs();
            if (pos_ < s_.size() && s_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (pos_ < s_.size() && s_[pos_] == ']') {
                ++pos_;
                return true;
            }
            return false;
        }
        return false;
    }

    bool ParseObject(JsonValue& out) {
        if (!Consume('{')) return false;
        out.type = JsonValue::Type::Object;
        out.objVal.clear();
        SkipWs();
        if (pos_ < s_.size() && s_[pos_] == '}') {
            ++pos_;
            return true;
        }
        while (pos_ < s_.size()) {
            SkipWs();
            std::string key;
            if (!ParseString(key)) return false;
            if (!Consume(':')) return false;
            JsonValue val;
            if (!ParseValue(val)) return false;
            out.objVal.emplace_back(std::move(key), std::move(val));
            SkipWs();
            if (pos_ < s_.size() && s_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (pos_ < s_.size() && s_[pos_] == '}') {
                ++pos_;
                return true;
            }
            return false;
        }
        return false;
    }

    const std::string& s_;
    size_t pos_ = 0;
};

std::string EscapeJson(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    return out;
}

bool WriteTextFile(const std::filesystem::path& path, const std::string& content) {
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    auto tmp = path;
    tmp += L".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
        if (!out.good()) return false;
    }
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        // Fallback overwrite
        std::filesystem::remove(path, ec);
        ec.clear();
        std::filesystem::rename(tmp, path, ec);
        if (ec) {
            std::filesystem::remove(tmp, ec);
            return false;
        }
    }
    return true;
}

bool ReadTextFile(const std::filesystem::path& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

} // namespace

std::filesystem::path SettingsStorage::GetAppDataDirectory() {
    PWSTR appData = nullptr;
    std::filesystem::path dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &appData)) && appData) {
        dir = appData;
        CoTaskMemFree(appData);
        dir /= L"DesktopSnow";
    } else {
        dir = L".";
    }
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir;
}

std::filesystem::path SettingsStorage::GetSettingsPath() {
    return GetAppDataDirectory() / L"settings.json";
}

std::filesystem::path SettingsStorage::GetSceneStatePath() {
    return GetAppDataDirectory() / L"scene_state.json";
}

std::string SettingsStorage::SerializeSettings(const Settings& s) {
    std::ostringstream os;
    os << std::fixed << std::setprecision(3);
    os << "{\n";
    os << "  \"display\": {\n";
    os << "    \"enabled\": " << (s.display.enabled ? "true" : "false") << ",\n";
    os << "    \"monitorMode\": \"" << (s.display.monitorMode == MonitorMode::All ? "all" : "selected") << "\",\n";
    os << "    \"monitorEnabled\": {";
    bool first = true;
    for (const auto& kv : s.display.monitorEnabled) {
        if (!first) os << ",";
        first = false;
        os << "\n      \"" << EscapeJson(WideToUtf8(kv.first)) << "\": " << (kv.second ? "true" : "false");
    }
    if (!first) os << "\n    ";
    os << "},\n";
    os << "    \"snowfallDensity\": " << s.display.snowfallDensity << ",\n";
    os << "    \"snowflakeSize\": " << s.display.snowflakeSize << ",\n";
    os << "    \"fallingSpeed\": " << s.display.fallingSpeed << ",\n";
    os << "    \"windStrength\": " << s.display.windStrength << ",\n";
    os << "    \"randomWind\": " << (s.display.randomWind ? "true" : "false") << "\n";
    os << "  },\n";

    os << "  \"accumulation\": {\n";
    os << "    \"enabled\": " << (s.accumulation.enabled ? "true" : "false") << ",\n";
    os << "    \"unlimitedDepth\": " << (s.accumulation.unlimitedDepth ? "true" : "false") << ",\n";
    os << "    \"accumulationSpeed\": " << s.accumulation.accumulationSpeed << ",\n";
    os << "    \"maxSnowDepth\": " << s.accumulation.maxSnowDepth << ",\n";
    os << "    \"windowMaxSnowDepth\": " << s.accumulation.windowMaxSnowDepth << ",\n";
    os << "    \"shovelWidth\": " << s.accumulation.shovelWidth << ",\n";
    os << "    \"fireplaceHeatRadius\": " << s.accumulation.fireplaceHeatRadius << ",\n";
    os << "    \"fireplaceMeltSpeed\": " << s.accumulation.fireplaceMeltSpeed << "\n";
    os << "  },\n";

    os << "  \"physics\": {\n";
    os << "    \"collectionSensitivity\": " << s.physics.collectionSensitivity << ",\n";
    os << "    \"throwingStrength\": " << s.physics.throwingStrength << ",\n";
    os << "    \"gravity\": " << s.physics.gravity << ",\n";
    os << "    \"restitution\": " << s.physics.restitution << ",\n";
    os << "    \"breakThreshold\": " << s.physics.breakThreshold << ",\n";
    os << "    \"snowmanDecorations\": " << (s.physics.snowmanDecorations ? "true" : "false") << "\n";
    os << "  },\n";

    os << "  \"performance\": {\n";
    os << "    \"fpsLimit\": " << s.performance.fpsLimit << ",\n";
    os << "    \"particleLimit\": " << s.performance.particleLimit << ",\n";
    os << "    \"lowResourceMode\": " << (s.performance.lowResourceMode ? "true" : "false") << ",\n";
    os << "    \"adaptiveIdleFps\": " << (s.performance.adaptiveIdleFps ? "true" : "false") << ",\n";
    os << "    \"idleTimeoutSec\": " << s.performance.idleTimeoutSec << ",\n";
    os << "    \"pauseOnFullscreen\": " << (s.performance.pauseOnFullscreen ? "true" : "false") << "\n";
    os << "  },\n";

    os << "  \"general\": {\n";
    os << "    \"startWithWindows\": " << (s.general.startWithWindows ? "true" : "false") << ",\n";
    os << "    \"paused\": " << (s.general.paused ? "true" : "false") << ",\n";
    os << "    \"persistScene\": " << (s.general.persistScene ? "true" : "false") << "\n";
    os << "  }\n";
    os << "}\n";
    return os.str();
}

bool SettingsStorage::DeserializeSettings(const std::string& json, Settings& outSettings) {
    JsonValue root;
    JsonParser parser(json);
    if (!parser.Parse(root) || root.type != JsonValue::Type::Object) return false;

    Settings s = outSettings;

    if (const auto* d = root.Find("display")) {
        if (const auto* v = d->Find("enabled")) s.display.enabled = v->AsBool(s.display.enabled);
        if (const auto* v = d->Find("monitorMode")) {
            std::string m = v->AsString("all");
            s.display.monitorMode = (m == "selected") ? MonitorMode::Selected : MonitorMode::All;
        }
        if (const auto* v = d->Find("monitorEnabled"); v && v->type == JsonValue::Type::Object) {
            s.display.monitorEnabled.clear();
            for (const auto& kv : v->objVal) {
                s.display.monitorEnabled[Utf8ToWide(kv.first)] = kv.second.AsBool(true);
            }
        }
        if (const auto* v = d->Find("snowfallDensity")) s.display.snowfallDensity = v->AsFloat(s.display.snowfallDensity);
        if (const auto* v = d->Find("snowflakeSize")) s.display.snowflakeSize = v->AsFloat(s.display.snowflakeSize);
        if (const auto* v = d->Find("fallingSpeed")) s.display.fallingSpeed = v->AsFloat(s.display.fallingSpeed);
        if (const auto* v = d->Find("windStrength")) s.display.windStrength = v->AsFloat(s.display.windStrength);
        if (const auto* v = d->Find("randomWind")) s.display.randomWind = v->AsBool(s.display.randomWind);
    }

    if (const auto* a = root.Find("accumulation")) {
        if (const auto* v = a->Find("enabled")) s.accumulation.enabled = v->AsBool(s.accumulation.enabled);
        if (const auto* v = a->Find("unlimitedDepth")) s.accumulation.unlimitedDepth = v->AsBool(s.accumulation.unlimitedDepth);
        if (const auto* v = a->Find("accumulationSpeed")) s.accumulation.accumulationSpeed = v->AsFloat(s.accumulation.accumulationSpeed);
        if (const auto* v = a->Find("maxSnowDepth")) s.accumulation.maxSnowDepth = v->AsFloat(s.accumulation.maxSnowDepth);
        if (const auto* v = a->Find("windowMaxSnowDepth")) s.accumulation.windowMaxSnowDepth = v->AsFloat(s.accumulation.windowMaxSnowDepth);
        if (const auto* v = a->Find("shovelWidth")) s.accumulation.shovelWidth = v->AsFloat(s.accumulation.shovelWidth);
        if (const auto* v = a->Find("fireplaceHeatRadius")) s.accumulation.fireplaceHeatRadius = v->AsFloat(s.accumulation.fireplaceHeatRadius);
        if (const auto* v = a->Find("fireplaceMeltSpeed")) s.accumulation.fireplaceMeltSpeed = v->AsFloat(s.accumulation.fireplaceMeltSpeed);
    }

    if (const auto* p = root.Find("physics")) {
        if (const auto* v = p->Find("collectionSensitivity")) s.physics.collectionSensitivity = v->AsFloat(s.physics.collectionSensitivity);
        if (const auto* v = p->Find("throwingStrength")) s.physics.throwingStrength = v->AsFloat(s.physics.throwingStrength);
        if (const auto* v = p->Find("gravity")) s.physics.gravity = v->AsFloat(s.physics.gravity);
        if (const auto* v = p->Find("restitution")) s.physics.restitution = v->AsFloat(s.physics.restitution);
        if (const auto* v = p->Find("breakThreshold")) s.physics.breakThreshold = v->AsFloat(s.physics.breakThreshold);
        if (const auto* v = p->Find("snowmanDecorations")) s.physics.snowmanDecorations = v->AsBool(s.physics.snowmanDecorations);
    }

    if (const auto* perf = root.Find("performance")) {
        if (const auto* v = perf->Find("fpsLimit")) s.performance.fpsLimit = v->AsInt(s.performance.fpsLimit);
        if (const auto* v = perf->Find("particleLimit")) s.performance.particleLimit = v->AsInt(s.performance.particleLimit);
        if (const auto* v = perf->Find("lowResourceMode")) s.performance.lowResourceMode = v->AsBool(s.performance.lowResourceMode);
        if (const auto* v = perf->Find("adaptiveIdleFps")) s.performance.adaptiveIdleFps = v->AsBool(s.performance.adaptiveIdleFps);
        if (const auto* v = perf->Find("idleTimeoutSec")) s.performance.idleTimeoutSec = v->AsInt(s.performance.idleTimeoutSec);
        if (const auto* v = perf->Find("pauseOnFullscreen")) s.performance.pauseOnFullscreen = v->AsBool(s.performance.pauseOnFullscreen);
    }

    if (const auto* g = root.Find("general")) {
        if (const auto* v = g->Find("startWithWindows")) s.general.startWithWindows = v->AsBool(s.general.startWithWindows);
        if (const auto* v = g->Find("paused")) s.general.paused = v->AsBool(s.general.paused);
        if (const auto* v = g->Find("persistScene")) s.general.persistScene = v->AsBool(s.general.persistScene);
    }

    s.ClampAll();
    outSettings = std::move(s);
    return true;
}

bool SettingsStorage::LoadSettings(Settings& outSettings, const std::filesystem::path& path) {
    std::string content;
    if (!ReadTextFile(path, content)) return false;
    return DeserializeSettings(content, outSettings);
}

bool SettingsStorage::SaveSettings(const Settings& settings, const std::filesystem::path& path) {
    return WriteTextFile(path, SerializeSettings(settings));
}

std::string SettingsStorage::SerializeSceneState(const SavedSceneState& state) {
    std::ostringstream os;
    os << std::fixed << std::setprecision(2);
    os << "{\n  \"version\": 1,\n  \"monitors\": [\n";
    for (size_t mi = 0; mi < state.monitors.size(); ++mi) {
        const auto& m = state.monitors[mi];
        if (mi > 0) os << ",\n";
        os << "    {\n";
        os << "      \"deviceName\": \"" << EscapeJson(WideToUtf8(m.deviceName)) << "\",\n";
        os << "      \"taskbarCellSize\": " << m.taskbarCellSize << ",\n";
        os << "      \"taskbarHeights\": [";
        for (size_t i = 0; i < m.taskbarHeights.size(); ++i) {
            if (i > 0) os << ",";
            os << m.taskbarHeights[i];
        }
        os << "],\n";

        os << "      \"snowballs\": [";
        for (size_t i = 0; i < m.snowballs.size(); ++i) {
            const auto& b = m.snowballs[i];
            if (i > 0) os << ",";
            os << "\n        {\"id\":" << b.id
               << ",\"x\":" << b.localX
               << ",\"y\":" << b.localY
               << ",\"r\":" << b.radius
               << ",\"a\":" << b.angle
               << ",\"s\":" << b.speckleSeed << "}";
        }
        if (!m.snowballs.empty()) os << "\n      ";
        os << "],\n";

        os << "      \"snowmen\": [";
        for (size_t i = 0; i < m.snowmen.size(); ++i) {
            const auto& sm = m.snowmen[i];
            if (i > 0) os << ",";
            os << "\n        {\"balls\":[";
            for (size_t k = 0; k < sm.ballIds.size(); ++k) {
                if (k > 0) os << ",";
                os << sm.ballIds[k];
            }
            os << "],\"decorated\":" << (sm.decorated ? "true" : "false")
               << ",\"hatTilt\":" << sm.hatTilt
               << ",\"scarf\":" << sm.scarfColorIndex << "}";
        }
        if (!m.snowmen.empty()) os << "\n      ";
        os << "],\n";

        os << "      \"fireplaces\": [";
        for (size_t i = 0; i < m.fireplaces.size(); ++i) {
            const auto& fp = m.fireplaces[i];
            if (i > 0) os << ",";
            os << "\n        {\"id\":" << fp.id
               << ",\"x\":" << fp.localX
               << ",\"y\":" << fp.localY
               << ",\"r\":" << fp.heatRadius << "}";
        }
        if (!m.fireplaces.empty()) os << "\n      ";
        os << "]\n    }";
    }
    os << "\n  ]\n}\n";
    return os.str();
}

bool SettingsStorage::DeserializeSceneState(const std::string& json, SavedSceneState& outState) {
    JsonValue root;
    JsonParser parser(json);
    if (!parser.Parse(root) || root.type != JsonValue::Type::Object) return false;

    SavedSceneState result;
    const auto* monitors = root.Find("monitors");
    if (!monitors || monitors->type != JsonValue::Type::Array) {
        outState = std::move(result);
        return true;
    }

    for (const auto& mj : monitors->arrVal) {
        if (mj.type != JsonValue::Type::Object) continue;
        SavedMonitorScene ms;
        if (const auto* v = mj.Find("deviceName")) ms.deviceName = Utf8ToWide(v->AsString(""));
        if (const auto* v = mj.Find("taskbarCellSize")) ms.taskbarCellSize = std::max(1.0f, v->AsFloat(4.0f));
        if (const auto* h = mj.Find("taskbarHeights"); h && h->type == JsonValue::Type::Array) {
            ms.taskbarHeights.reserve(h->arrVal.size());
            for (const auto& x : h->arrVal) ms.taskbarHeights.push_back(std::max(0.0f, x.AsFloat(0.0f)));
        }
        if (const auto* bs = mj.Find("snowballs"); bs && bs->type == JsonValue::Type::Array) {
            for (const auto& bj : bs->arrVal) {
                SavedSnowball b;
                if (const auto* v = bj.Find("id")) b.id = v->AsU64(0);
                if (const auto* v = bj.Find("x")) b.localX = v->AsFloat(0.0f);
                if (const auto* v = bj.Find("y")) b.localY = v->AsFloat(0.0f);
                if (const auto* v = bj.Find("r")) b.radius = std::max(6.0f, v->AsFloat(14.0f));
                if (const auto* v = bj.Find("a")) b.angle = v->AsFloat(0.0f);
                if (const auto* v = bj.Find("s")) b.speckleSeed = v->AsU32(0);
                ms.snowballs.push_back(b);
            }
        }
        if (const auto* sms = mj.Find("snowmen"); sms && sms->type == JsonValue::Type::Array) {
            for (const auto& smj : sms->arrVal) {
                SavedSnowman sm;
                if (const auto* ids = smj.Find("balls"); ids && ids->type == JsonValue::Type::Array) {
                    for (const auto& idv : ids->arrVal) sm.ballIds.push_back(idv.AsU64(0));
                }
                if (const auto* v = smj.Find("decorated")) sm.decorated = v->AsBool(true);
                if (const auto* v = smj.Find("hatTilt")) sm.hatTilt = v->AsFloat(0.0f);
                if (const auto* v = smj.Find("scarf")) sm.scarfColorIndex = v->AsInt(0);
                if (!sm.ballIds.empty()) ms.snowmen.push_back(std::move(sm));
            }
        }
        if (const auto* fps = mj.Find("fireplaces"); fps && fps->type == JsonValue::Type::Array) {
            for (const auto& fj : fps->arrVal) {
                SavedFireplace fp;
                if (const auto* v = fj.Find("id")) fp.id = v->AsU64(0);
                if (const auto* v = fj.Find("x")) fp.localX = v->AsFloat(0.0f);
                if (const auto* v = fj.Find("y")) fp.localY = v->AsFloat(0.0f);
                if (const auto* v = fj.Find("r")) fp.heatRadius = Clamp(v->AsFloat(220.0f), 100.0f, 500.0f);
                ms.fireplaces.push_back(fp);
            }
        }
        result.monitors.push_back(std::move(ms));
    }

    outState = std::move(result);
    return true;
}

bool SettingsStorage::LoadSceneState(SavedSceneState& outState, const std::filesystem::path& path) {
    std::string content;
    if (!ReadTextFile(path, content)) return false;
    return DeserializeSceneState(content, outState);
}

bool SettingsStorage::SaveSceneState(const SavedSceneState& state, const std::filesystem::path& path) {
    return WriteTextFile(path, SerializeSceneState(state));
}

} // namespace desktopsnow
