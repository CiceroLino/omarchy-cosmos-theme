-- Loads the theme's hyprland.lua with Omarchy's real modules and an "hl" that only records.
-- Usage: lua test/hyprland.lua <theme> <omarchy>
local theme, omarchy = arg[1], arg[2]
package.path = omarchy .. "/?.lua;" .. package.path
local rules, configs, envs, fails = {}, {}, {}, 0
hl = {
  config = function(c) configs[#configs + 1] = c end,
  env = function(k, v) envs[k] = v end,
  window_rule = function(r) rules[#rules + 1] = r end,
  layer_rule = function() end,
}
local function check(ok, msg) print((ok and "ok    " or "FAIL  ") .. msg); if not ok then fails = fails + 1 end end
o = { software_rendering_defaults = function() return false end }
function o.window(match, r) r.match = match; hl.window_rule(r) end

dofile(theme .. "/hyprland.lua")
local want = os.getenv("WANT_OPACITY")
check(#rules == 1 and rules[1].match.tag == "transparent-window" and rules[1].opacity == want, "window opacity: " .. tostring(rules[1] and rules[1].opacity))
check(configs[1].general.col.active_border.colors[1] == "rgba(00d9ffee)", "gradient border")
local blur
for _, c in ipairs(configs) do if c.decoration and c.decoration.blur then blur = c.decoration.blur.enabled end end
check(tostring(blur) == os.getenv("WANT_BLUR"), "blur: " .. tostring(blur))
check(envs.FZF_DEFAULT_OPTS:find("pointer:#00D9FF", 1, true) ~= nil, "fzf colors")
rules = {}
dofile(omarchy .. "/default/hypr/toggles/window-opaque.lua")
check(rules[1].match.tag == "transparent-window" and rules[1].opacity == "1 1", "Omarchy's Opaque mode still wins on top")
os.exit(fails == 0 and 0 or 1)
