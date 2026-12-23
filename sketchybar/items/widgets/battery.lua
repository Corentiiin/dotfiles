local icons    = require("icons")
local colors   = require("colors")
local settings = require("settings")
local hover    = require("helpers.hover")
local Menu     = require("helpers.menu")

-- Menu bar extra + popup modelled on the macOS 26 Battery menu:
-- title with the charge, power source and time estimate, settings link

-- The battery with the percentage inside, like macOS 26: helpers/battery_icon
-- draws it as an image (digits cut out of the battery), cached per state in
-- ~/.cache/sketchybar/battery-<width>. The label is only a fallback with no reading.
local ICON_W   = 28  -- pt, body and nub (the PNG is 2x)
local ICON_PAD = 10  -- room for the hover highlight
local TRACK    = 0x80ffffff -- empty part of the battery, 50 % white like macOS

local helper    = (os.getenv("CONFIG_DIR") or ".") .. "/helpers/battery_icon/bin/battery_icon"
local cache_dir = os.getenv("HOME") .. "/.cache/sketchybar/battery-" .. ICON_W
os.execute("mkdir -p '" .. cache_dir .. "'")

local battery = sbar.add("item", "widgets.battery", {
  position      = "right",
  padding_left  = 2,
  padding_right = 2,
  width         = ICON_W + 2 * ICON_PAD,
  icon = {
    string        = "",
    padding_left  = 0,
    padding_right = 0,
    background    = {
      drawing = true,
      color   = colors.transparent,
      image   = { scale = 0.5, drawing = false,
                  padding_left = ICON_PAD, padding_right = ICON_PAD },
    },
  },
  label = {
    drawing = false,
    font = {
      family = settings.font.text,
      style  = settings.font.style_map["Regular"],
      size   = 19.0,
    },
    padding_left  = ICON_PAD,
    padding_right = ICON_PAD,
  },
  background = { drawing = true, color = colors.transparent },
})

local menu = Menu.new(battery)
hover(battery, function() return menu.is_open end)

-- ── State ─────────────────────────────────────────────────────────────────────
local state = { percent = nil, charging = false, charged = false, ac = false, low_power = false }

local function file_exists(path)
  local file = io.open(path, "r")
  if file then file:close() end
  return file ~= nil
end

local function show_image(path)
  battery:set({
    icon  = { background = { image = { string = path, drawing = true } } },
    label = { drawing = false },
  })
end

-- `sync` only at load, so the first frame already has the battery; later
-- states are drawn in the background (a few ms, once per state)
local function paint(sync)
  local charge = state.percent
  if not charge then
    battery:set({
      icon  = { background = { image = { drawing = false } } },
      label = { drawing = true, string = icons.battery._0, color = colors.label },
    })
    return
  end

  -- Like the macOS menu bar: white (a bolt or plug shows the adapter), yellow in Low
  -- Power Mode, red when low on battery
  local fill = colors.label
  if state.low_power then
    fill = colors.yellow
  elseif charge <= 20 and not state.ac then
    fill = colors.red
  end

  -- Like macOS: on the adapter, a bolt until the battery is charged (also
  -- while charging is only paused by Optimized Charging), then a plug
  local power = 0
  if state.ac then power = state.charged and 2 or 1 end
  local path = string.format("%s/%d_%08x_%d.png", cache_dir, charge, fill, power)
  if file_exists(path) then show_image(path); return end

  local command = string.format("'%s' %d %08x %08x %d '%s'", helper, charge, fill, TRACK, power, path)
  if sync then
    os.execute(command)
    show_image(path)
  else
    -- `; echo` so the callback always gets some output
    sbar.exec(command .. "; echo", function() show_image(path) end)
  end
end

-- `pmset -g batt`:
--   Now drawing from 'Battery Power'
--    -InternalBattery-0 (id=…)	49%; discharging; 8:57 remaining present: true
local function parse_pmset(output)
  output = tostring(output or "")
  local percent, status, estimate = output:match("(%d+)%%; ([^;]+); ([^\n]*)")
  return {
    percent  = tonumber(percent),
    status   = status or "",
    ac       = output:find("'AC Power'", 1, true) ~= nil,
    estimate = (estimate or ""):match("(%d+:%d+)"),
  }
end

-- Read once at load, before the first frame, so the bar never shows an empty
-- battery; afterwards battery_change keeps it up to date
do
  local pipe = io.popen("pmset -g batt 2>/dev/null")
  if pipe then
    local now = parse_pmset(pipe:read("a"))
    pipe:close()
    state.percent  = now.percent
    state.ac       = now.ac
    state.charging = now.status == "charging" or now.status == "finishing charge"
    state.charged  = now.status == "charged"
  end
  paint(true)
end

-- ── Popup ─────────────────────────────────────────────────────────────────────
local function hours_minutes(estimate)
  local hours, minutes = estimate:match("(%d+):(%d+)")
  hours, minutes = tonumber(hours), tonumber(minutes)
  if hours == 0 then return minutes .. " min" end
  return hours .. " h " .. string.format("%02d", minutes)
end

local function build(m, now)
  m:title("Battery", nil, state.percent and (state.percent .. " %") or nil)
  m:info("Power Source: " .. (state.ac and "Power Adapter" or "Battery"))

  if now.status == "charged" then
    m:info("Fully Charged")
  elseif now.estimate and now.estimate ~= "0:00" then
    m:info(state.charging and (hours_minutes(now.estimate) .. " until full")
                           or (hours_minutes(now.estimate) .. " remaining"))
  elseif state.ac and not state.charging then
    m:info("Not Charging")
  end
  if state.low_power then m:info("Low Power Mode: On") end

  m:separator()
  m:action("Battery Settings…", function(_)
    menu:close()
    sbar.exec("open 'x-apple.systempreferences:com.apple.Battery-Settings.extension'")
  end)
end

local function close_menu()
  menu:close()
  battery:set({ background = { color = colors.transparent } })
end

battery:subscribe("mouse.clicked", function(_)
  if menu.is_open then close_menu(); return end
  -- The time estimate is only needed here, so it is read when the menu opens
  sbar.exec("pmset -g batt 2>/dev/null", function(output)
    local now = parse_pmset(output)
    menu:open(function(m) build(m, now) end)
    battery:set({ background = { color = colors.highlight } })
  end)
end)

battery:subscribe("mouse.exited.global", close_menu)

-- ── Live Updates ──────────────────────────────────────────────────────────────
-- battery_change comes from helpers/bar_events as soon as macOS updates the
-- power source (PERCENT, CHARGING, AC, LPM), so nothing is polled
sbar.add("event", "battery_change")

battery:subscribe("battery_change", function(env)
  state.percent   = tonumber(env.PERCENT)
  state.charging  = env.CHARGING == "1"
  state.charged   = env.CHARGED == "1"
  state.ac        = env.AC == "1"
  state.low_power = env.LPM == "1"
  paint()
end)

-- After a reload or wake, ask the helper to resend the current state
battery:subscribe({ "forced", "system_woke" }, function(_)
  sbar.exec("pkill -USR1 -x bar_events")
end)
