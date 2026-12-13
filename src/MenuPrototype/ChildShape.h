#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

// 1.1.0-test24 (item 136): the child SHAPE of an installed child mod. RS Children Overhaul's head part alone is an adult-looking
// head; the child's nose, jaw and cheeks exist only in the finished face files (FaceGen) of the mod's own children. The game
// builds a head as: model + race shape + "SkinnyMorph" x (1 - weight / 100) + sliders + RaceMenu's sculpt (checked against
// RS's Dagny and Nelkir 2026-12-12: equal to 0.01 units). So the sculpt our child needs = the mod's finished face minus the
// first three. Everything is read from the files the user has installed; nothing of the child mod is shipped.
// Pure byte reading without game types, so the native tests cover it. Every read is bounds-checked: a file that is not what it
// should be gives an empty answer, never a crash.
namespace NPCB::ChildShape
{
    struct Vec { float x = 0, y = 0, z = 0; };
    using Verts = std::vector<Vec>;

    class Reader
    {
    public:
        explicit Reader(std::string_view data) : bytes(data) {}
        bool Good() const { return ok; }
        std::size_t At() const { return pos; }
        void Skip(std::uint64_t count) { if (!ok || count > bytes.size() - pos) { ok = false; } else { pos += static_cast<std::size_t>(count); } }
        template <class T> T Get()
        {
            T v{};
            if (!ok || sizeof(T) > bytes.size() - pos) { ok = false; return v; }
            std::memcpy(&v, bytes.data() + pos, sizeof(T));
            pos += sizeof(T);
            return v;
        }
        std::string_view Text(std::uint64_t length)
        {
            const auto from = pos;
            Skip(length);
            return ok ? bytes.substr(from, static_cast<std::size_t>(length)) : std::string_view{};
        }

    private:
        std::string_view bytes;
        std::size_t pos = 0;
        bool ok = true;
    };

    inline constexpr std::uint32_t kMaxVerts = 20000;

    inline bool SameName(std::string_view a, std::string_view b)
    {
        const auto low = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; };
        return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [&](char x, char y) { return low(x) == low(y); });
    }

    // A face shape file (FRTRI003): the model's points, and the moves of the shape with this name.
    struct Tri
    {
        Verts base;         // empty: not a readable file
        bool found = false; // the named shape is in it
        Verts move;         // its moves, one per point (empty when not found)
    };
    inline Tri ReadTri(std::string_view data, std::string_view shape)
    {
        Tri out;
        Reader r(data);
        if (r.Text(8) != "FRTRI003") { return out; }
        const auto verts = r.Get<std::uint32_t>(), tris = r.Get<std::uint32_t>(), quads = r.Get<std::uint32_t>();
        r.Skip(8);
        const auto uvs = r.Get<std::uint32_t>(), flags = r.Get<std::uint32_t>(), shapes = r.Get<std::uint32_t>();
        r.Skip(4);
        const auto extra = r.Get<std::uint32_t>();
        r.Skip(16);
        if (!r.Good() || !verts || verts > kMaxVerts || shapes > 4096) { return out; }
        Verts base(verts);
        for (auto& v : base) { v.x = r.Get<float>(); v.y = r.Get<float>(); v.z = r.Get<float>(); }
        r.Skip(std::uint64_t{extra} * 12);
        r.Skip(std::uint64_t{tris} * 12 + std::uint64_t{quads} * 16);
        if (flags & 1) { r.Skip(std::uint64_t{uvs} * 8 + std::uint64_t{tris} * 12 + std::uint64_t{quads} * 16); }
        for (std::uint32_t i = 0; i < shapes && r.Good(); ++i) {
            auto name = r.Text(r.Get<std::uint32_t>());
            while (!name.empty() && name.back() == '\0') { name.remove_suffix(1); }
            const auto scale = r.Get<float>();
            if (out.found || !SameName(name, shape)) { r.Skip(std::uint64_t{verts} * 6); continue; }
            out.move.resize(verts);
            for (auto& m : out.move) {
                m.x = static_cast<float>(r.Get<std::int16_t>()) * scale;
                m.y = static_cast<float>(r.Get<std::int16_t>()) * scale;
                m.z = static_cast<float>(r.Get<std::int16_t>()) * scale;
            }
            out.found = r.Good();
        }
        if (!r.Good()) { return {}; }
        out.base = std::move(base);
        return out;
    }

    // Every face shape of a finished face file (NIF 20.2.0.7, Skyrim SE: BSDynamicTriShape keeps its points at the block's end).
    struct Shape
    {
        std::string name;
        Verts points;
    };
    inline std::vector<Shape> ReadFaceNif(std::string_view data)
    {
        const auto line = data.find('\n');
        if (line == std::string_view::npos || !data.starts_with("Gamebryo File Format, Version 20.2.0.7")) { return {}; }
        Reader r(data);
        r.Skip(line + 1);
        if (r.Get<std::uint32_t>() != 0x14020007) { return {}; }
        r.Skip(1 + 4);
        const auto blocks = r.Get<std::uint32_t>();
        if (r.Get<std::uint32_t>() != 100) { return {}; } // Skyrim SE
        for (int i = 0; i < 3; ++i) { r.Skip(r.Get<std::uint8_t>()); }
        const auto typeCount = r.Get<std::uint16_t>();
        if (!r.Good() || blocks > 4096) { return {}; }
        std::vector<std::string_view> types, names;
        for (int i = 0; i < typeCount && r.Good(); ++i) { types.push_back(r.Text(r.Get<std::uint32_t>())); }
        std::vector<std::uint16_t> type(blocks);
        for (auto& t : type) { t = static_cast<std::uint16_t>(r.Get<std::uint16_t>() & 0x7FFF); }
        std::vector<std::uint32_t> size(blocks);
        for (auto& s : size) { s = r.Get<std::uint32_t>(); }
        const auto strings = r.Get<std::uint32_t>();
        r.Skip(4);
        for (std::uint32_t i = 0; i < strings && r.Good(); ++i) { names.push_back(r.Text(r.Get<std::uint32_t>())); }
        r.Skip(std::uint64_t{r.Get<std::uint32_t>()} * 4);
        std::vector<Shape> out;
        for (std::uint32_t i = 0; i < blocks && r.Good(); ++i) {
            const auto block = r.Text(size[i]);
            if (!r.Good()) { return {}; }
            if (type[i] >= types.size() || types[type[i]] != "BSDynamicTriShape") { continue; }
            Reader b(block);
            const auto name = b.Get<std::uint32_t>();
            b.Skip(std::uint64_t{b.Get<std::uint32_t>()} * 4);               // extra data
            b.Skip(4 + 4 + 12 + 36 + 4 + 4 + 16 + 12 + 8 + 2);               // controller .. vertex description, triangle count
            const std::uint32_t verts = b.Get<std::uint16_t>();
            const std::uint64_t tail = std::uint64_t{verts} * 16;
            if (!b.Good() || !verts || name >= names.size() || tail + 4 > block.size() - b.At()) { continue; }
            Reader p(block);
            p.Skip(block.size() - tail - 4);
            if (p.Get<std::uint32_t>() != tail) { continue; }                 // the points are not where they should be
            Shape s{std::string(names[name]), Verts(verts)};
            for (auto& v : s.points) { v.x = p.Get<float>(); v.y = p.Get<float>(); v.z = p.Get<float>(); p.Skip(4); }
            if (p.Good()) { out.push_back(std::move(s)); }
        }
        return out;
    }

    // The finished shape for a head part: the one with its name, else the only one with as many points (the mod's child may
    // wear other eyes or brows; the mod cuts those from the same model). nullptr: none, or more than one fits.
    inline const Shape* ShapeFor(const std::vector<Shape>& shapes, std::string_view part, std::size_t points)
    {
        const Shape* found = nullptr;
        for (const auto& s : shapes) {
            if (s.points.size() != points) { continue; }
            if (SameName(s.name, part)) { return &s; }
            if (found) { found = nullptr; break; }
            found = &s;
        }
        for (const auto& s : shapes) { if (s.points.size() == points && SameName(s.name, part)) { return &s; } }
        return found;
    }

    // What RaceMenu must add to the head the game builds so that it equals `finished`. Empty when the files don't belong
    // together: another point count, or moves no face shape makes.
    inline Verts Sculpt(const Verts& base, const Verts& race, const Verts& skinny, float weight, const Verts& finished)
    {
        constexpr float kFar = 6.0f; // a head is about 22 units high; RS's largest move is 1.1
        if (base.empty() || finished.size() != base.size() || (!race.empty() && race.size() != base.size()) || (!skinny.empty() && skinny.size() != base.size())) { return {}; }
        const float thin = 1.0f - std::clamp(weight, 0.0f, 100.0f) / 100.0f;
        Verts out(base.size());
        for (std::size_t i = 0; i < base.size(); ++i) {
            Vec at = base[i];
            if (!race.empty()) { at.x += race[i].x; at.y += race[i].y; at.z += race[i].z; }
            if (!skinny.empty()) { at.x += skinny[i].x * thin; at.y += skinny[i].y * thin; at.z += skinny[i].z * thin; }
            out[i] = {finished[i].x - at.x, finished[i].y - at.y, finished[i].z - at.z};
            if (!(std::abs(out[i].x) < kFar && std::abs(out[i].y) < kFar && std::abs(out[i].z) < kFar)) { return {}; }
        }
        return out;
    }

    inline float Largest(const Verts& v)
    {
        float far2 = 0;
        for (const auto& p : v) { far2 = std::max(far2, p.x * p.x + p.y * p.y + p.z * p.z); }
        return std::sqrt(far2);
    }

    // One host of a RaceMenu preset's "sculpt" list (whole numbers, 1/10000 unit: the starters' "sculptDivisor").
    // "" when nothing moves, or the file name can't stand in the text.
    inline std::string SculptJson(const std::string& host, const Verts& moves)
    {
        if (host.empty() || host.find('"') != std::string::npos) { return {}; }
        std::string path;
        for (const char c : host) { path += c == '/' ? std::string("\\\\") : c == '\\' ? std::string("\\\\") : std::string(1, c); }
        std::string list;
        for (std::size_t i = 0; i < moves.size(); ++i) {
            const auto whole = [](float v) { return std::lround(v * 10000.0f); };
            const auto x = whole(moves[i].x), y = whole(moves[i].y), z = whole(moves[i].z);
            if (!x && !y && !z) { continue; }
            list += (list.empty() ? "[" : ",[") + std::to_string(i) + "," + std::to_string(x) + "," + std::to_string(y) + "," + std::to_string(z) + "]";
        }
        return list.empty() ? std::string() : "{\"host\": \"" + path + "\", \"data\": [" + list + "]}";
    }

    // The starter with these hosts as its sculpt. "" when it is not a starter as shipped ("sculpt": null, divisor 10000).
    inline std::string WithSculpt(const std::string& preset, const std::string& hosts)
    {
        const std::string none = "\"sculpt\": null";
        const auto at = preset.find(none);
        if (hosts.empty() || at == std::string::npos || preset.find("\"sculptDivisor\": 10000") == std::string::npos) { return {}; }
        std::string out = preset;
        out.replace(at, none.size(), "\"sculpt\": [" + hosts + "]");
        return out;
    }
}
