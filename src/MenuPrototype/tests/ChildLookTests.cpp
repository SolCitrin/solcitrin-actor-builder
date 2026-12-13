// 1.1.0-test22: the child mod look (item 136): which head parts are the game's own, the starter made for a child mod, and
// its flat skin picture. With an argument (a shipped starter folder) it also checks the real files.
#include "ChildLook.h"

#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace CL = NPCB::ChildLook;
namespace LR = NPCB::LookRestore;

namespace
{
    int failures = 0, checks = 0;
    void Check(bool ok, const std::string& what)
    {
        if (!ok) { std::cout << "FAIL " << what << '\n'; ++failures; }
        ++checks;
    }
    std::string Read(const std::string& path)
    {
        std::ifstream in(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    }
    std::uint32_t At(const std::string& d, std::size_t i)
    {
        std::uint32_t v = 0;
        for (int n = 3; n >= 0; --n) { v = v << 8 | static_cast<unsigned char>(d[i + static_cast<std::size_t>(n)]); }
        return v;
    }

    // ---- 1.1.0-test24: the child shape (ChildShape.h) ----
    namespace CS = NPCB::ChildShape;
    template <class T> void Put(std::string& s, T v) { s.append(reinterpret_cast<const char*>(&v), sizeof(T)); }
    void PutText(std::string& s, const std::string& t) { Put(s, static_cast<std::uint32_t>(t.size())); s += t; }
    // Three points; the shapes Other (moves x) and NordRace (moves z by -0.5).
    std::string MakeTri(bool uv)
    {
        std::string s = "FRTRI003";
        for (const int v : {3, 1, 0, 0, 0, uv ? 3 : 0, uv ? 1 : 0, 2, 0, 0, 0, 0, 0, 0}) { Put(s, v); }
        for (int i = 0; i < 9; ++i) { Put(s, static_cast<float>(i)); }
        for (int i = 0; i < 3; ++i) { Put(s, i); }
        if (uv) { for (int i = 0; i < 6 + 3; ++i) { Put(s, 0); } }
        for (const char* name : {"Other", "NordRace"}) {
            PutText(s, std::string(name) + '\0');
            Put(s, 0.5f);
            for (int i = 0; i < 3; ++i) { const bool nord = name[0] == 'N'; Put(s, static_cast<short>(nord ? 0 : 2)); Put(s, static_cast<short>(0)); Put(s, static_cast<short>(nord ? -1 : 0)); }
        }
        return s;
    }
    std::string MakeNif(const std::vector<CS::Shape>& shapes)
    {
        std::string s = "Gamebryo File Format, Version 20.2.0.7\n";
        Put(s, 0x14020007u); Put(s, static_cast<char>(1)); Put(s, 12u); Put(s, static_cast<std::uint32_t>(shapes.size() + 1)); Put(s, 100u);
        for (int i = 0; i < 3; ++i) { Put(s, static_cast<char>(1)); Put(s, static_cast<char>(0)); }
        Put(s, static_cast<std::uint16_t>(2)); PutText(s, "NiNode"); PutText(s, "BSDynamicTriShape");
        Put(s, static_cast<std::uint16_t>(0)); for (std::size_t i = 0; i < shapes.size(); ++i) { Put(s, static_cast<std::uint16_t>(1)); }
        std::vector<std::string> blocks{"node"};
        for (std::uint32_t i = 0; i < shapes.size(); ++i) {
            std::string b; Put(b, i); Put(b, 1u); Put(b, 0u);
            b += std::string(4 + 4 + 12 + 36 + 4 + 4 + 16 + 12 + 8 + 2, '\1');
            Put(b, static_cast<std::uint16_t>(shapes[i].points.size())); Put(b, 8u); b += std::string(8, '\2');
            Put(b, static_cast<std::uint32_t>(shapes[i].points.size() * 16));
            for (const auto& p : shapes[i].points) { Put(b, p.x); Put(b, p.y); Put(b, p.z); Put(b, 1.0f); }
            blocks.push_back(b);
        }
        for (const auto& b : blocks) { Put(s, static_cast<std::uint32_t>(b.size())); }
        Put(s, static_cast<std::uint32_t>(shapes.size())); Put(s, 32u); for (const auto& x : shapes) { PutText(s, x.name); }
        Put(s, 0u);
        for (const auto& b : blocks) { s += b; }
        return s;
    }
    bool Near(float a, float b) { return std::abs(a - b) < 0.0002f; }
    void ShapeTests(const std::string& starter)
    {
        for (const bool uv : {false, true}) {
            const auto file = MakeTri(uv);
            const auto t = CS::ReadTri(file, "nordrace");
            Check(t.base.size() == 3 && t.found && t.move.size() == 3 && Near(t.base[2].z, 8) && Near(t.move[1].z, -0.5f) && Near(t.move[1].x, 0), "a shape file: points and the named shape");
            const auto none = CS::ReadTri(file, "BretonRace");
            Check(none.base.size() == 3 && !none.found && none.move.empty(), "a shape that is not in it");
            bool safe = true;
            for (std::size_t n = 0; n < file.size(); ++n) { safe = safe && CS::ReadTri(std::string_view(file).substr(0, n), "NordRace").base.empty(); }
            Check(safe, "a cut shape file gives nothing, at any length");
        }
        Check(CS::ReadTri("", "x").base.empty() && CS::ReadTri("FRTRI003" + std::string(400, '\xFF'), "x").base.empty(), "not a shape file");

        const CS::Verts done{{1, 2, 3}, {4, 5, 6}, {7, 8, 9}};
        const auto nif = MakeNif({{"Hair", CS::Verts(5)}, {"Head", done}});
        const auto shapes = CS::ReadFaceNif(nif);
        Check(shapes.size() == 2 && shapes[1].name == "Head" && shapes[1].points.size() == 3 && Near(shapes[1].points[2].y, 8), "a face file: every shape with its points");
        bool safe = true;
        for (std::size_t n = 0; n < nif.size(); ++n) { safe = safe && CS::ReadFaceNif(std::string_view(nif).substr(0, n)).size() < 2; }
        Check(safe && CS::ReadFaceNif("").empty() && CS::ReadFaceNif("Gamebryo File Format, Version 20.2.0.7\n" + std::string(300, '\xFF')).empty(), "a cut or broken face file never gives all of it");
        Check(CS::ShapeFor(shapes, "head", 3) == &shapes[1] && CS::ShapeFor(shapes, "OtherHead", 3) == &shapes[1], "by name, or the only one with as many points");
        Check(!CS::ShapeFor(shapes, "Head", 4), "never one with another point count");
        const std::vector<CS::Shape> two{{"A", CS::Verts(3)}, {"B", CS::Verts(3)}, {"C", CS::Verts(3)}};
        Check(!CS::ShapeFor(two, "X", 3) && CS::ShapeFor(two, "C", 3) == &two[2], "two that fit: only the name decides");

        const CS::Verts base(3, {1, 1, 1}), race(3, {0, 0, 0.5f}), skinny(3, {0, 0.4f, 0}), goal(3, {1, 2, 2});
        const auto s = CS::Sculpt(base, race, skinny, 50, goal);
        Check(s.size() == 3 && Near(s[0].x, 0) && Near(s[0].y, 0.8f) && Near(s[0].z, 0.5f), "sculpt = finished - model - race - half the thin shape at weight 50");
        Check(Near(CS::Sculpt(base, {}, {}, 50, goal)[0].z, 1), "no race or thin shape: just the difference");
        Check(CS::Sculpt(base, race, skinny, 50, CS::Verts(4)).empty() && CS::Sculpt(base, CS::Verts(2), {}, 50, goal).empty() && CS::Sculpt(base, {}, {}, 50, CS::Verts(3, {90, 0, 0})).empty(), "files that don't belong together: nothing");
        Check(Near(CS::Largest(s), std::sqrt(0.89f)), "the largest move");

        const auto host = CS::SculptJson("actors\\character/head.tri", {{0, 0, 0}, {0.5f, -0.25f, 0.00001f}});
        Check(host == "{\"host\": \"actors\\\\character\\\\head.tri\", \"data\": [[1,5000,-2500,0]]}", "RaceMenu's sculpt text: " + host);
        Check(CS::SculptJson("a.tri", CS::Verts(3)).empty() && CS::SculptJson("", s).empty(), "nothing moves, or no file: no text");
        Check(CS::WithSculpt(starter, host).empty(), "a preset without an empty sculpt stays away from it");
        const std::string shipped = "{\"morphs\": {\"sculpt\": null, \"sculptDivisor\": 10000}}";
        Check(CS::WithSculpt(shipped, host) == "{\"morphs\": {\"sculpt\": [" + host + "], \"sculptDivisor\": 10000}}", "the starter with the sculpt");
    }
}

int main(int argc, char** argv)
{
    Check(CL::IsGamePart("Skyrim.esm|051401") && CL::IsGamePart("Skyrim.esm|0511CA") && CL::IsGamePart("skyrim.esm|0511cb"), "child face, mouth, eyes are the game's");
    Check(CL::IsGamePart("Skyrim.esm|01C22E") && CL::IsGamePart("Skyrim.esm|01C558") && CL::IsGamePart("Skyrim.esm|01C290"), "the child hairs are the game's");
    Check(!CL::IsGamePart("RSkyrimChildren.esm|00183F") && !CL::IsGamePart("RSkyrimChildren.esm|051401"), "a mod's part is not, whatever its number");
    Check(!CL::IsGamePart("Skyrim.esm|051402") && !CL::IsGamePart("") && !CL::IsGamePart("Skyrim.esm"), "other parts and broken texts are not");

    std::string starter =
        "{\n   \"actor\": {\n      \"hairColor\": 3685164,\n      \"weight\": 50.0\n   },\n   \"headParts\": [\n      {\n         \"formId\": 332801,\n"
        "         \"formIdentifier\": \"Skyrim.esm|051401\",\n         \"type\": 1\n      },\n      {\n         \"formId\": 332234,\n"
        "         \"formIdentifier\": \"Skyrim.esm|0511CA\",\n         \"type\": 0\n      }\n   ],\n   \"morphs\": {\"default\": {\"morphs\": [0.0], \"presets\": [1]}},\n"
        "   \"tintInfo\": [\n      {\n         \"color\": 4285555030,\n         \"index\": 1\n      }\n   ],\n   \"version\": {\"formatVersion\": 3}\n}";
    const std::vector<CL::Part> rs{{0x0500183F, "RSkyrimChildren.esm|00183F", 1}, {0x05001845, "RSkyrimChildren.esm|001845", 2}, {0x0001C22E, "Skyrim.esm|01C22E", 3}};
    const auto check = [&](const std::string& from, const char* what) {
        const auto text = CL::StarterWith(from, rs, 0xB79C91);
        const auto ids = LR::PresetHeadPartIds(text);
        Check(ids == std::vector<std::string>{"RSkyrimChildren.esm|00183F", "RSkyrimChildren.esm|001845", "Skyrim.esm|01C22E"}, std::string(what) + ": exactly the mod's parts");
        std::uint32_t argb = 0;
        Check(LR::LegacySkinTone(text, argb) && argb == 0xFFB79C91, std::string(what) + ": the mod's skin colour");
        std::uint32_t hair = 0, was = 0;
        Check(LR::HairColorOf(text, hair) && LR::HairColorOf(from, was) && hair == was, std::string(what) + ": the hair colour stays");
        Check(text.find("\"version\"") != std::string::npos && text.find("051401") == std::string::npos, std::string(what) + ": the rest stays, the game's head is gone");
        Check(!LR::HoldsChildHead(text), std::string(what) + ": not known as the game's head (IsModFace covers it)");
        int depth = 0;
        for (const char c : text) { depth += c == '{' || c == '[' ? 1 : c == '}' || c == ']' ? -1 : 0; }
        Check(depth == 0, std::string(what) + ": brackets match");
    };
    check(starter, "sample starter");
    Check(CL::StarterWith(starter, {}, 1).empty(), "no parts: no starter");
    Check(CL::StarterWith(starter, {{0, "A.esp|000001", 1}}, 1).empty() && CL::StarterWith(starter, {{5, "", 1}}, 1).empty(), "a missing part: no starter");
    Check(CL::StarterWith("{}", rs, 1).empty() && CL::StarterWith("", rs, 1).empty(), "not a starter: nothing");

    const auto dds = CL::FlatTint(0x706156);
    Check(dds.size() == 128 + 4 * 5461, "the picture is 64 x 64 with 7 levels");
    Check(dds.substr(0, 4) == "DDS " && At(dds, 4) == 124 && At(dds, 12) == 64 && At(dds, 28) == 7 && At(dds, 76) == 32, "its header");
    Check(At(dds, 128) == 0xFF706156 && At(dds, dds.size() - 4) == 0xFF706156, "one colour, opaque");
    if (argc > 1) {
        const std::string root = argv[1];
        const auto shipped = Read(root + "/Textures/CharGen/Exported/NPCB_Start_NordChildMale.dds");
        Check(!shipped.empty() && shipped == dds, "byte for byte the shipped Nord child picture");
        for (const char* people : {"Nord", "Imperial", "Redguard", "Breton"}) {
            for (const char* sex : {"Male", "Female"}) {
                const auto key = "NPCB_Start_" + std::string(people) + "Child" + sex;
                const auto text = Read(root + "/SKSE/Plugins/CharGen/Exported/" + key + ".jslot");
                Check(!text.empty(), key + " is there");
                check(text, key.c_str());
                Check(!NPCB::ChildShape::WithSculpt(text, "{}").empty(), key + " takes a sculpt");
                if (argc > 2) { std::ofstream(std::string(argv[2]) + "/" + key + ".json", std::ios::binary) << CL::StarterWith(text, rs, 0xB79C91); }
            }
        }
    }
    ShapeTests(starter);
    std::cout << "ChildLookTests: " << checks - failures << "/" << checks << " passed\n";
    return failures ? 1 : 0;
}
