// C++17, no host/SDK dependency. File format and build directions: demos/README.md.
#include "../core/instrument.h"
#include "../core/patch.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <locale>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace {
using namespace chipcore;
using U32 = std::uint32_t;
constexpr std::size_t maxBytes = 4 * 1024 * 1024, maxEvents = 65536;
constexpr int block = 128;
enum class Kind { on, off, cc, bend, param, tempo, program };
struct Event { U32 at; Kind kind; int key; float val; };
struct Score { U32 rate = 0, frames = 0; std::vector<Event> events; };
using Error = std::runtime_error;

U32 number(const std::string& s, U32 lo, U32 hi) {
    U32 n = 0;
    auto parsed = std::from_chars(s.data(), s.data() + s.size(), n);
    if (parsed.ec != std::errc{} || parsed.ptr != s.data() + s.size() || n < lo || n > hi)
        throw Error("integer outside [" + std::to_string(lo) + ", " + std::to_string(hi) + "]: " + s);
    return n;
}
float real(const std::string& s, float lo, float hi) {
    std::istringstream v(s);
    v.imbue(std::locale::classic());
    float n;
    if (!(v >> n) || !v.eof() || !std::isfinite(n) || n < lo || n > hi)
        throw Error("invalid or out-of-range value: " + s);
    return n;
}
int paramIndex(const std::string& id) {
    for (int i = 0; i < kParamCount; ++i) if (id == params[i].id) return i;
    throw Error("unknown parameter id: " + id);
}
void parseLine(Score& score, std::string line) {
    if (const auto comment = line.find('#'); comment != std::string::npos) line.resize(comment);
    std::istringstream fields(line);
    fields.imbue(std::locale::classic());
    std::vector<std::string> t;
    for (std::string value; fields >> value;) t.push_back(value);
    if (t.empty()) return;
    auto arity = [&](std::size_t n) { if (t.size() != n) throw Error("wrong number of fields"); };
    if (!score.rate) {
        arity(4);
        if (t[0] != "chipcore" || t[1] != "1") throw Error("expected chipcore 1 RATE FRAMES");
        score.rate = number(t[2], 22050, 192000);
        constexpr U32 riffMax = (std::numeric_limits<U32>::max() - 36u) / 4u;
        score.frames = number(t[3], 1, riffMax);
        if (score.frames > score.rate * 600u) throw Error("duration exceeds 600 seconds");
        return;
    }
    if (score.events.size() == maxEvents) throw Error("too many events");
    if (t.size() < 3) throw Error("expected FRAME OPCODE ARG...");
    U32 at = number(t[0], 0, score.frames - 1);
    if (!score.events.empty() && at < score.events.back().at) throw Error("offsets must not decrease");
    auto midi = [&](std::size_t i) { return static_cast<int>(number(t[i], 0, 127)); };
    Event e{at, Kind::on, 0, 0};
    if (t[1] == "on") { arity(4); e.key = midi(2); e.val = float(midi(3)); }
    else if (t[1] == "off") { arity(3); e.kind = Kind::off; e.key = midi(2); }
    else if (t[1] == "cc") {
        arity(4); e.kind = Kind::cc; e.key = midi(2); e.val = float(midi(3));
        if (e.key != 64 && e.key != 120 && e.key != 123) throw Error("supported controllers: 64, 120, 123");
    }
    else if (t[1] == "bend") { arity(3); e.kind = Kind::bend; e.key = int(number(t[2], 0, 16383)); }
    else if (t[1] == "param") {
        arity(4); e.kind = Kind::param; e.key = paramIndex(t[2]);
        e.val = real(t[3], params[e.key].min, params[e.key].max);
        if (params[e.key].steps && std::round(e.val) != e.val) throw Error("expected discrete parameter position");
    }
    else if (t[1] == "tempo") { arity(3); e.kind = Kind::tempo; e.val = real(t[2], 1, 1000); }
    else if (t[1] == "program") {
        arity(3); e.kind = Kind::program; e.key = int(number(t[2], 0, kProgramCount - 1));
    }
    else throw Error("unknown opcode: " + t[1]);
    score.events.push_back(e);
}
Score load(const fs::path& path) {
    if (!fs::is_regular_file(path) || fs::file_size(path) > maxBytes)
        throw Error("score must be a regular file <= 4 MiB");
    std::ifstream in(path, std::ios::binary);
    if (!in) throw Error("cannot open score");
    Score score;
    char buf[514];
    std::size_t consumed = 0;
    unsigned lineNo = 0;
    for (;;) {
        in.getline(buf, sizeof buf);
        ++lineNo;
        auto count = static_cast<std::size_t>(in.gcount());
        if (in.bad() || (in.fail() && !in.eof())) throw Error("line " + std::to_string(lineNo) + ": read error or overlong line");
        if (!count) break;
        consumed += count;
        if (consumed > maxBytes) throw Error("score exceeds 4 MiB");
        // gcount() includes the delimiter, except on the final unterminated line.
        std::string line(buf, count - (in.eof() ? 0u : 1u));
        try {
            if (line.size() > 512 || line.find('\0') != std::string::npos) throw Error("invalid score line");
            parseLine(score, line);
        } catch (const Error& e) { throw Error("line " + std::to_string(lineNo) + ": " + e.what()); }
        if (in.eof()) break;
    }
    if (!score.rate) throw Error("missing score header");
    return score;
}
void apply(Instrument& synth, const Event& e) {
    switch (e.kind) {
    case Kind::on: if (e.val == 0) synth.noteOff(e.key); else synth.noteOn(e.key, int(e.val)); break;
    case Kind::off: synth.noteOff(e.key); break;
    case Kind::cc:
        if (e.key == 64) synth.sustain(e.val >= 64);
        else synth.reset();
        break;
    case Kind::bend: synth.bendWheel(float(e.key - 8192) / 8192.f); break;
    case Kind::param: synth.setParam(e.key, e.val); break;
    case Kind::tempo: synth.tempo(e.val); break;
    case Kind::program:
        for (int p = 0; p < kParamCount; ++p) synth.setParam(p, programs[e.key].values[p]);
        break;
    }
}
void le(std::ostream& out, U32 value, int bytes) {
    for (int i = 0; i < bytes; ++i) { out.put(static_cast<char>(value & 255)); value >>= 8; }
}
void render(const Score& score, const fs::path& path) {
    // Nothing is published until the final block is rendered, written and closed.
    if (fs::exists(path)) throw Error("output already exists (choose a new path)");
    fs::path stage = path;
    stage += ".render-tmp";
    if (!fs::create_directory(stage)) throw Error("staging directory exists: " + stage.string());
    fs::path temp = stage / "output.wav";
    struct Cleanup {
        fs::path temp, dir;
        ~Cleanup() { std::error_code ec; fs::remove(temp, ec); fs::remove(dir, ec); }
    } cleanup{temp, stage};
    std::ofstream out(temp, std::ios::binary);
    out.exceptions(std::ios::badbit | std::ios::failbit);
    U32 dataBytes = score.frames * 4u;
    out.write("RIFF", 4); le(out, 36u + dataBytes, 4); out.write("WAVEfmt ", 8);
    le(out, 16, 4); le(out, 1, 2); le(out, 2, 2); le(out, score.rate, 4);
    le(out, score.rate * 4u, 4); le(out, 4, 2); le(out, 16, 2);
    out.write("data", 4); le(out, dataBytes, 4);
    auto synth = std::make_unique<Instrument>();
    synth->prepare(score.rate);
    synth->reset();
    for (int i = 0; i < kParamCount; ++i) synth->setParam(i, params[i].def);
    synth->tempo(120);
    std::array<float, block> l{}, r{};
    std::array<unsigned char, block * 4> pcm{};
    U32 clipped = 0;
    std::size_t next = 0;
    for (U32 pos = 0; pos < score.frames;) {
        while (next < score.events.size() && score.events[next].at == pos) apply(*synth, score.events[next++]);
        U32 until = next == score.events.size() ? score.frames : score.events[next].at;
        int n = int(std::min<U32>(block, until - pos));
        l.fill(0); r.fill(0);
        synth->render(l.data(), r.data(), n);
        for (int i = 0; i < n; ++i) {
            for (int ch = 0; ch < 2; ++ch) {
                float v = ch ? r[i] : l[i];
                if (!std::isfinite(v)) throw Error("non-finite sample at frame " + std::to_string(pos + i));
                if (std::fabs(v) > 1) ++clipped;
                v = std::clamp(v, -1.f, 1.f);
                auto s = static_cast<std::uint16_t>(std::lround(v * (v < 0 ? 32768.f : 32767.f)));
                pcm[4 * i + 2 * ch] = static_cast<unsigned char>(s & 255);
                pcm[4 * i + 2 * ch + 1] = static_cast<unsigned char>(s >> 8);
            }
        }
        out.write(reinterpret_cast<const char*>(pcm.data()), n * 4);
        pos += U32(n);
    }
    out.close();
    fs::rename(temp, path);
    std::cout << score.frames << " frames @ " << score.rate << " Hz; " << clipped << " clipped channel samples\n";
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 3) {
            std::cerr << "usage: offline_renderer INPUT.events NEW_OUTPUT.wav\nSee demos/README.md for the score format.\n";
            return 2;
        }
        render(load(argv[1]), argv[2]);
        return 0;
    } catch (const std::exception& e) { std::cerr << "offline_renderer: " << e.what() << '\n'; return 1; }
}
