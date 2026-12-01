// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
// Native-tier `cdal.rule` binding, included by modules.cpp inside its anonymous
// namespace. Parsing and limits live here; the hook body is rules::apply.

// Reads a rule value at `index` for this operand/op into 64-bit atomic bits.
// Returns an empty string on success, else the reason.
std::string rule_value(lua_State* L, int index, const rules::Operand& o, rules::Op op, std::uint64_t& bits) {
    if (rules::real_value(o, op)) {
        if (lua_type(L, index) != LUA_TNUMBER) return "value must be a number";
        const double v = lua_tonumber(L, index);
        if (!std::isfinite(v)) return "value must be finite";
        if (op == rules::Op::div && v == 0) return "cannot divide by zero";
        if (o.width == rules::Width::f32 && op != rules::Op::mul && op != rules::Op::div && std::abs(v) > (std::numeric_limits<float>::max)())
            return "value does not fit a 32-bit float";
        std::memcpy(&bits, &v, sizeof bits);
        return {};
    }
    bool negative = false;
    if (lua_type(L, index) == LUA_TLIGHTUSERDATA) {
        bits = reinterpret_cast<std::uintptr_t>(lua_touserdata(L, index));
    } else if (lua_type(L, index) == LUA_TNUMBER) {
        const double v = lua_tonumber(L, index);
        if (!std::isfinite(v) || v != std::floor(v) || std::abs(v) > exact_integer)
            return "value must be a whole number up to 2^53 (use a decimal string for larger 64-bit values)";
        negative = v < 0;
        bits = static_cast<std::uint64_t>(static_cast<std::int64_t>(v));
    } else if (lua_type(L, index) == LUA_TSTRING) {
        std::size_t n = 0; const char* t = lua_tolstring(L, index, &n);
        if (!n || n > 21) return "value text must be a decimal integer";
        negative = t[0] == '-';
        if (negative) {
            std::int64_t s = 0;
            const auto r = std::from_chars(t, t + n, s);
            if (r.ec != std::errc{} || r.ptr != t + n) return "value text must be a decimal integer";
            bits = static_cast<std::uint64_t>(s);
        } else {
            const auto r = std::from_chars(t, t + n, bits);
            if (r.ec != std::errc{} || r.ptr != t + n) return "value text must be a decimal integer";
        }
    } else return "value must be a number, decimal string or CDAL pointer";
    return rules::check_integer(o, op, bits, negative);
}

// A rule value that is text not starting with a digit or `-` names an operand
// to read each time the rule runs (`"xmm1.f32"`, `"$2"`, `"[rcx+8].u32"`, `"tick"`).
bool is_operand_text(lua_State* L, int index) {
    if (lua_type(L, index) != LUA_TSTRING) return false;
    std::size_t n = 0; const char* t = lua_tolstring(L, index, &n);
    return n && !(t[0] >= '0' && t[0] <= '9') && t[0] != '-';
}
// Fills an action's or condition's value: a constant, or a source operand.
template <class Entry>
std::string entry_value(lua_State* L, int index, const rules::Operand& target, rules::Op op, Entry& e) {
    if (is_operand_text(L, index)) {
        std::size_t n = 0; const char* t = lua_tolstring(L, index, &n);
        if (n > 64) return "value operand is too long";
        if (auto why = rules::parse_operand(std::string_view(t, n), true, e.source); !why.empty()) return "value " + why;
        if (e.source.is_string) return "text (`.str`) cannot be a value; use contains or excludes";
        if (rules::bit_op(op) && e.source.is_float()) return "and, or and xor need an integer value";
        e.from_operand = true;
        return {};
    }
    std::uint64_t bits = 0;
    auto why = rule_value(L, index, target, op, bits);
    if (why.empty()) e.value.store(bits);
    return why;
}

// Reads `spec[key][i]` triple/pair entries. Leaves the stack as it found it.
std::string rule_entry_text(lua_State* L, int table, int n, std::string& out) {
    lua_rawgeti(L, table, n);
    if (lua_type(L, -1) != LUA_TSTRING) { lua_pop(L, 1); return "must be text"; }
    std::size_t size = 0; const char* t = lua_tolstring(L, -1, &size);
    if (size > 64) { lua_pop(L, 1); return "is too long"; }
    out.assign(t, size); lua_pop(L, 1);
    return {};
}

Script::RuleSlot* rule_slot(lua_State* L, std::string& why) {
    auto& s = script(L);
    if (const auto p = native_permission(s)) { why = p; return nullptr; }
    const auto i = static_cast<std::size_t>(lua_tointeger(L, lua_upvalueindex(1)));
    if (i >= s.rules.size()) { why = "rule is gone"; return nullptr; }
    return &s.rules[i];
}
// Method calls accept `r:set(1, v)` and `r.set(1, v)`.
int rule_arg(lua_State* L, int n) { return lua_type(L, 1) == LUA_TTABLE ? n + 1 : n; }

int rule_set(lua_State* L) {
    std::string why;
    auto* slot = rule_slot(L, why);
    if (!slot) return failure(L, why.c_str());
    auto& r = *slot->rule;
    const int at = rule_arg(L, 1);
    const auto i = lua_type(L, at) == LUA_TNUMBER ? static_cast<lua_Integer>(lua_tointeger(L, at)) : 0;
    if (i < 1 || static_cast<std::size_t>(i) > r.action_count) return failure(L, "operation number out of range");
    auto& a = r.actions[static_cast<std::size_t>(i - 1)];
    if (a.check >= 0) return failure(L, "this entry is a check step; its value is fixed when the rule is created");
    if (a.from_operand) return failure(L, "this operation copies from an operand; only constant values can be changed");
    if (a.op == rules::Op::remove) return failure(L, "remove takes no value");
    std::uint64_t bits = 0;
    why = rule_value(L, at + 1, a.operand, a.op == rules::Op::cas ? rules::Op::set : a.op, bits);
    if (!why.empty()) return failure(L, why.c_str());
    a.value.store(bits, std::memory_order_release);
    lua_pushboolean(L, true); return 1;
}
int rule_when(lua_State* L) {
    std::string why;
    auto* slot = rule_slot(L, why);
    if (!slot) return failure(L, why.c_str());
    auto& r = *slot->rule;
    const int at = rule_arg(L, 1);
    const auto i = lua_type(L, at) == LUA_TNUMBER ? static_cast<lua_Integer>(lua_tointeger(L, at)) : 0;
    if (i < 1 || static_cast<std::size_t>(i) > r.condition_count) return failure(L, "condition number out of range");
    auto& k = r.conditions[static_cast<std::size_t>(i - 1)];
    if (k.from_operand) return failure(L, "this condition compares with an operand; only constant values can be changed");
    if (rules::text_cmp(k.cmp) || rules::presence_cmp(k.cmp)) return failure(L, "text, absent and present conditions are fixed when the rule is created");
    std::uint64_t bits = 0;
    why = rule_value(L, at + 1, k.operand, rules::Op::set, bits);
    if (!why.empty()) return failure(L, why.c_str());
    k.value.store(bits, std::memory_order_release);
    lua_pushboolean(L, true); return 1;
}
int rule_enable(lua_State* L) {
    std::string why;
    auto* slot = rule_slot(L, why);
    if (!slot) return failure(L, why.c_str());
    const int at = rule_arg(L, 1);
    if (lua_type(L, at) != LUA_TBOOLEAN) return failure(L, "enable takes true or false");
    slot->rule->enabled.store(lua_toboolean(L, at) != 0, std::memory_order_release);
    lua_pushboolean(L, true); return 1;
}
int rule_hits(lua_State* L) {
    std::string why;
    auto* slot = rule_slot(L, why);
    if (!slot) return failure(L, why.c_str());
    lua_pushnumber(L, static_cast<lua_Number>(slot->rule->hits.load(std::memory_order_relaxed)));
    return 1;
}
int rule_active(lua_State* L) {
    std::string why;
    auto* slot = rule_slot(L, why);
    lua_pushboolean(L, slot && slot->hook && slot->rule->enabled.load(std::memory_order_relaxed));
    return 1;
}
int rule_remove(lua_State* L) {
    std::string why;
    auto* slot = rule_slot(L, why);
    if (!slot) return failure(L, why.c_str());
    slot->hook.reset();
    lua_pushboolean(L, true); return 1;
}

// {"#0[rcx].0", "absent"} or "present": a two-entry check with no value, and
// the two-entry operation {"#0[rcx].0", "remove"}.
bool presence_entry(lua_State* L, int entry) {
    if (lua_objlen(L, entry) != 2) return false;
    lua_rawgeti(L, entry, 2);
    std::size_t n = 0; const char* t = lua_type(L, -1) == LUA_TSTRING ? lua_tolstring(L, -1, &n) : nullptr;
    const bool yes = t && (std::string_view(t, n) == "absent" || std::string_view(t, n) == "present" || std::string_view(t, n) == "remove");
    lua_pop(L, 1);
    return yes;
}
// The comparison and value of one check ({operand, comparison, value}) at
// stack index `entry`, into k. Leaves the stack as it found it.
std::string parse_check(lua_State* L, int entry, const std::string& label, const std::string& operand,
                        const std::string& cmp, rules::Condition& k, bool no_result) {
    std::string why;
    if (!(why = rules::parse_operand(operand, true, k.operand)).empty()) return label + why;
    if (!(why = rules::parse_cmp(cmp, k.cmp)).empty()) return label + why;
    if (no_result && k.operand.place == rules::Place::gpr && k.operand.reg == 0)
        return label + "with `before` or `context`, conditions are checked at entry, before there is a result in rax";
    k.real = k.operand.is_float();
    if (rules::presence_cmp(k.cmp)) {
        if (k.operand.place != rules::Place::table) return label + "absent and present test a keyed table row, such as {\"#0[rcx].0\", \"absent\"}";
        if (lua_objlen(L, entry) != 2) return label + "absent and present take no value: {\"#0[rcx].0\", \"absent\"}";
        return {};
    }
    lua_rawgeti(L, entry, 3);
    if (rules::text_cmp(k.cmp) || k.operand.is_string) {
        // {"[[rcx+0x68]+0x18].str", "contains", "_reload_"}: literal text, 1 to 32 bytes.
        std::size_t size = 0;
        const char* t = lua_type(L, -1) == LUA_TSTRING ? lua_tolstring(L, -1, &size) : nullptr;
        if (!rules::text_cmp(k.cmp)) { lua_pop(L, 1); return label + "text (`.str`) can only be checked with contains or excludes"; }
        if (!k.operand.is_string) { lua_pop(L, 1); return label + "contains and excludes need a text operand such as [rcx+0x10].str"; }
        if (!t || !size || size > rules::max_text || std::memchr(t, 0, size)) { lua_pop(L, 1); return label + "text to find must be 1 to 32 bytes"; }
        std::memcpy(k.text.data(), t, size); k.text_size = size;
        lua_pop(L, 1);
        return {};
    }
    why = entry_value(L, lua_gettop(L), k.operand, rules::Op::set, k);
    lua_pop(L, 1);
    return why.empty() ? why : label + why;
}

// One list of operations ({operand, operation, value}) into r.actions from
// r.action_count on. `phase` is "set", "before" or "each"; the label numbers
// each entry as rule:set counts it (all operations of the rule: `before`,
// then `each`, then `set`).
std::string parse_operations(lua_State* L, int list, rules::Rule& r, std::string_view phase) {
    std::string why;
    const auto n = lua_objlen(L, list);
    const auto first = r.action_count;
    if (n < 1 || first + n > rules::max_actions)
        return "`" + std::string(phase) + "` needs 1 to " + std::to_string(rules::max_actions - first) +
               " operations (at most " + std::to_string(rules::max_actions) + " in `before`, `each` and `set` together)";
    for (std::size_t i = 1; i <= n; ++i) {
        lua_rawgeti(L, list, static_cast<int>(i));
        const int entry = lua_gettop(L);
        const auto label = std::string(phase == "set" ? "" : std::string(phase) + " ") + "operation " + std::to_string(i) + ": ";
        std::string operand, op;
        if (!lua_istable(L, entry) || (lua_objlen(L, entry) != 3 && lua_objlen(L, entry) != 4 && !presence_entry(L, entry))) { lua_pop(L, 1); return label + "must be {operand, operation, value}"; }
        if (!(why = rule_entry_text(L, entry, 1, operand)).empty()) { lua_pop(L, 1); return label + "operand " + why; }
        if (!(why = rule_entry_text(L, entry, 2, op)).empty()) { lua_pop(L, 1); return label + "operation " + why; }
        if ((lua_objlen(L, entry) == 4) != (op == "cas")) {
            lua_pop(L, 1);
            return label + (op == "cas" ? "cas must be {operand, \"cas\", new value, expected value}" : "must be {operand, operation, value}");
        }
        auto& a = r.actions[first + i - 1];
        rules::Cmp check_cmp{};
        if (!rules::parse_op(op, a.op).empty() && rules::parse_cmp(op, check_cmp).empty()) {
            // A check step: {operand, comparison, value}; the rest runs only while it holds.
            if (r.condition_count + r.check_count >= rules::max_conditions) {
                lua_pop(L, 1); return label + "at most " + std::to_string(rules::max_conditions) + " conditions (`when` and check steps together)";
            }
            const auto slot = rules::max_conditions - 1 - r.check_count;
            why = parse_check(L, entry, label, operand, op, r.conditions[slot], phase == "before");
            lua_pop(L, 1);
            if (!why.empty()) return why;
            a.check = static_cast<std::int8_t>(slot);
            ++r.check_count;
            r.action_count = first + i;
            continue;
        }
        if (op == "remove") {  // {"#0[rcx].0", "remove"}: frees that key's row
            if (lua_objlen(L, entry) != 2) { lua_pop(L, 1); return label + "remove takes no value: {\"#0[rcx].0\", \"remove\"}"; }
            if (!(why = rules::parse_operand(operand, false, a.operand)).empty()) { lua_pop(L, 1); return label + why; }
            lua_pop(L, 1);
            if (a.operand.place != rules::Place::table) return label + "remove works on a keyed table row, such as {\"#0[rcx].0\", \"remove\"}";
            if (a.operand.is_float()) return label + "remove takes the row's field without a float type, such as {\"#0[rcx].0\", \"remove\"}";
            a.op = rules::Op::remove;
            r.action_count = first + i;
            continue;
        }
        if (lua_objlen(L, entry) == 2) { lua_pop(L, 1); return label + "must be {operand, operation, value}"; }
        if (op == "copy16") {  // {"[rax+0x10]", "copy16", "buf[0x20]"}: 16 bytes, one 16-byte store
            const auto typed = [](std::string t) { if (!t.empty() && t.back() == ']') t += ".u64"; return t; };
            const auto place_ok = [](const rules::Operand& o) {
                return (o.place == rules::Place::mem && !o.is_string) || o.place == rules::Place::buffer;
            };
            const char* shape = "copy16 copies between memory or buffer places, such as {\"[rax+0x10]\", \"copy16\", \"buf[0x20]\"}";
            // A memory or buffer place written with a type is refused; other operands get the shape error below.
            const auto untyped = [](const std::string& t) {
                const bool place = !t.empty() && (t.front() == '[' || t.rfind("buf[", 0) == 0);
                return !place || t.back() == ']';
            };
            const char* no_type = "copy16 places take no type: write {\"[rax+0x10]\", \"copy16\", \"buf[0x20]\"}";
            if (!untyped(operand)) { lua_pop(L, 1); return label + no_type; }
            if (!(why = rules::parse_operand(typed(operand), false, a.operand)).empty()) { lua_pop(L, 1); return label + why; }
            std::string source;
            if (!(why = rule_entry_text(L, entry, 3, source)).empty()) { lua_pop(L, 1); return label + shape; }
            lua_pop(L, 1);
            if (!untyped(source)) return label + no_type;
            if (!(why = rules::parse_operand(typed(source), true, a.source)).empty()) return label + "copy16 source: " + why;
            if (!place_ok(a.operand) || !place_ok(a.source)) return label + shape;
            a.op = rules::Op::copy16; a.from_operand = true;
            r.action_count = first + i;
            continue;
        }
        if (!(why = rules::parse_operand(operand, false, a.operand)).empty()) { lua_pop(L, 1); return label + why; }
        if (!(why = rules::parse_op(op, a.op)).empty()) { lua_pop(L, 1); return label + why; }
        if (a.op == rules::Op::sqrt && !a.operand.is_float()) { lua_pop(L, 1); return label + "sqrt works on float operands only, such as %0.f64"; }
        if (rules::bit_op(a.op) && a.operand.is_float()) { lua_pop(L, 1); return label + "and, or and xor work on integer operands only"; }
        if (a.op == rules::Op::cas && (a.operand.place != rules::Place::mem ||
                                       (a.operand.width != rules::Width::b32 && a.operand.width != rules::Width::b64))) {
            lua_pop(L, 1); return label + "cas works on 4- or 8-byte whole-number memory, such as [rcx+8].u32";
        }
        const bool reg = a.operand.place == rules::Place::gpr || a.operand.place == rules::Place::xmm;
        if (phase == "before" && reg && !rules::argument_register(a.operand)) {
            lua_pop(L, 1);
            return label + "a `before` operation can change only the arguments (rcx, rdx, r8, r9, xmm0 to xmm3), memory, cells and temporaries";
        }
        if (phase != "before" && r.after && reg && a.operand.reg != 0) {
            lua_pop(L, 1);
            return label + "an `after` rule can change only the result (rax, eax, ax, al or xmm0), memory, cells and temporaries";
        }
        a.real = rules::real_value(a.operand, a.op);
        lua_rawgeti(L, entry, 3);
        why = entry_value(L, lua_gettop(L), a.operand, a.op == rules::Op::cas ? rules::Op::set : a.op, a);
        lua_pop(L, 1);
        if (why.empty() && a.op == rules::Op::cas) {
            lua_rawgeti(L, entry, 4);
            why = entry_value(L, lua_gettop(L), a.operand, rules::Op::set, a.expected);
            if (!why.empty()) why = "expected " + why;
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
        if (!why.empty()) return label + why;
        r.action_count = first + i;
    }
    return {};
}

// `each = { list = "[rcx+0x48].u64", count = "[rcx+0x50].u32" (or end = "..."),
// stride = 0x18, max = 64, set = { ... } }` at stack index `each`.
inline void rawget_field(lua_State* L, int idx, const char* key) {
    const int abs = (idx < 0 && idx > LUA_REGISTRYINDEX) ? (lua_gettop(L) + 1 + idx) : idx;
    lua_pushstring(L, key);
    lua_rawget(L, abs);
}

std::string parse_each(lua_State* L, int each, rules::Rule& r) {
    const char* shape = "`each` must be a table such as { list = \"[rcx+0x48].u64\", count = \"[rcx+0x50].u32\", stride = 0x18, max = 64, set = { ... } }";
    if (!lua_istable(L, each)) return shape;
    lua_pushnil(L);
    while (lua_next(L, each)) {
        lua_pop(L, 1);
        const std::string_view name = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "";
        if (name != "list" && name != "count" && name != "end" && name != "stride" && name != "max" && name != "set" && name != "entry") {
            lua_pop(L, 1); return "each: keys are list, count or end, stride, max, entry and set";
        }
    }

    std::string why;
    const auto operand = [&](const char* key, rules::Operand& out, bool& present) -> std::string {
        rawget_field(L, each, key);
        present = !lua_isnil(L, -1);
        if (!present) { lua_pop(L, 1); return {}; }
        if (lua_type(L, -1) != LUA_TSTRING) { lua_pop(L, 1); return std::string("each: `") + key + "` must be an operand such as \"[rcx+0x48].u64\""; }
        const std::string text = lua_tostring(L, -1);
        lua_pop(L, 1);
        if (auto e = rules::parse_operand(text, true, out); !e.empty()) return std::string("each ") + key + ": " + e;
        if (out.is_float() || out.is_string || out.place == rules::Place::xmm)
            return std::string("each ") + key + ": must be a whole-number operand such as a register, [reg+off].u64 or a cell";
        return {};
    };
    bool has_list = false, has_count = false, has_end = false;
    if (!(why = operand("list", r.each_list, has_list)).empty()) return why;
    if (!has_list) return "each: `list` (the address of the first element) is required";
    rules::Operand end_operand;
    if (!(why = operand("count", r.each_size, has_count)).empty()) return why;
    if (!(why = operand("end", end_operand, has_end)).empty()) return why;
    if (has_count == has_end) return "each: give either `count` (the number of elements) or `end` (the address after the last one)";
    if (has_end) { r.each_size = end_operand; r.each_by_end = true; }
    const auto whole = [&](const char* key, std::uint32_t low, std::size_t high, std::uint32_t& out) -> std::string {
        rawget_field(L, each, key);
        const double v = lua_type(L, -1) == LUA_TNUMBER ? lua_tonumber(L, -1) : -1;
        lua_pop(L, 1);
        if (!std::isfinite(v) || v != std::floor(v) || v < low || v > static_cast<double>(high))
            return std::string("each: `") + key + "` must be a whole number from " + std::to_string(low) + " to " + std::to_string(high);
        out = static_cast<std::uint32_t>(v);
        return {};
    };
    if (!(why = whole("stride", 1, rules::max_stride, r.each_stride)).empty()) return why;
    if (!(why = whole("max", 1, rules::max_each, r.each_max)).empty()) return why;
    // `entry = true` (after rules): walk when the function is entered, after `before`.
    rawget_field(L, each, "entry");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TBOOLEAN) { lua_pop(L, 1); return "each: `entry` must be true or false"; }
        r.each_at_entry = lua_toboolean(L, -1) != 0;
        if (r.each_at_entry && !r.after) { lua_pop(L, 1); return "each: `entry = true` needs `after = true`: the walk runs when the function is entered"; }
    }
    lua_pop(L, 1);
    rawget_field(L, each, "set");
    if (!lua_istable(L, -1)) { lua_pop(L, 1); return "each: `set` must be a list of operations, such as { {\"[@+0x10].u32\", \"set\", 1} }"; }
    why = parse_operations(L, lua_gettop(L), r, "each");
    lua_pop(L, 1);
    if (!why.empty()) return why;
    r.each_count = r.action_count - r.before_count;
    return {};
}

std::string parse_rule(lua_State* L, int spec, rules::Rule& r) {
    std::string why;
    // Only the documented keys; a typo such as `sets` must not silently do nothing.
    lua_pushnil(L);
    while (lua_next(L, spec)) {
        lua_pop(L, 1);
        if (lua_type(L, -1) != LUA_TSTRING) { lua_pop(L, 1); return "rule spec keys must be expect, enabled, after, context, buffer, unwind, before, when, each, set, ret, jump or stop_on_failure"; }
        const std::string_view key = lua_tostring(L, -1);
        if (key != "expect" && key != "enabled" && key != "after" && key != "before" && key != "when" && key != "set" &&
            key != "ret" && key != "jump" && key != "stop_on_failure" && key != "each" && key != "context" && key != "buffer" && key != "unwind") {
            std::string bad(key); lua_pop(L, 1);
            return "unknown rule spec key `" + bad + "` (use expect, enabled, after, context, buffer, unwind, before, when, each, set, ret, jump or stop_on_failure)";
        }
    }
    rawget_field(L, spec, "expect");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TSTRING) { lua_pop(L, 1); return "`expect` must be a string such as \"C5 FA 11 83 ?? 01 00 00\""; }
        why = rules::parse_expect(lua_tostring(L, -1), r);
        if (!why.empty()) { lua_pop(L, 1); return why; }
    }
    lua_pop(L, 1);
    // `enabled = false` installs the hook paused, so nothing changes until rule:enable(true).
    rawget_field(L, spec, "enabled");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TBOOLEAN) { lua_pop(L, 1); return "`enabled` must be true or false"; }
        r.enabled.store(lua_toboolean(L, -1) != 0);
    }
    lua_pop(L, 1);
    // `after = true` runs the rule when the function returns: rcx/rdx/r8/r9, xmm1-3
    // and rsp are the entry values, rax and xmm0 the result (see rules::AfterFrame).
    rawget_field(L, spec, "after");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TBOOLEAN) { lua_pop(L, 1); return "`after` must be true or false"; }
        r.after = lua_toboolean(L, -1) != 0;
    }
    lua_pop(L, 1);
    // `stop_on_failure = true`: when a change cannot be made (an unreadable or
    // unwritable address, a division by zero), the later changes are skipped.
    rawget_field(L, spec, "stop_on_failure");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TBOOLEAN) { lua_pop(L, 1); return "`stop_on_failure` must be true or false"; }
        r.stop_on_failure = lua_toboolean(L, -1) != 0;
    }
    lua_pop(L, 1);
    // `before` (with `after = true`): operations run when the function is entered.
    // They may change its arguments; the `set` operations then run at return for
    // the same call, sharing its temporaries, so a value saved in %0 can be restored.
    // `context = true` (with `after = true`): rules inside each call reach its
    // temporaries as %%N and count it in `depth`; `when` is checked at entry.
    rawget_field(L, spec, "context");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TBOOLEAN) { lua_pop(L, 1); return "`context` must be true or false"; }
        r.context = lua_toboolean(L, -1) != 0;
        if (r.context && !r.after) { lua_pop(L, 1); return "`context` needs `after = true`: it lasts from the function's entry to its return"; }
    }
    lua_pop(L, 1);
    // `buffer = true` (with `context = true`): each call gets its own zeroed
    // 2,048-byte buffer, buf[...], for copying a list or saving records.
    rawget_field(L, spec, "buffer");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TBOOLEAN) { lua_pop(L, 1); return "`buffer` must be true or false"; }
        r.buffer = lua_toboolean(L, -1) != 0;
        if (r.buffer && !r.context) { lua_pop(L, 1); return "`buffer` needs `context = true` (and `after = true`): the buffer lives for one call"; }
    }
    lua_pop(L, 1);
    // `unwind = true` (with an entry phase): the return phase also runs when an
    // exception leaves the call, without a result, so saved values are restored.
    rawget_field(L, spec, "unwind");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TBOOLEAN) { lua_pop(L, 1); return "`unwind` must be true or false"; }
        r.unwind = lua_toboolean(L, -1) != 0;
    }
    lua_pop(L, 1);
    // An entry walk also moves the `when` checks to entry; peek at it before `when`.
    bool entry_walk = false;
    rawget_field(L, spec, "each");
    if (lua_istable(L, -1)) { rawget_field(L, -1, "entry"); entry_walk = lua_toboolean(L, -1) != 0; lua_pop(L, 1); }
    lua_pop(L, 1);
    rawget_field(L, spec, "before");
    const bool before_listed = !lua_isnil(L, -1);
    const bool has_before = before_listed || r.context || entry_walk;  // conditions are checked at entry
    if (before_listed) {
        if (!r.after) { lua_pop(L, 1); return "`before` needs `after = true`: it runs at entry, `set` at return"; }
        if (!lua_istable(L, -1)) { lua_pop(L, 1); return "`before` must be a list such as { {\"%0.u32\", \"set\", \"[rcx+0x40].u32\"} }"; }
        why = parse_operations(L, lua_gettop(L), r, "before");
        lua_pop(L, 1);
        if (!why.empty()) return why;
        r.before_count = r.action_count;
    } else lua_pop(L, 1);
    rawget_field(L, spec, "when");
    if (!lua_isnil(L, -1)) {
        if (!lua_istable(L, -1)) { lua_pop(L, 1); return "`when` must be a list such as { {\"edx\", \"==\", 3} }"; }
        const int list = lua_gettop(L);
        const auto n = lua_objlen(L, list);
        if (n + r.check_count > rules::max_conditions) { lua_pop(L, 1); return "at most " + std::to_string(rules::max_conditions) + " conditions (`when` and check steps together)"; }
        for (std::size_t i = 1; i <= n; ++i) {
            lua_rawgeti(L, list, static_cast<int>(i));
            const int entry = lua_gettop(L);
            const auto label = "condition " + std::to_string(i) + ": ";
            std::string operand, cmp;
            if (!lua_istable(L, entry) || (lua_objlen(L, entry) != 3 && !presence_entry(L, entry))) { lua_pop(L, 2); return label + "must be {operand, comparison, value}"; }
            if (!(why = rule_entry_text(L, entry, 1, operand)).empty()) { lua_pop(L, 2); return label + "operand " + why; }
            if (!(why = rule_entry_text(L, entry, 2, cmp)).empty()) { lua_pop(L, 2); return label + "comparison " + why; }
            why = parse_check(L, entry, label, operand, cmp, r.conditions[i - 1], has_before);
            lua_pop(L, 1);
            if (!why.empty()) { lua_pop(L, 1); return why; }
            r.condition_count = i;
        }
    }
    lua_pop(L, 1);
    // `each = { list = ..., count = ... or end = ..., stride = ..., max = ..., set = {...} }`:
    // the `set` list inside runs once per list element, with `@` its address.
    rawget_field(L, spec, "each");
    const bool has_each = !lua_isnil(L, -1);
    if (has_each) {
        why = parse_each(L, lua_gettop(L), r);
        lua_pop(L, 1);
        if (!why.empty()) return why;
    } else lua_pop(L, 1);
    rawget_field(L, spec, "set");
    const bool has_set = !lua_isnil(L, -1);
    if (has_set) {
        if (!lua_istable(L, -1)) { lua_pop(L, 1); return "`set` must be a list such as { {\"xmm0.f32\", \"mul\", 0.5} }"; }
        why = parse_operations(L, lua_gettop(L), r, "set");
        if (!why.empty()) { lua_pop(L, 1); return why; }
    }
    lua_pop(L, 1);
    // `jump = offset`: after the operations, continue at the hook address plus offset
    // (skipping or repeating instructions). The offset must land on an instruction boundary.
    rawget_field(L, spec, "jump");
    if (!lua_isnil(L, -1)) {
        if (lua_type(L, -1) != LUA_TNUMBER) { lua_pop(L, 1); return "`jump` must be a whole number of bytes, such as 7"; }
        const double v = lua_tonumber(L, -1);
        lua_pop(L, 1);
        if (!std::isfinite(v) || v != std::floor(v) || v == 0 || std::abs(v) > 0x7FFFFFFF)
            return "`jump` must be a nonzero whole number of bytes up to 0x7FFFFFFF";
        if (r.after) return "`jump` cannot be combined with `after`";
        // CDAL's hook replaces at least the first five bytes with its jump; a
        // target inside them would run the hook's bytes, not the game's.
        if (v > 0 && v < 5) return "`jump` must skip at least 5 bytes: the hook replaces the instructions in the first 5 bytes, so skip whole instructions past them and redo any you still need in `set`";
        r.jumps = true; r.jump_offset = static_cast<std::int64_t>(v);
    } else lua_pop(L, 1);
    rawget_field(L, spec, "ret");
    bool has_ret = false;
    if (!lua_isnil(L, -1)) {
        const int entry = lua_gettop(L);
        if (has_set || has_each) { lua_pop(L, 1); return "`ret` cannot be combined with `set` or `each`"; }
        if (r.jumps) { lua_pop(L, 1); return "`ret` cannot be combined with `jump`"; }
        if (r.after) { lua_pop(L, 1); return "`ret` cannot be combined with `after`; change rax in `set` instead"; }
        if (!lua_istable(L, entry) || lua_objlen(L, entry) != 2) { lua_pop(L, 1); return "`ret` must be {register, value}, for example {\"eax\", 1}"; }
        std::string operand;
        if (!(why = rule_entry_text(L, entry, 1, operand)).empty()) { lua_pop(L, 1); return "ret register " + why; }
        auto& a = r.actions[0];
        if (!(why = rules::parse_operand(operand, false, a.operand)).empty()) { lua_pop(L, 1); return "ret: " + why; }
        a.op = rules::Op::set; a.real = a.operand.is_float();
        lua_rawgeti(L, entry, 2);
        why = entry_value(L, lua_gettop(L), a.operand, a.op, a);
        lua_pop(L, 2);
        if (!why.empty()) return "ret: " + why;
        r.action_count = 1; r.returns = true; has_ret = true;  // the `@` check below still applies
    } else lua_pop(L, 1);
    if (!has_ret && !has_set && !has_each && !r.jumps && !has_before) return "a rule needs `set` or `each` operations, a `ret` or a `jump`";
    {   // `@` exists only while `each` walks its list.
        const auto element = [](const rules::Operand& o) {
            const bool reg = o.place == rules::Place::gpr || o.place == rules::Place::mem || o.place == rules::Place::address;
            return (reg && o.reg == rules::element_reg) ||
                   (o.place == rules::Place::table && o.key_place == rules::Place::gpr && o.key_reg == rules::element_reg);
        };
        const char* outside = "@ (the current list element) can be used only inside `each`";
        for (std::size_t i = 0; i < r.condition_count; ++i)
            if (element(r.conditions[i].operand) || (r.conditions[i].from_operand && element(r.conditions[i].source)))
                return "condition " + std::to_string(i + 1) + ": " + outside;
        if (has_each && (element(r.each_list) || element(r.each_size))) return std::string("each: ") + outside;
        for (std::size_t i = 0; i < r.action_count; ++i) {
            if (i >= r.before_count && i < r.before_count + r.each_count) continue;
            const auto& a = r.actions[i];
            bool uses = element(a.operand) || (a.from_operand && element(a.source)) ||
                        (a.op == rules::Op::cas && a.expected.from_operand && element(a.expected.source));
            if (a.check >= 0) {
                const auto& k = r.conditions[static_cast<std::size_t>(a.check)];
                uses = element(k.operand) || (k.from_operand && element(k.source));
            }
            if (uses) return "operation " + std::to_string(i + 1) + ": " + outside;
        }
    }
    if (r.after) {
        // Every register an `after` rule reads must be one the thunk captured
        // for that phase; anything else would silently read zero.
        const auto check = [&](const rules::Operand& o, bool entry, const std::string& label) -> std::string {
            const auto why = rules::after_operand_check(o, entry);
            return why.empty() ? why : label + why;
        };
        for (std::size_t i = 0; i < r.condition_count; ++i) {
            const auto& k = r.conditions[i];
            const auto label = "condition " + std::to_string(i + 1) + ": ";
            if (!(why = check(k.operand, has_before, label)).empty()) return why;
            if (k.from_operand && !(why = check(k.source, has_before, label)).empty()) return why;
        }
        if (has_each) {
            if (!(why = check(r.each_list, r.each_at_entry, "each list: ")).empty()) return why;
            if (!(why = check(r.each_size, r.each_at_entry, "each count: ")).empty()) return why;
        }
        for (std::size_t i = 0; i < r.action_count; ++i) {
            const auto& a = r.actions[i];
            const bool in_before = i < r.before_count;
            const bool in_each = !in_before && i < r.before_count + r.each_count;
            const bool entry = in_before || (in_each && r.each_at_entry);
            const auto label = std::string(in_before ? "before " : in_each ? "each " : "") + "operation " +
                               std::to_string(in_before ? i + 1 : in_each ? i - r.before_count + 1 : i - r.before_count - r.each_count + 1) + ": ";
            if (a.check >= 0) {
                const auto& k = r.conditions[static_cast<std::size_t>(a.check)];
                if (!(why = check(k.operand, entry, label)).empty()) return why;
                if (k.from_operand && !(why = check(k.source, entry, label)).empty()) return why;
                continue;
            }
            // copy16 reads and writes 16 bytes, so a direct stack place must fit 16.
            const std::size_t span = a.op == rules::Op::copy16 ? 16 : 0;
            if (!(why = rules::after_operand_check(a.operand, entry, span)).empty()) return label + why;
            if (a.from_operand && !(why = rules::after_operand_check(a.source, entry, span)).empty()) return label + why;
            if (a.op == rules::Op::cas && a.expected.from_operand && !(why = check(a.expected.source, entry, label)).empty()) return why;
        }
    }
    if (r.unwind) {
        if (!r.after || !r.entry_phase())
            return "`unwind` needs `after = true` with `before`, `context` or an entry walk: it restores what the call saved at entry";
        // The return phase can run during an exception, when there is no result.
        const auto result = [](const rules::Operand& o) {
            return (o.place == rules::Place::xmm && o.reg == 0) || !rules::after_operand_check(o, true).empty();
        };
        const auto first_return = r.before_count + (r.each_at_entry ? r.each_count : 0);
        const char* none = "with `unwind`, the return phase can run during an exception, without a result: it cannot use rax or xmm0";
        for (std::size_t i = first_return; i < r.action_count; ++i) {
            const auto& a = r.actions[i];
            const auto label = "operation " + std::to_string(i + 1) + ": ";
            if (a.check >= 0) {
                const auto& k = r.conditions[static_cast<std::size_t>(a.check)];
                if (result(k.operand) || (k.from_operand && result(k.source))) return label + none;
                continue;
            }
            if (result(a.operand) || (a.from_operand && result(a.source)) ||
                (a.op == rules::Op::cas && a.expected.from_operand && result(a.expected.source))) return label + none;
        }
        if (!r.each_at_entry && r.each_count && (result(r.each_list) || result(r.each_size))) return std::string("each: ") + none;
    }
    if (r.after && r.entry_phase()) {
        // A return-phase write to a claimed row is safe when `before` already
        // wrote the same row under the entry lock: `when` found it absent and a
        // failed `before` change cancels the return phase. The key must be an
        // argument register, which the return phase sees with its entry value.
        const auto claimed_at_entry = [](const rules::Rule& rule, const rules::Operand& o) {
            rules::Operand key; key.place = rules::Place::gpr; key.reg = o.key_reg;
            if (o.key_place != rules::Place::gpr || !rules::argument_register(key)) return false;
            for (std::size_t j = 0; j < rule.before_count; ++j) {
                const auto& b = rule.actions[j];
                if (b.check < 0 && b.op != rules::Op::remove && b.operand.place == rules::Place::table && b.operand.reg == o.reg &&
                    b.operand.key_place == rules::Place::gpr && b.operand.key_reg == o.key_reg) return true;
            }
            return false;
        };
        // `when` runs at entry and `set` at return, each holding a table's lock
        // only for its own phase: a claim checked in `when` and written in `set`
        // could be taken by two calls at once.
        unsigned claimed = 0;
        for (std::size_t i = 0; i < r.condition_count; ++i)
            if (rules::presence_cmp(r.conditions[i].cmp)) claimed |= 1u << r.conditions[i].operand.reg;
        const auto first_return = r.before_count + (r.each_at_entry ? r.each_count : 0);
        for (std::size_t i = first_return; claimed && i < r.action_count; ++i) {
            const auto& a = r.actions[i];
            if (a.check < 0 && a.operand.place == rules::Place::table && (claimed & (1u << a.operand.reg)) &&
                !claimed_at_entry(r, a.operand))
                return "operation " + std::to_string(i + 1) + ": a claim must be checked and written in one phase; " +
                       "`when` runs at entry and `set` at return, so write the row in `before`";
        }
    }
    return {};
}

int rule(lua_State* L) {
    auto& s = script(L);
    if (const auto why = native_permission(s)) return failure(L, why);
    lua_Integer index = -1;
    bool ok = false;
    {
        const auto name = text(L, 1);
        if (std::find(s.manifest.ids.begin(), s.manifest.ids.end(), name) == s.manifest.ids.end()) {
            s.error = "ID not listed in script.json needs_ids";
        } else if (lua_type(L, 2) != LUA_TTABLE) {
            s.error = "rule spec must be a table with `set` or `ret`";
        } else if (s.rules.size() >= rules::max_rules_per_script) {
            s.error = "rule limit (32 per script)";
        } else if (!s.owner.requirements.rule) {
            s.error = "CDAL rule adapter unavailable (hooks required)";
        } else {
            auto compiled = std::make_shared<rules::Rule>();
            compiled->cells = s.cells;  // every rule of a script shares its $0..$15
            const auto why = parse_rule(L, 2, *compiled);
            if (!why.empty()) {
                s.error = why;
            } else {
                std::shared_ptr<void> hook;
                try {
                    s.error.clear();
                    hook = s.owner.requirements.rule(s.owner.requirements.user, name, compiled, s.manifest.name, s.error);
                    if (!hook && s.error.empty()) s.error = "CDAL rule hook failed";
                } catch (const std::exception& e) { s.error = e.what(); }
                catch (...) { s.error = "CDAL rule hook failed"; }
                if (hook) {
                    s.rules.push_back({std::move(compiled), std::move(hook)});
                    index = static_cast<lua_Integer>(s.rules.size() - 1);
                    ok = true;
                }
            }
        }
    }
    if (!ok) return failure(L, s.error.c_str());
    lua_createtable(L, 0, 6);
    const std::pair<const char*, lua_CFunction> methods[] = {{"set", rule_set}, {"when", rule_when},
        {"enable", rule_enable}, {"hits", rule_hits}, {"active", rule_active}, {"remove", rule_remove}};
    for (const auto& [method, fn] : methods) {
        lua_pushinteger(L, index); lua_pushcclosure(L, fn, 1); lua_setfield(L, -2, method);
    }
    return 1;
}

// cdal.cell(i [, type]) / cdal.set_cell(i, value [, type]): the script's
// cells $0..$15 that its rules read and write. Type is i64 (default), u64,
// i32, u32, i16, u16, i8, u8, f64 or f32, as in a rule's "$3.f32".
// Cell number at argument 1 and an optional type name at `type_index`.
std::string cell_operand(lua_State* L, int type_index, rules::Operand& o) {
    if (lua_type(L, 1) != LUA_TNUMBER) return "cell number must be 0 to 15";
    const double n = lua_tonumber(L, 1);
    if (n != std::floor(n) || n < 0 || n >= static_cast<double>(rules::cell_count)) return "cell number must be 0 to 15";
    std::string text = "$" + std::to_string(static_cast<int>(n));
    if (!lua_isnoneornil(L, type_index)) {
        if (lua_type(L, type_index) != LUA_TSTRING) return "cell type must be text such as \"f32\"";
        text += std::string(".") + lua_tostring(L, type_index);
    }
    return rules::parse_operand(text, true, o);
}
// cdal.tick(['ms'|'us']): the clock a rule reads as `tick` or `tick_us`, so a
// script can stamp a cell with the same time base (for example on a key event).
int tick(lua_State* L) {
    auto& s = script(L);
    if (const auto why = native_permission(s)) return failure(L, why);
    const char* unit = lua_isnoneornil(L, 1) ? "ms" : lua_type(L, 1) == LUA_TSTRING ? lua_tostring(L, 1) : "";
    const std::string_view u = unit;
    if (u != "ms" && u != "us") return failure(L, "unit must be 'ms' (tick) or 'us' (tick_us)");
    lua_pushnumber(L, static_cast<double>(rules::now(u == "us")));
    return 1;
}
// cdal.table_keep(t, keep): with keep = true, keyed table #t never replaces a
// row: a write of a new key to a full table fails until a rule removes a row.
int table_keep(lua_State* L) {
    auto& s = script(L);
    if (const auto why = native_permission(s)) return failure(L, why);
    if (!s.cells) return failure(L, "cells unavailable");
    const double t = lua_type(L, 1) == LUA_TNUMBER ? lua_tonumber(L, 1) : -1;
    if (!(t == 0 || t == 1 || t == 2 || t == 3)) return failure(L, "table must be 0 to 3");
    if (lua_type(L, 2) != LUA_TBOOLEAN) return failure(L, "keep must be true or false");
    s.cells->tables[static_cast<std::size_t>(t)].keep.store(lua_toboolean(L, 2) != 0, std::memory_order_relaxed);
    lua_pushboolean(L, true);
    return 1;
}
// cdal.table_rows(t, n): table #t uses only n rows (1 to 64), so it replaces
// its least recently used row once n keys are in it. Only before the table is first used.
int table_rows(lua_State* L) {
    auto& s = script(L);
    if (const auto why = native_permission(s)) return failure(L, why);
    if (!s.cells) return failure(L, "cells unavailable");
    const double t = lua_type(L, 1) == LUA_TNUMBER ? lua_tonumber(L, 1) : -1;
    if (!(t == 0 || t == 1 || t == 2 || t == 3)) return failure(L, "table must be 0 to 3");
    const double n = lua_type(L, 2) == LUA_TNUMBER ? lua_tonumber(L, 2) : 0;
    if (!(n >= 1 && n <= static_cast<double>(rules::table_rows) && n == std::floor(n))) return failure(L, "rows must be a whole number from 1 to 64");
    auto& table = s.cells->tables[static_cast<std::size_t>(t)];
    if (table.busy.test_and_set(std::memory_order_acquire)) return failure(L, "table is busy; try again");
    const bool used = table.clock != 0;
    if (!used) table.rows.store(static_cast<std::size_t>(n), std::memory_order_relaxed);
    table.busy.clear(std::memory_order_release);
    if (used) return failure(L, "set the row count before any rule uses the table");
    lua_pushboolean(L, true);
    return 1;
}
int cell(lua_State* L) {
    auto& s = script(L);
    if (const auto why = native_permission(s)) return failure(L, why);
    if (!s.cells) return failure(L, "cells unavailable");
    rules::Operand o;
    const auto why = cell_operand(L, 2, o);
    if (!why.empty()) return failure(L, why.c_str());
    const auto raw = s.cells->v[o.reg].load(std::memory_order_acquire);
    if (o.width == rules::Width::f64) { double d; std::memcpy(&d, &raw, sizeof d); lua_pushnumber(L, d); return 1; }
    if (o.width == rules::Width::f32) {
        float f; const auto low = static_cast<std::uint32_t>(raw); std::memcpy(&f, &low, sizeof f);
        lua_pushnumber(L, static_cast<double>(f)); return 1;
    }
    const unsigned bits = o.width == rules::Width::b8 ? 8 : o.width == rules::Width::b16 ? 16 : o.width == rules::Width::b32 ? 32 : 64;
    const std::uint64_t u = bits == 64 ? raw : raw & ((std::uint64_t(1) << bits) - 1);
    if (o.is_unsigned) { lua_pushnumber(L, static_cast<double>(u)); return 1; }
    std::int64_t v = static_cast<std::int64_t>(u);
    if (bits < 64 && ((u >> (bits - 1)) & 1)) v = static_cast<std::int64_t>(u | ~((std::uint64_t(1) << bits) - 1));
    lua_pushnumber(L, static_cast<double>(v));
    return 1;
}
// cdal.clock_rate([factor]): the game's own clock reads run `factor` times as
// fast. One native script owns the rate at a time; it returns to 1 when that
// script stops. Without an argument, returns the factor in force.
int clock_rate(lua_State* L) {
    auto& s = script(L);
    if (const auto why = native_permission(s)) return failure(L, why);
    auto& rt = s.owner;
    if (lua_isnoneornil(L, 1)) { lua_pushnumber(L, rt.clock_factor); return 1; }
    if (lua_type(L, 1) != LUA_TNUMBER) return failure(L, "factor must be a number from 0.1 to 100");
    const double factor = lua_tonumber(L, 1);
    if (!std::isfinite(factor) || factor < 0.1 || factor > 100) return failure(L, "factor must be a number from 0.1 to 100");
    if (rt.clock_owner && rt.clock_owner != &s)
        return failure(L, ("clock rate is owned by " + rt.clock_owner->manifest.name).c_str());
    if (!rt.requirements.clock_rate) return failure(L, "clock rate unavailable in this host");
    std::string why;
    if (!rt.requirements.clock_rate(rt.requirements.user, factor, why)) return failure(L, why.c_str());
    rt.clock_factor = factor;
    rt.clock_paused = false;
    rt.clock_owner = factor == 1.0 ? nullptr : &s;
    if (factor != 1.0) rt.clock_used = true;
    rt.clock_rebased = std::chrono::steady_clock::now();
    lua_pushboolean(L, true);
    return 1;
}
int set_cell(lua_State* L) {
    auto& s = script(L);
    if (const auto why = native_permission(s)) return failure(L, why);
    if (!s.cells) return failure(L, "cells unavailable");
    rules::Operand o;
    auto why = cell_operand(L, 3, o);
    if (!why.empty()) return failure(L, why.c_str());
    std::uint64_t bits = 0;
    why = rule_value(L, 2, o, rules::Op::set, bits);
    if (!why.empty()) return failure(L, why.c_str());
    if (o.width == rules::Width::f32) {  // rule_value gives double bits; cells keep f32 in the low half
        double d; std::memcpy(&d, &bits, sizeof d);
        const float f = static_cast<float>(d); std::uint32_t low; std::memcpy(&low, &f, sizeof low); bits = low;
    } else if (!o.is_float() && o.width != rules::Width::b64) {
        const unsigned w = o.width == rules::Width::b8 ? 8 : o.width == rules::Width::b16 ? 16 : 32;
        bits &= (std::uint64_t(1) << w) - 1;
    }
    s.cells->v[o.reg].store(bits, std::memory_order_release);
    lua_pushboolean(L, true);
    return 1;
}
