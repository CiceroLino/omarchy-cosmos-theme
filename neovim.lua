-- Cosmos for Neovim. Same base Omarchy uses (aether), with the theme's hierarchy:
-- text is the starlight, structure is blue, and warm color is kept for values and warnings.
local palette = {
  bg = "#000000",
  dark_bg = "#02060D",
  darker_bg = "#010307",
  lighter_bg = "#051329",

  fg = "#E8FAFF",
  dark_fg = "#7C9BB8",
  light_fg = "#A8EFFF",
  bright_fg = "#FFFFFF",
  muted = "#64839F",

  red = "#FF5C72",
  yellow = "#FFD166",
  orange = "#FF9E64",
  green = "#3DDC97",
  cyan = "#00D9FF",
  blue = "#008CFF",
  magenta = "#95A0FF",
  brown = "#8F7565",

  bright_red = "#FF8A9A",
  bright_yellow = "#FFE29A",
  bright_green = "#7BEFC0",
  bright_cyan = "#A8EFFF",
  bright_blue = "#5CB8FF",
  bright_magenta = "#BCC4FF",

  accent = "#008CFF",
  cursor = "#FFFFFF",
  foreground = "#E8FAFF",
  background = "#000000",
  selection = "#063049",
  selection_foreground = "#FFFFFF",
  selection_background = "#063049",
}

local edge = "#12304F" -- borders and guides
local string_color = "#8FE3C8"

local function highlights(hl, c)
  local set = {
    -- Syntax
    Comment = { fg = c.muted, italic = true },
    Constant = { fg = c.orange },
    String = { fg = string_color },
    Character = { fg = string_color },
    Identifier = { fg = c.fg },
    Function = { fg = c.cyan },
    Statement = { fg = c.bright_blue },
    Conditional = { fg = c.bright_blue },
    Repeat = { fg = c.bright_blue },
    Exception = { fg = c.bright_blue },
    Keyword = { fg = c.bright_blue },
    Include = { fg = c.bright_blue },
    Define = { fg = c.bright_blue },
    PreProc = { fg = c.magenta },
    Macro = { fg = c.magenta },
    Label = { fg = c.magenta },
    Type = { fg = c.light_fg },
    StorageClass = { fg = c.bright_blue },
    Structure = { fg = c.light_fg },
    Typedef = { fg = c.light_fg },
    Special = { fg = c.magenta },
    SpecialChar = { fg = c.orange },
    Tag = { fg = c.bright_blue },
    Operator = { fg = c.dark_fg },
    Delimiter = { fg = c.dark_fg },
    Todo = { fg = c.bg, bg = c.cyan, bold = true },
    ["@keyword"] = { fg = c.bright_blue },
    ["@keyword.function"] = { fg = c.bright_blue },
    ["@operator"] = { fg = c.dark_fg },
    ["@punctuation.bracket"] = { fg = c.dark_fg },
    ["@punctuation.delimiter"] = { fg = c.dark_fg },
    ["@variable"] = { fg = c.fg },
    ["@variable.builtin"] = { fg = c.bright_magenta, italic = true },
    ["@variable.parameter"] = { fg = c.bright_magenta },
    ["@variable.member"] = { fg = c.light_fg },
    ["@property"] = { fg = c.light_fg },
    ["@type.builtin"] = { fg = c.light_fg },
    ["@constructor"] = { fg = c.light_fg },
    ["@function.builtin"] = { fg = c.cyan },
    ["@module.builtin"] = { fg = c.magenta },
    ["@tag.tsx"] = { fg = c.cyan },
    ["@tag.javascript"] = { fg = c.cyan },
    ["@string.escape"] = { fg = c.orange },
    ["@string.documentation"] = { fg = c.muted, italic = true },

    -- Editor. lazygit opened inside Neovim (Space G G) reads these groups too.
    CursorLine = { bg = c.lighter_bg },
    CursorLineNr = { fg = c.cyan, bold = true },
    LineNr = { fg = "#3D5872" },
    LineNrAbove = { fg = "#3D5872" },
    LineNrBelow = { fg = "#3D5872" },
    MatchParen = { fg = c.cyan, bold = true, underline = true },
    Search = { fg = c.bright_fg, bg = "#0B4A73" },
    IncSearch = { fg = c.bg, bg = c.cyan, bold = true },
    Substitute = { fg = c.bg, bg = c.orange },
    WinSeparator = { fg = edge },
    VertSplit = { fg = edge },
    FloatBorder = { fg = c.blue, bg = c.dark_bg },
    FloatTitle = { fg = c.cyan, bg = c.dark_bg, bold = true },
    Pmenu = { fg = c.fg, bg = c.dark_bg },
    PmenuSel = { fg = c.bright_fg, bg = c.selection, bold = true },
    PmenuMatch = { fg = c.cyan, bg = c.dark_bg },
    PmenuMatchSel = { fg = c.cyan, bg = c.selection, bold = true },
    PmenuSbar = { bg = c.lighter_bg },
    PmenuThumb = { bg = edge },
    TabLineSel = { fg = c.bg, bg = c.cyan, bold = true },
    Folded = { fg = c.bright_blue, bg = c.lighter_bg },
    Whitespace = { fg = edge },
    NonText = { fg = edge },
    Title = { fg = c.cyan, bold = true },
    Directory = { fg = c.bright_blue },

    -- Diff readable on black
    DiffAdd = { bg = "#06291D" },
    DiffDelete = { bg = "#34101A" },
    DiffChange = { bg = "#071F38" },
    DiffText = { fg = c.bright_fg, bg = "#0B4A73" },

    -- LazyVim plugins
    SnacksIndent = { fg = "#0C2238" },
    SnacksIndentScope = { fg = c.blue },
    SnacksPickerMatch = { fg = c.cyan, bold = true },
    SnacksPickerDir = { fg = c.muted },
    SnacksPickerListCursorLine = { bg = c.selection },
    SnacksDashboardHeader = { fg = c.cyan },
    SnacksDashboardIcon = { fg = c.blue },
    SnacksDashboardKey = { fg = c.cyan },
    SnacksDashboardDesc = { fg = c.light_fg },
    SnacksDashboardFooter = { fg = c.muted },
    BlinkCmpLabelMatch = { fg = c.cyan, bold = true },
    BlinkCmpMenuBorder = { fg = c.blue, bg = c.dark_bg },
    BlinkCmpGhostText = { fg = c.muted, italic = true },
    WhichKey = { fg = c.cyan },
    WhichKeyGroup = { fg = c.bright_blue },
    WhichKeyDesc = { fg = c.fg },
    WhichKeySeparator = { fg = c.muted },
    FlashLabel = { fg = c.bg, bg = c.cyan, bold = true },
    FlashMatch = { fg = c.bright_fg, bg = "#0B4A73" },
    NoiceCmdlinePopupBorder = { fg = c.blue },
    NoiceCmdlineIcon = { fg = c.cyan },
    TroubleNormal = { fg = c.fg, bg = c.bg },
    NeoTreeRootName = { fg = c.cyan, bold = true },
    NeoTreeDirectoryName = { fg = c.light_fg },
    NeoTreeDirectoryIcon = { fg = c.blue },
    NeoTreeIndentMarker = { fg = edge },
    LspReferenceText = { bg = "#0A2440" },
    LspReferenceRead = { bg = "#0A2440" },
    LspReferenceWrite = { bg = "#0A2440", underline = true },
    LspInlayHint = { fg = c.muted, bg = c.dark_bg, italic = true },
  }
  for name, value in pairs(set) do hl[name] = value end
end

-- aether's lualine uses yellow in normal mode. Here each mode gets a theme color.
local function lualine_theme(theme)
  local modes = {
    normal = palette.cyan,
    insert = palette.green,
    visual = palette.magenta,
    replace = palette.red,
    command = palette.orange,
    terminal = palette.blue,
  }
  for mode, color in pairs(modes) do
    theme[mode] = theme[mode] or {}
    theme[mode].a = { bg = color, fg = "#000000", gui = "bold" }
    theme[mode].b = { bg = "None", fg = color }
  end
  theme.normal.c = { bg = "None", fg = palette.dark_fg }
  return theme
end

return {
  {
    "omacom/aether.nvim",
    branch = "v3",
    name = "aether",
    priority = 1000,
    opts = {
      colors = palette,
      styles = { comments = { italic = true }, keywords = {} },
      on_highlights = highlights,
    },
  },
  {
    "nvim-lualine/lualine.nvim",
    optional = true,
    opts = function(_, opts)
      opts.options = opts.options or {}
      local base = opts.options.theme
      opts.options.theme = function()
        local theme = type(base) == "function" and base() or require("lualine.utils.loader").load_theme("auto")
        -- When the theme changes with Neovim open, this function stays registered:
        -- it only paints while the loaded colors are Cosmos's.
        local ok, aether = pcall(require, "aether.config")
        local colors = ok and vim.g.colors_name == "aether" and aether.options and aether.options.colors or {}
        if colors.selection ~= palette.selection or colors.accent ~= palette.accent then return theme end
        return lualine_theme(vim.deepcopy(theme))
      end
    end,
  },
  {
    "LazyVim/LazyVim",
    opts = {
      colorscheme = "aether",
    },
  },
}
