// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
// Included by host_tests.cpp after rule_examples_tests.inc: the r4/r5/r7/r9
// recipe examples (and r6 below), run unchanged against RuleExampleHost. Each code ID holds
// the bytes the checked builds have there (read from the game images).
std::vector<std::uint8_t> hex_bytes(const char* text) {
    std::vector<std::uint8_t> out;
    for (char* end = nullptr;; text = end) {
        const auto v = std::strtoul(text, &end, 16);
        if (end == text) return out;
        out.push_back(static_cast<std::uint8_t>(v));
    }
}

void stat_factors_example(const fs::path& root) {
    // root slot -> root -> holder -> +8 data -> +0x10 definition, selectors at 0xA0 (HP) and 0xA2 (stamina).
    std::uint8_t definition[0x100]{};
    definition[0xA0] = 7; definition[0xA2] = 9;
    std::uintptr_t data[3]{0, 0, reinterpret_cast<std::uintptr_t>(definition)};
    std::uintptr_t holder[2]{0, reinterpret_cast<std::uintptr_t>(data)};
    std::uintptr_t top[1]{reinterpret_cast<std::uintptr_t>(holder)};
    std::uintptr_t slot = reinterpret_cast<std::uintptr_t>(top);
    auto attach = [&](RuleExampleHost& game) {
        game.data["StatDefinitions::ClientRoot"] = reinterpret_cast<std::uintptr_t>(&slot);
        game.offsets["StatDefinitions::HpSelector"] = 0xA0; game.offsets["StatDefinitions::StaminaSelector"] = 0xA2;
        game.bytes["SkillResource::OneOffAmount_Hook"] = hex_bytes("E8 23 1B 00 00 90 48 8B");
        game.bytes["StatEntry::EvaluatedRateCoefficient_Hook"] = hex_bytes("4D 85 C0 74 1C 48 8D 4B");
        game.bytes["StatEntry::ImmediateDelta_Hook"] = hex_bytes("48 8B 4C 24 58 4C 8D 04 19 48");
    };
    std::uint16_t stamina = 9, hp = 7, other = 3;
    auto run = [](rules::Rule& r, std::uintptr_t rules::Context::*entry, std::uint16_t* stat,
                  std::uintptr_t rules::Context::*amount, std::int64_t value) {
        rules::Context c{}; c.*entry = reinterpret_cast<std::uintptr_t>(stat);
        c.*amount = static_cast<std::uint64_t>(value); rules::apply(r, c);
        return static_cast<std::int64_t>(c.*amount);
    };
    {
        const auto dir = root / "on"; copy_example(dir, "stat_factors");
        put(dir / "stat_factors/settings.ini",
            "[StatFactors]\nEnabled=1\n[Stamina]\nUseFactor=0\nDrainFactor=0.5\n[Health]\nDamageFactor=0.5\n");
        RuleExampleHost game; attach(game);
        Fake fake; ExampleHotkeys keys; keys.attach(fake); approve_native(fake, dir, "stat_factors");
        {
            Host host(fake.api, dir, game.requirements()); CHECK(host.start()); fake.frame(); native_on(host);
            CHECK(fake.logged("stat_factors: on (3 changed factors); ctrl+f4 toggles"));
            CHECK(game.live() == 3 && game.installed[0].owner == "Stat Factors");
            auto& use = *game.installed[0].rule; auto& drain = *game.installed[1].rule; auto& damage = *game.installed[2].rule;
            CHECK(use.expect_size == 6 && use.enabled && drain.enabled && damage.enabled);
            CHECK(run(use, &rules::Context::r8, &stamina, &rules::Context::r9, -10) == 0);
            CHECK(run(use, &rules::Context::r8, &hp, &rules::Context::r9, -10) == -10);  // only stamina
            CHECK(run(drain, &rules::Context::rbx, &stamina, &rules::Context::r11, -100) == -50);
            CHECK(run(drain, &rules::Context::rbx, &stamina, &rules::Context::r11, 100) == 100);  // recovery unchanged
            CHECK(run(damage, &rules::Context::rsi, &hp, &rules::Context::rbx, -40) == -20);
            CHECK(run(damage, &rules::Context::rsi, &hp, &rules::Context::rbx, 40) == 40);
            CHECK(run(damage, &rules::Context::rsi, &other, &rules::Context::rbx, -40) == -40);
            CHECK(keys.key == VK_F4 && keys.modifiers == BSX_KEY_MOD_CTRL);
            keys.press(); fake.frame(2); native_on(host);
            CHECK(fake.logged("stat_factors: off") && !use.enabled && !damage.enabled);
            keys.press(); fake.frame(3); native_on(host);
            CHECK(use.enabled && damage.enabled);
        }
        CHECK(game.live() == 0);
    }
    {   // Definitions not built yet: the rules stay paused until the selectors can be read.
        const auto dir = root / "waiting"; copy_example(dir, "stat_factors");
        put(dir / "stat_factors/settings.ini", "[StatFactors]\nEnabled=1\n");
        RuleExampleHost game; attach(game); top[0] = 0;
        Fake fake; ExampleHotkeys keys; keys.attach(fake); approve_native(fake, dir, "stat_factors");
        Host host(fake.api, dir, game.requirements()); CHECK(host.start()); fake.frame(); native_on(host);
        CHECK(game.live() == 1 && !game.installed[0].rule->enabled);
        top[0] = reinterpret_cast<std::uintptr_t>(holder);
        keys.press(); fake.frame(2); keys.press(); fake.frame(3); native_on(host);  // off, on: reads again
        CHECK(game.installed[0].rule->enabled);
        CHECK(run(*game.installed[0].rule, &rules::Context::r8, &stamina, &rules::Context::r9, -4) == 0);
    }
    {   // Defaults: only the skill stamina cost, off until the hotkey.
        const auto dir = root / "defaults"; copy_example(dir, "stat_factors");
        RuleExampleHost game; attach(game);
        Fake fake; approve_native(fake, dir, "stat_factors");
        Host host(fake.api, dir, game.requirements()); CHECK(host.start()); fake.frame(); native_on(host);
        CHECK(fake.logged("stat_factors: off (1 changed factors)") && game.live() == 1 && !game.installed[0].rule->enabled);
    }
    {
        const auto dir = root / "moved"; copy_example(dir, "stat_factors");
        RuleExampleHost game; attach(game); game.bytes["SkillResource::OneOffAmount_Hook"][5] = 0xCC;
        Fake fake; approve_native(fake, dir, "stat_factors");
        Host host(fake.api, dir, game.requirements()); CHECK(host.start()); fake.frame(); native_on(host);
        CHECK(fake.logged("stat_factors: off: SkillResource::OneOffAmount_Hook: the game's bytes differ from `expect`"));
        CHECK(game.live() == 0);
    }
}

void durability_wear_example(const fs::path& root) {
    const auto dir = root / "wear"; copy_example(dir, "durability_wear");
    put(dir / "durability_wear/settings.ini", "[Durability]\nWearFactor=0.5\n");
    RuleExampleHost game; game.bytes["ItemDurability::ApplyDelta"] = hex_bytes("48 89 5C 24 08 48 89 6C 24 10 48 89");
    Fake fake; ExampleHotkeys keys; keys.attach(fake); approve_native(fake, dir, "durability_wear");
    auto wear = [](rules::Rule& r, std::uint64_t rdx) { rules::Context c{}; c.rdx = rdx; rules::apply(r, c); return c.rdx; };
    {
        Host host(fake.api, dir, game.requirements()); CHECK(host.start()); fake.frame(); native_on(host);
        CHECK(fake.logged("durability_wear: on: wear x0.5; ctrl+numpad1 toggles"));
        auto& r = *game.installed[0].rule;
        CHECK(game.live() == 1 && r.expect_size == 10 && game.installed[0].owner == "Durability Wear");
        CHECK(wear(r, 0x1234'0000'0000'FFF6ull) == 0x1234'0000'0000'FFFBull);  // DX -10 -> -5, the rest stays
        CHECK(wear(r, 0x0000'0000'0000'0003ull) == 3);                         // repairs unchanged
        CHECK(keys.key == VK_NUMPAD1 && keys.modifiers == BSX_KEY_MOD_CTRL);
        keys.press(); fake.frame(2); native_on(host);
        CHECK(fake.logged("durability_wear: off (1 wear changes so far)") && wear(r, 0xFFF6) == 0xFFF6);
    }
    CHECK(game.live() == 0);
    const auto bad = root / "range"; copy_example(bad, "durability_wear");
    put(bad / "durability_wear/settings.ini", "[Durability]\nWearFactor=2\n");
    Fake other; approve_native(other, bad, "durability_wear");
    Host host(other.api, bad, game.requirements()); CHECK(host.start()); other.frame(); native_on(host);
    CHECK(other.logged("durability_wear: off: WearFactor must be 0 to 1") && game.live() == 0);
}

void ammo_saving_example(const fs::path& root) {
    const auto dir = root / "ammo"; copy_example(dir, "ammo_saving");
    RuleExampleHost game;
    game.bytes["AmmoSave::ChanceLookup"] = hex_bytes("E9 BB 00 E4 09 0F 88");
    game.bytes["AmmoSave::ChanceLookupReturn"] = hex_bytes("48 8B D8 48 85 C0 0F 8E");
    const auto caller = reinterpret_cast<std::uintptr_t>(game.bytes["AmmoSave::ChanceLookupReturn"].data());
    Fake fake; ExampleHotkeys keys; keys.attach(fake); approve_native(fake, dir, "ammo_saving");
    auto lookup = [&](std::uintptr_t from, std::uint32_t selector) {
        std::uint64_t stack[2]{from, 0};
        rules::Context c{}; c.rsp = reinterpret_cast<std::uintptr_t>(stack); c.r8 = selector; c.rax = 7; c.rip = 1;
        for (auto& i : game.installed) if (!i.removed) rules::apply(*i.rule, c);
        return c.rip == 0x1234 ? c.rax : 0;  // 0: the function runs normally
    };
    {
        Host host(fake.api, dir, game.requirements()); CHECK(host.start()); fake.frame(); native_on(host);
        CHECK(fake.logged("ammo_saving: on; ctrl+numpad2 toggles"));
        CHECK(game.live() == 6 && game.installed[0].owner == "Ammo Saving" && game.installed[0].rule->returns);
        CHECK(lookup(caller, 1000013) == 1000000 && lookup(caller, 1000018) == 1000000);
        CHECK(lookup(caller, 1000016) == 0 && lookup(caller + 1, 1000013) == 0);  // other selector, other caller
        CHECK(keys.key == VK_NUMPAD2);
        keys.press(); fake.frame(2); native_on(host);
        CHECK(fake.logged("ammo_saving: off (2 matching uses so far)") && lookup(caller, 1000013) == 0);
    }
    CHECK(game.live() == 0);
    RuleExampleHost moved; moved.bytes = game.bytes; moved.bytes["AmmoSave::ChanceLookup"][0] = 0x48;
    Fake other; approve_native(other, dir, "ammo_saving");
    Host host(other.api, dir, moved.requirements()); CHECK(host.start()); other.frame(); native_on(host);
    CHECK(other.logged("ammo_saving: off: the game's bytes differ from `expect`") && moved.live() == 0);
}

void flight_freedom_example(const fs::path& root) {
    auto attach = [](RuleExampleHost& game, bool old_build) {
        game.bytes["VehicleRegion::ContainsRelatedKey"] = hex_bytes("48 89 5C 24 08 48 89 74 24 10 48 89");
        game.bytes["ConditionData_IsAboveRoad::Evaluate"] = hex_bytes("48 83 EC 28 48 8B 82 28 08 00 00 4C");
        game.bytes["FlightFreedom::AbyssSummonBranch"] = hex_bytes(old_build ? "74 75 8B 05" : "74 7D 8B 05");
        game.bytes["FlightFreedom::BlockedSummonBranch"] = hex_bytes(old_build ? "74 36 41 89" : "74 35 89 06");
    };
    {
        const auto dir = root / "on"; copy_example(dir, "flight_freedom");
        RuleExampleHost game; attach(game, false);
        Fake fake; ExampleHotkeys keys; keys.attach(fake); approve_native(fake, dir, "flight_freedom");
        {
            Host host(fake.api, dir, game.requirements()); CHECK(host.start()); fake.frame(); native_on(host);
            CHECK(fake.logged("flight_freedom: AbyssSummon on") && fake.logged("flight_freedom: BlockedSummon on"));
            CHECK(fake.logged("flight_freedom: 2 flight rules on; ctrl+numpad3 toggles them"));
            CHECK(game.live() == 2 && game.installed[0].rule->returns && game.installed[0].owner == "Flight Freedom");
            CHECK(game.patches.size() == 2 && game.patches[0].bytes == "\xEB" && game.patches[0].owner == "Flight Freedom");
            CHECK(game.bytes["FlightFreedom::AbyssSummonBranch"][0] == 0xEB && game.bytes["FlightFreedom::AbyssSummonBranch"][1] == 0x7D);
            rules::Context c{}; c.rax = 1; rules::apply(*game.installed[1].rule, c); CHECK(c.rax == 0 && c.rip == 0x1234);
            CHECK(keys.key == VK_NUMPAD3);
            keys.press(); fake.frame(2); native_on(host);
            CHECK(fake.logged("flight_freedom: flight rules off") && !game.installed[0].rule->enabled);
        }
        CHECK(game.live() == 0 && game.patches[0].removed && game.bytes["FlightFreedom::AbyssSummonBranch"][0] == 0x74);
    }
    {   // 2976's jump distances are accepted; an unknown distance is not patched.
        const auto dir = root / "old"; copy_example(dir, "flight_freedom");
        put(dir / "flight_freedom/settings.ini", "[FlightFreedom]\nNoFlyZones=0\nTownFlight=0\n");
        RuleExampleHost game; attach(game, true); game.bytes["FlightFreedom::BlockedSummonBranch"][1] = 0x10;
        Fake fake; approve_native(fake, dir, "flight_freedom");
        Host host(fake.api, dir, game.requirements()); CHECK(host.start()); fake.frame(); native_on(host);
        CHECK(fake.logged("flight_freedom: AbyssSummon on"));
        CHECK(fake.logged("flight_freedom: BlockedSummon off: the game's bytes are not the checked jump"));
        CHECK(fake.logged("flight_freedom: no flight rules on") && game.patches.size() == 1 && game.installed.empty());
    }
}

void aerial_maneuver_example(const fs::path& root) {
    const char* site = "AerialManeuver::UpdateLoopCall";
    {
        const auto dir = root / "on"; copy_example(dir, "aerial_maneuver");
        RuleExampleHost game; game.bytes[site] = hex_bytes("E8 6D CF FF FF 48 83 EB 01 75 C7");
        Fake fake; approve_native(fake, dir, "aerial_maneuver");
        {
            Host host(fake.api, dir, game.requirements()); CHECK(host.start()); fake.frame(); native_on(host);
            CHECK(fake.logged("aerial_maneuver: on") && game.patches.size() == 1);
            CHECK(game.patches[0].bytes == std::string(5, '\x90') && game.patches[0].owner == "Aerial Maneuver");
        }
        CHECK(game.patches[0].removed && game.bytes[site][0] == 0xE8);
    }
    {
        const auto dir = root / "other"; copy_example(dir, "aerial_maneuver");
        RuleExampleHost game; game.bytes[site] = hex_bytes("E8 6D CF FF FF 48 83 EB 02 75 C7");
        Fake fake; approve_native(fake, dir, "aerial_maneuver");
        Host host(fake.api, dir, game.requirements()); CHECK(host.start()); fake.frame(); native_on(host);
        CHECK(fake.logged("aerial_maneuver: off: the game's bytes are not the checked call") && game.patches.empty());
    }
    {
        const auto dir = root / "disabled"; copy_example(dir, "aerial_maneuver");
        put(dir / "aerial_maneuver/settings.ini", "[AerialManeuver]\nEnabled=0\n");
        RuleExampleHost game; game.bytes[site] = hex_bytes("E8 7A CF FF FF 48 83 EB 01 75 C7");
        Fake fake; approve_native(fake, dir, "aerial_maneuver");
        Host host(fake.api, dir, game.requirements()); CHECK(host.start()); fake.frame(); native_on(host);
        CHECK(fake.logged("aerial_maneuver: off") && game.patches.empty());
    }
}

void skill_gain_example(const fs::path& root) {
    const auto dir = root / "gain"; copy_example(dir, "skill_gain");
    RuleExampleHost game;
    game.bytes["CommonSubLevelActorComponent::ApplyExperienceDelta"] = hex_bytes("48 89 5C 24 08 66 44 89");  // 2976
    Fake fake; ExampleHotkeys keys; keys.attach(fake); approve_native(fake, dir, "skill_gain");
    auto gain = [](rules::Rule& r, std::uint64_t r8, std::int64_t delta) {
        rules::Context c{}; c.r8 = r8; c.r9 = static_cast<std::uint64_t>(delta); rules::apply(r, c);
        return static_cast<std::int64_t>(c.r9);
    };
    {
        Host host(fake.api, dir, game.requirements()); CHECK(host.start()); fake.frame(); native_on(host);
        CHECK(fake.logged("skill_gain: on: skill experience x8; ctrl+numpad6 toggles"));
        auto& r = *game.installed[0].rule;
        CHECK(game.live() == 1 && game.installed[0].owner == "Skill Gain");
        CHECK(gain(r, 21, 100) == 800 && gain(r, 0xABCD'0014ull, 5) == 40);  // R8W only
        CHECK(gain(r, 19, 100) == 100 && gain(r, 23, 100) == 100 && gain(r, 20, -5) == -5);
        CHECK(gain(r, 20, INT64_MAX / 2) == INT64_MAX);  // saturates instead of wrapping
        CHECK(keys.key == VK_NUMPAD6);
        keys.press(); fake.frame(2); native_on(host);
        CHECK(fake.logged("skill_gain: off (3 gains so far)") && gain(r, 21, 100) == 100);
    }
    CHECK(game.live() == 0);
}

void bounty_carry_example(const fs::path& root) {
    auto attach = [](RuleExampleHost& game) {
        game.bytes["CatchControl::ServerReleaseTest"] = hex_bytes("84 DB 74 22 48 8B");
        game.bytes["CatchControl::ClientReleaseTest"] = hex_bytes("84 DB 74 22 48 8B");
        game.bytes["CatchTransition::ReleaseTest"] = hex_bytes("84 DB 74 20 48 8B");
        game.bytes["CatchActorComponent::ReleaseWatchdogTest"] = hex_bytes("85 FF 75 04 85 DB 74 3E 45");
        game.bytes["ActorState::TestOtherEntriesOrFlag"] = hex_bytes("48 89 5C 24 08 44 8B 41 1C 4C");
    };
    const auto dir = root / "window"; copy_example(dir, "bounty_carry");
    put(dir / "bounty_carry/settings.ini", "[BountyCarry]\nWindowSeconds=0.5\n");
    RuleExampleHost game; attach(game);
    Fake fake; ExampleHotkeys keys; keys.attach(fake); approve_native(fake, dir, "bounty_carry");
    auto all_paused = [&] { return std::none_of(game.installed.begin(), game.installed.end(), [](auto& i) { return i.rule->enabled.load(); }); };
    {
        Host host(fake.api, dir, game.requirements()); CHECK(host.start()); fake.frame(); native_on(host);
        CHECK(fake.logged("bounty_carry: ready: ctrl+numpad8 opens a 0.5 s carry window"));
        CHECK(game.live() == 5 && all_paused() && game.installed[4].rule->returns && game.installed[0].owner == "Bounty Carry");
        CHECK(keys.key == VK_NUMPAD8);
        keys.press(); fake.frame(2); native_on(host);
        CHECK(fake.logged("bounty_carry: window open for 0.5 s") && game.installed[0].rule->enabled);
        rules::Context c{}; c.rbx = 0x101; c.rdi = 1; rules::apply(*game.installed[0].rule, c); CHECK(c.rbx == 0x100);
        rules::apply(*game.installed[3].rule, c); CHECK(c.rdi == 0 && c.rbx == 0);
        rules::Context h{}; rules::apply(*game.installed[4].rule, h); CHECK(h.rax == 1 && h.rip == 0x1234);
        std::this_thread::sleep_for(std::chrono::milliseconds(650));
        fake.frame(3); fake.frame(4); native_on(host);  // a due timer runs at a later frame
        CHECK(fake.logged("bounty_carry: window over") && all_paused());
        keys.press(); fake.frame(5); keys.press(); fake.frame(6); native_on(host);
        CHECK(fake.logged("bounty_carry: window closed") && all_paused());
    }
    CHECK(game.live() == 0);
    {   // One moved instruction: none of the group stays installed.
        const auto moved = root / "moved"; copy_example(moved, "bounty_carry");
        RuleExampleHost other; attach(other); other.bytes["CatchTransition::ReleaseTest"][3] = 0x21;
        Fake f; approve_native(f, moved, "bounty_carry");
        Host host(f.api, moved, other.requirements()); CHECK(host.start()); f.frame(); native_on(host);
        CHECK(f.logged("bounty_carry: off: CatchTransition::ReleaseTest: the game's bytes differ from `expect`"));
        CHECK(other.installed.size() == 2 && other.live() == 0);
    }
}

// r6: menu_pause and slow_motion.
void menu_pause_example(const fs::path& root) {
    const auto dir = root / "menu"; copy_example(dir, "menu_pause");
    RuleExampleHost game;
    game.bytes["UiControlManager::MenuTimeScaleResult"] = hex_bytes("48 8B 5C 24 40 48 8B 6C 24 48 48 8B 74 24 50");
    game.offsets["UiControlDescriptor::RequestedTimeScale"] = 0x24C;
    Fake fake; ExampleHotkeys keys; keys.attach(fake); approve_native(fake, dir, "menu_pause");
    std::uint8_t descriptor[0x260]{};
    auto speed = [&](float result, float requested) {
        std::memcpy(descriptor + 0x24C, &requested, 4);
        rules::Context c{}; c.rbp = reinterpret_cast<std::uintptr_t>(descriptor); c.xmm[0].f32[0] = result;
        rules::apply(*game.installed[0].rule, c);
        return c.xmm[0].f32[0];
    };
    {
        Host host(fake.api, dir, game.requirements()); CHECK(host.start()); fake.frame(); native_on(host);
        CHECK(fake.logged("menu_pause: on: menus at speed 0.3 pause the game; ctrl+numpad5 toggles"));
        CHECK(game.live() == 1 && game.installed[0].owner == "Menu Pause" && game.installed[0].rule->expect_size == 10);
        CHECK(speed(0.3f, 0.3f) == 0 && speed(0.30004f, 0.3f) == 0);
        CHECK(speed(0.5f, 0.5f) == 0.5f && speed(1, 0.3f) == 1 && speed(0.3f, 1) == 0.3f && speed(0.301f, 0.3f) == 0.301f);
        CHECK(keys.key == VK_NUMPAD5 && keys.modifiers == BSX_KEY_MOD_CTRL);
        keys.press(); fake.frame(2); native_on(host);
        CHECK(fake.logged("menu_pause: off (2 menu speeds changed so far)") && speed(0.3f, 0.3f) == 0.3f);
    }
    CHECK(game.live() == 0);
    {   // The descriptor offset comes from CDAL: 0x23C on 2976.
        const auto old = root / "old"; copy_example(old, "menu_pause");
        RuleExampleHost g2; g2.bytes = game.bytes; g2.offsets["UiControlDescriptor::RequestedTimeScale"] = 0x23C;
        Fake f; approve_native(f, old, "menu_pause");
        Host host(f.api, old, g2.requirements()); CHECK(host.start()); f.frame(); native_on(host);
        float requested = 0.3f; std::memcpy(descriptor + 0x23C, &requested, 4); requested = 1; std::memcpy(descriptor + 0x24C, &requested, 4);
        rules::Context c{}; c.rbp = reinterpret_cast<std::uintptr_t>(descriptor); c.xmm[0].f32[0] = 0.3f;
        rules::apply(*g2.installed[0].rule, c); CHECK(c.xmm[0].f32[0] == 0);
    }
}

void slow_motion_example(const fs::path& root) {
    const auto dir = root / "slow"; copy_example(dir, "slow_motion");
    RuleExampleHost game;
    game.bytes["FrameTimer::PrimaryScaleStore"] = hex_bytes("C5 FA 11 83 F8 0C 00 00 C5 F8 28 D6 B2 01 48 8B");
    Fake fake; ExampleHotkeys keys; keys.attach(fake); approve_native(fake, dir, "slow_motion");
    auto scale = [&](float value) {
        rules::Context c{}; c.xmm[0].f32[0] = value; rules::apply(*game.installed[0].rule, c); return c.xmm[0].f32[0];
    };
    {
        Host host(fake.api, dir, game.requirements()); CHECK(host.start()); fake.frame(); native_on(host);
        CHECK(fake.logged("slow_motion: ready: speed 0.4; ctrl+numpad0 switches it"));
        CHECK(game.live() == 1 && game.installed[0].owner == "Slow Motion" && !game.installed[0].rule->enabled);
        CHECK(scale(1) == 1);
        CHECK(keys.key == VK_NUMPAD0);
        keys.press(); fake.frame(2); native_on(host);
        CHECK(fake.logged("slow_motion: slow motion") && scale(1) == 0.4f && scale(0.2f) == 0.2f);
        keys.press(); fake.frame(3); native_on(host);
        CHECK(fake.logged("slow_motion: normal speed (2 slowed frames so far)") && scale(1) == 1);
    }
    CHECK(game.live() == 0);
    {   // 2976 stores at +0xCE0: the wildcard byte accepts it.
        const auto old = root / "old"; copy_example(old, "slow_motion");
        RuleExampleHost g2; g2.bytes["FrameTimer::PrimaryScaleStore"] = hex_bytes("C5 FA 11 83 E0 0C 00 00 C5 F8 28 D6 B2");
        Fake f; approve_native(f, old, "slow_motion");
        Host host(f.api, old, g2.requirements()); CHECK(host.start()); f.frame(); native_on(host);
        CHECK(g2.live() == 1);
    }
}
