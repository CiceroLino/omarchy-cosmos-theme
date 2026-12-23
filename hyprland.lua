-- Cosmos for Hyprland: borders, window transparency and fzf colors.
-- Only applies while the theme is active. The mode chosen in Appearance > Windows > Window Opacity
-- (Opaque or Glassy) is loaded after this file and still wins.

local active_border_color = { colors = { "rgba(00d9ffee)", "rgba(005dffee)" }, angle = 45 }
local inactive_border_color = "rgba(12304faa)"

hl.config({
  general = { col = { active_border = active_border_color, inactive_border = inactive_border_color } },
  group = { col = { border_active = active_border_color, border_inactive = inactive_border_color } },
})

-- Reads window_* from ~/.config/cosmos/cosmos.conf. Change it with: cosmos opacity 0.85
local function read_config()
  local values = {}
  local base = os.getenv("XDG_CONFIG_HOME") or ((os.getenv("HOME") or "") .. "/.config")
  local file = io.open(base .. "/cosmos/cosmos.conf", "r")
  if file then
    for line in file:lines() do
      local key, value = line:match("^%s*(window_[%w_]+)%s*=%s*([%w%.]+)")
      if key then values[key] = value end
    end
    file:close()
  end
  return values
end

local config = read_config()

local function opacity(key, default)
  local value = tonumber(config[key])
  if not value or value < 0.3 or value > 1 then return default end
  return value
end

local active = opacity("window_opacity", 0.90)
local inactive = opacity("window_opacity_inactive", 0.84)

if o and o.window then
  -- The same windows Omarchy already treats as transparent: terminals, TUIs and the like.
  o.window({ tag = "transparent-window" }, { opacity = string.format("%.3f %.3f", active, inactive) })
end

-- Blur behind windows, so text stays readable over the star. Uses Omarchy's own
-- glass, which honors disabled animations and software rendering.
if config.window_blur ~= "false" and math.min(active, inactive) < 0.97 then
  local ok, glass = pcall(require, "default.hypr.glass")
  if ok and type(glass) == "function" then glass() end
end

-- fzf does not follow the terminal palette on its own.
hl.env("FZF_DEFAULT_OPTS", "--color=dark,fg:#E8FAFF,bg:-1,hl:#008CFF,fg+:#FFFFFF,bg+:#063049,hl+:#00D9FF,"
  .. "gutter:-1,prompt:#00D9FF,pointer:#00D9FF,marker:#3DDC97,spinner:#00D9FF,info:#64839F,header:#64839F,"
  .. "border:#12304F,separator:#12304F,scrollbar:#008CFF,query:#FFFFFF,label:#A8EFFF")
