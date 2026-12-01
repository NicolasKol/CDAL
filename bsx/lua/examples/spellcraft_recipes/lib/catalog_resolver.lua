-- Composable Catalog, Element & Socket Resolver for BSX Native VFX (Lua API 7+)
-- Host-agnostic library: zero script-specific globals or UI references.
-- Works identically against live game.vfx.catalog() (fx_*/pafx_*) and MockWorld (effect/*).

local M = {}

M.NOISE_TERMS = {
    "smoke", "dust", "debris", "footprint", "dummy", "test_", "blank", "empty", "camera_", "ui_", "debug"
}

M.SOCKET_PRIORITIES = {
    "gimmick_hand_r", "hand_r", "r_hand", "weapon_r",
    "gimmick_hand_l", "hand_l", "l_hand", "weapon_l",
    "hand", "spine", "chest", "head", "root"
}

M.DEFAULT_CATALOG_QUERIES = {
    "fire", "flame", "ice", "frost", "lightning", "thunder", "magic", "arcane",
    "holy", "heal", "shield", "shadow", "blood", "wind", "aura", "loop",
    "meteor", "nova", "explosion", "beam", "trail", "embers", "pure_gpu"
}

function M.infer_kind(path, api_kind)
    if type(api_kind) == "string" and #api_kind > 0 then
        return api_kind
    end
    local lo = tostring(path or ""):lower()
    if lo:sub(-13) == ".level.effect" then return "level" end
    if lo:sub(-14) == ".action.effect" then return "action" end
    if lo:sub(-15) == ".gimmick.effect" then return "gimmick" end
    if lo:sub(-14) == ".system.effect" then return "system" end
    if lo:sub(-17) == ".sequencer.effect" then return "sequencer" end
    return "other"
end

function M.categorize_element(path)
    local lo = tostring(path or ""):lower()
    if lo:find("fire", 1, true) or lo:find("flame", 1, true) or lo:find("burn", 1, true)
        or lo:find("lava", 1, true) or lo:find("explo", 1, true) or lo:find("blaze", 1, true)
        or lo:find("inferno", 1, true) or lo:find("ember", 1, true) then
        return "Fire"
    end
    if lo:find("ice", 1, true) or lo:find("frost", 1, true) or lo:find("cold", 1, true)
        or lo:find("snow", 1, true) or lo:find("freez", 1, true) or lo:find("blizz", 1, true) then
        return "Frost"
    end
    if lo:find("lightn", 1, true) or lo:find("thun", 1, true) or lo:find("shock", 1, true)
        or lo:find("elec", 1, true) or lo:find("spark", 1, true) or lo:find("storm", 1, true) then
        return "Storm"
    end
    if lo:find("dark", 1, true) or lo:find("shadow", 1, true) or lo:find("void", 1, true)
        or lo:find("blood", 1, true) or lo:find("curse", 1, true) or lo:find("blacksp", 1, true) then
        return "Shadow"
    end
    if lo:find("holy", 1, true) or lo:find("heal", 1, true) or lo:find("light_", 1, true)
        or lo:find("shield", 1, true) or lo:find("buff", 1, true) or lo:find("radiant", 1, true) then
        return "Holy"
    end
    if lo:find("wind", 1, true) or lo:find("tornad", 1, true) or lo:find("air", 1, true)
        or lo:find("gust", 1, true) or lo:find("whirl", 1, true) then
        return "Wind"
    end
    if lo:find("magic", 1, true) or lo:find("arcane", 1, true) or lo:find("spell", 1, true)
        or lo:find("aura", 1, true) or lo:find("mana", 1, true) then
        return "Magic"
    end
    return "Other"
end

function M.is_noise_path(path_or_low)
    local lo = tostring(path_or_low or ""):lower()
    for i = 1, #M.NOISE_TERMS do
        if lo:find(M.NOISE_TERMS[i], 1, true) then
            return true
        end
    end
    return false
end

function M.is_pure_gpu_path(path)
    local lo = tostring(path or ""):lower()
    return lo:find("pure_gpu", 1, true) ~= nil
end

-- Cap UI combo lists under BSX's 254-byte / 64-item limit while preserving critical sockets.
function M.prioritize_sockets(sockets, max_bytes, keep_socket)
    if type(sockets) ~= "table" or #sockets == 0 then
        if type(keep_socket) == "string" and #keep_socket > 0 then
            return { keep_socket }
        end
        return {}
    end
    local cap = math.min(245, tonumber(max_bytes) or 245)
    local max_items = 60
    local out = {}
    local seen = {}
    local bytes = 0

    local function try_add(name)
        if type(name) ~= "string" or #name == 0 or #out >= max_items then
            return false
        end
        local lo = name:lower()
        if seen[lo] then return false end
        local need = #name + 1
        if bytes + need > cap then
            return false
        end
        seen[lo] = true
        out[#out + 1] = name
        bytes = bytes + need
        return true
    end

    if type(keep_socket) == "string" and #keep_socket > 0 then
        for i = 1, #sockets do
            if sockets[i] == keep_socket then
                try_add(keep_socket)
                break
            end
        end
    end

    for _, pat in ipairs(M.SOCKET_PRIORITIES) do
        for i = 1, #sockets do
            local s = sockets[i]
            if type(s) == "string" and s:lower():find(pat, 1, true) then
                try_add(s)
            end
        end
    end

    for i = 1, #sockets do
        try_add(sockets[i])
    end

    if #out == 0 and type(sockets[1]) == "string" and #sockets[1] > 0 then
        out[1] = sockets[1]:sub(1, math.max(1, cap - 2))
    end
    return out
end

function M.pick_socket(sockets, prefs, fallback)
    if type(sockets) ~= "table" or #sockets == 0 then
        return fallback or ""
    end
    if type(prefs) == "table" then
        for _, p in ipairs(prefs) do
            if type(p) == "string" and #p > 0 then
                local plo = p:lower()
                for i = 1, #sockets do
                    local s = sockets[i]
                    if type(s) == "string" and s:lower():find(plo, 1, true) then
                        return s
                    end
                end
            end
        end
    end
    return sockets[1] or (fallback or "")
end

function M.new()
    local self = {
        loaded = false,
        all = {},
        by_path = {},
    }

    function self:load(force, extra_queries)
        if self.loaded and not force then
            return self.all
        end
        if not (game and game.vfx and game.vfx.catalog) then
            return self.all
        end
        local seen, list, by_p = {}, {}, {}

        local function merge_query(q, lim)
            local ok, res = pcall(game.vfx.catalog, q, lim)
            if not ok or type(res) ~= "table" then return end
            for i = 1, #res do
                local row = res[i]
                local p = row and row.path
                if type(p) == "string" and #p > 0 then
                    local lo = p:lower()
                    if not seen[lo] then
                        seen[lo] = true
                        local item = {
                            row = row.row or 0,
                            path = p,
                            low = lo,
                            kind = M.infer_kind(p, row.kind),
                            element = M.categorize_element(p),
                            is_noise = M.is_noise_path(lo),
                            is_pure_gpu = M.is_pure_gpu_path(lo),
                        }
                        list[#list + 1] = item
                        by_p[lo] = item
                    end
                end
            end
        end

        merge_query("", 2000)
        for _, q in ipairs(M.DEFAULT_CATALOG_QUERIES) do
            merge_query(q, 300)
        end
        if type(extra_queries) == "table" then
            for _, q in ipairs(extra_queries) do
                merge_query(q, 300)
            end
        end

        if #list > 0 then
            table.sort(list, function(a, b) return a.low < b.low end)
            self.all = list
            self.by_path = by_p
            self.loaded = true
        end
        return self.all
    end

    function self:lookup(path)
        if type(path) ~= "string" or #path == 0 then return nil end
        return self.by_path[path:lower()]
    end

    function self:pick_best(terms, prefer_level, opts)
        if #self.all == 0 then
            self:load(false)
        end
        if #self.all == 0 then
            return ""
        end
        opts = opts or {}
        local allow_pure_gpu = (opts.allow_pure_gpu == true)
        local best_score, best_path = -10000, nil
        local term_list = type(terms) == "table" and terms or { tostring(terms or "") }

        for i = 1, #self.all do
            local e = self.all[i]
            local lo = e.low
            local score = 0
            local term_hit = false
            for ti, term in ipairs(term_list) do
                local tlo = tostring(term or ""):lower()
                if #tlo > 0 and lo:find(tlo, 1, true) then
                    term_hit = true
                    score = score + (#term_list - ti + 1) * 20
                    break
                end
            end
            if term_hit then
                if e.is_noise then score = score - 200 end
                if e.is_pure_gpu and not allow_pure_gpu then score = score - 120 end
                if prefer_level then
                    if e.kind == "level" then score = score + 35 end
                    if lo:find("loop", 1, true) or lo:find("aura", 1, true) then score = score + 25 end
                    if lo:find("hit", 1, true) or lo:find("end", 1, true) then score = score - 25 end
                else
                    if e.kind == "action" then score = score + 20 end
                    if lo:find("cast", 1, true) or lo:find("shot", 1, true) or lo:find("proj", 1, true) then score = score + 15 end
                end
                if lo:find("common_smoke", 1, true) then score = score - 300 end
                if score > best_score then
                    best_score = score
                    best_path = e.path
                end
            end
        end

        if best_path then return best_path end
        for i = 1, #self.all do
            local e = self.all[i]
            if not e.is_noise and (allow_pure_gpu or not e.is_pure_gpu) then
                return e.path
            end
        end
        return self.all[1] and self.all[1].path or ""
    end

    -- Priority: explicit slot_override -> listed spec.effect -> catalog keyword score -> fallback
    function self:resolve_slot(spec)
        if #self.all == 0 then
            self:load(false)
        end
        if type(spec) == "string" then
            if #spec == 0 then return "" end
            if #self.all == 0 or self.by_path[spec:lower()] then
                return spec
            end
            return spec
        end
        if type(spec) ~= "table" then
            return ""
        end

        local ov = spec.override
        if type(ov) == "string" and #ov > 0 then
            if #self.all == 0 or self.by_path[ov:lower()] or spec.force_override then
                return ov
            end
        end

        local eff = spec.effect
        if type(eff) == "string" and #eff > 0 then
            if #self.all == 0 or self.by_path[eff:lower()] then
                return eff
            end
        end

        if type(spec.terms) == "table" and #spec.terms > 0 and #self.all > 0 then
            local picked = self:pick_best(spec.terms, spec.prefer_level == true, spec)
            if #picked > 0 then
                return picked
            end
        end

        if type(eff) == "string" and #eff > 0 then
            return eff
        end
        if type(spec.fallback) == "string" and #spec.fallback > 0 then
            return spec.fallback
        end
        return ""
    end

    return self
end

return M
