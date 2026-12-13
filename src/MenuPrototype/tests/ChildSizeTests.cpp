// 1.1.0-test15: the child size rules (ChildSize.h): standing and seated children, heights kept, sizes from the test logs.
#include "ChildSize.h"

#include <iostream>

namespace
{
    namespace C = NPCB::ChildSize;
    int failures = 0;
    void Check(bool ok, const char* what)
    {
        std::cout << (ok ? "ok   " : "FAIL ") << what << '\n';
        failures += ok ? 0 : 1;
    }

    struct Child // a pretend child Actor: what the game shows follows from the reference scale, as TESObjectREFR::SetScale does
    {
        C::State state;
        C::Seen seen{0.8f, 0.8f, 100, 0, true};
        C::Clock::time_point now = C::Clock::now();
        void SetScale(std::uint16_t percent) { seen.refScale = percent; seen.shown = seen.expected * static_cast<float>(percent) / 100.0f; }
        C::Act Tick()
        {
            now += std::chrono::seconds(3);
            const auto act = C::Next(state, seen, now);
            if (act == C::Act::ReferenceScale) { SetScale(C::Own(state, seen)); }
            if (act == C::Act::Rebuild || act == C::Act::Root) { seen.shown = seen.expected * static_cast<float>(seen.refScale) / 100.0f; }
            return act;
        }
    };
}

int main()
{
    {
        Child c;
        Check(c.Tick() == C::Act::Right, "a right child is left alone");
        c.SetScale(125);
        Check(c.Tick() == C::Act::None && c.Tick() == C::Act::ReferenceScale && c.seen.refScale == 100, "standing, setscale 1.25: back on the second check");
        Check(c.Tick() == C::Act::RightAgain, "standing: reported as right again");
    }
    {
        Child c;
        c.seen.standing = false;
        c.SetScale(125);
        Check(c.Tick() == C::Act::None && c.Tick() == C::Act::ReferenceScale && c.seen.refScale == 100, "SEATED, setscale 1.25: back on the second check (test14 A5)");
        Check(c.Tick() == C::Act::RightAgain, "seated: reported as right again");
        c.SetScale(125);
        c.Tick();
        c.seen.standing = true;
        Check(c.Tick() == C::Act::ReferenceScale, "big while sitting, then stands up: still back on the second check");
    }
    {
        Child c;
        c.SetScale(93);
        c.Tick();
        Check(c.state.goodRefScale == 93 && c.seen.refScale == 93, "own height 93% is kept (item 122)");
        c.seen.standing = false;
        c.SetScale(125);
        c.Tick();
        c.Tick();
        Check(c.seen.refScale == 93, "a stuck child gets its OWN height back, seated too");
        Child d;
        d.SetScale(107);
        bool touched = false;
        for (int i = 0; i < 20; ++i) { touched |= d.Tick() != C::Act::Right; }
        Check(!touched, "own height 107% is never touched");
    }
    {
        Child c; // after a load: nothing remembered, already big, the furniture code still holds the real value
        c.seen.standing = false;
        c.SetScale(125);
        c.seen.cachedRef = 97;
        c.Tick();
        Check(c.Tick() == C::Act::ReferenceScale && c.seen.refScale == 97, "leaning at a load: the value the game keeps is used");
        Check(c.state.goodRefScale == 0, "nothing is remembered as good while furniture resizes the child");
    }
    {
        Child c; // a child the game shows at size 1.0 in a lean spot, reference scale right
        c.seen.standing = false;
        c.seen.shown = 1.0f;
        Check(c.Tick() == C::Act::Waits, "lean spot: logged once");
        bool touched = false;
        for (int i = 0; i < 10; ++i) { touched |= c.Tick() != C::Act::None; }
        Check(!touched && c.seen.shown == 1.0f, "lean spot: no 3D rebuild and no root write while it is used");
        c.seen.standing = true;
        Check(c.Tick() == C::Act::None && c.Tick() == C::Act::Rebuild, "still big after getting up: 3D built again on the second check");
        c.seen.shown = 1.0f;
        c.Tick();
        Check(c.Tick() == C::Act::Root, "still big after that: the root scale is written");
        Check(c.Tick() == C::Act::RightAgain && !c.state.noted, "right again");
    }
    {
        Child c; // something keeps making it big
        int fixes = 0, gaveUp = 0;
        for (int i = 0; i < 38; ++i) { // 114 s
            c.SetScale(125);
            const auto act = c.Tick();
            fixes += act == C::Act::ReferenceScale ? 1 : 0;
            gaveUp += act == C::Act::GiveUp ? 1 : 0;
        }
        Check(fixes == 6 && gaveUp == 1, "at most 6 tries in 2 minutes, one line about giving up");
        for (int i = 0; i < 6; ++i) { c.SetScale(125); fixes += c.Tick() == C::Act::ReferenceScale ? 1 : 0; }
        Check(fixes > 6, "tries again after 2 minutes");
    }
    {
        Child c;
        c.SetScale(125);
        c.seen.shown = 0.8f; // looks right, but the next 3D rebuild would make it big
        c.Tick();
        Check(c.Tick() == C::Act::ReferenceScale, "a wrong reference scale is put back even while the child still looks right");
        Child d;
        d.seen.expected = 0.0f;
        Check(d.Tick() == C::Act::None, "no known child size: nothing is done");
    }
    std::cout << (failures ? "FAILED" : "PASS") << '\n';
    return failures ? 1 : 0;
}
