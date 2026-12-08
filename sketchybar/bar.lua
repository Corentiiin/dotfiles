local colors = require("colors")

-- Equivalent to the --bar domain
-- Translucent blurred material behind the items, like the macOS 26 menu bar
-- with "Show menu bar background" turned on
sbar.bar({
  height = 34,
  color = colors.bar.bg,
  blur_radius = colors.bar.blur,
  padding_right = 10,
  padding_left = 10,
})
