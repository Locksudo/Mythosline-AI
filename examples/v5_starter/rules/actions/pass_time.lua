-- Time passing within the night.
--
-- The chronicle's time, dusk and dawn are texts written HH:MM on a 24-hour clock. The night runs
-- from dusk to dawn, across midnight when dawn is the earlier time of day. The time moves on by
-- `minutes`, but stops at dawn: `passed` is how far it moved, and `at_dawn` whether it now stands at
-- dawn. A time already at dawn, or in the day between dawn and dusk, does not move at all.
--
-- The script keeps to DESIGN.md section 6: nothing is kept between runs (the top-level locals are
-- a constant and functions), no library table is changed, no table is walked with pairs, and it
-- rolls no dice.

local CHRONICLE = "chronicle.main"
local DAY = 24 * 60  -- minutes in a day

-- The minutes after midnight of the chronicle's value `name`, which must be written HH:MM.
local function minutes_of(name)
  local text = engine.get(CHRONICLE, name)
  local hours, minutes = string.match(text, "^(%d%d):(%d%d)$")
  if hours == nil or tonumber(hours) > 23 or tonumber(minutes) > 59 then
    error(CHRONICLE .. "." .. name .. " '" .. text .. "' is not a time written HH:MM")
  end
  return tonumber(hours) * 60 + tonumber(minutes)
end

-- `minutes` after midnight, written HH:MM.
local function written(minutes)
  return string.format("%02d:%02d", minutes // 60, minutes % 60)
end

function run(minutes)
  local dusk = minutes_of("dusk")
  local dawn = minutes_of("dawn")
  local now = minutes_of("time")

  local night = (dawn - dusk) % DAY        -- the length of the night
  local since_dusk = (now - dusk) % DAY    -- more than the night's length in the day
  local left = math.max(night - since_dusk, 0)
  local passed = math.min(minutes, left)
  local time = written((now + passed) % DAY)
  if passed > 0 then
    engine.set(CHRONICLE, "time", time)
  end
  return { time = time, passed = passed, at_dawn = passed == left }
end
