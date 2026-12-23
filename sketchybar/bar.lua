local colors = require("colors")

-- Equivalent to the --bar domain
-- Translucent blurred material behind the items, like the macOS 26 menu bar
-- with "Show menu bar background" turned on
sbar.bar({
  -- The notch (and native menu bar) height with the display set to "More
  -- Space", 1800x1169. Also in yabairc (external_bar) and bar_events.c
  height = 38,
  color = colors.bar.bg,
  blur_radius = colors.bar.blur,
  padding_right = 10,
  padding_left = 10,
})
