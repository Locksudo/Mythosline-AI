-- Healing: one damaged box of a V5 tracker, Health or Willpower, empties again. It undoes what
-- action.damage does, one box to a call.
--
--   Health, superficial     the blood mends it: one Rouse Check.
--   Health, aggravated      the blood mends it, slowly: three Rouse Checks, and at most once a night.
--   Willpower, superficial  not healed here: it comes back on waking (action.wake).
--   Willpower, aggravated   no die: it comes back when what the character does serves what they want,
--                           which the Storyteller judges, and at most once a night.
--
-- The box heals whatever the Rouse Checks show: they decide only the price, as in rouse.lua. Each is
-- one ten-sided die, tagged "rouse", and on a 5 or less Hunger rises by 1, up to 5. At Hunger 5 there
-- is no blood to spare, so Health does not heal until the character has fed.
--
-- "Once a night" is once for each count of chronicle.main's `night`: the count at which each tracker
-- last healed aggravated damage is kept on the character, in `<tracker>_healed_on`.
--
-- It refuses, with a message that names what is wrong, with nothing changed and before any die is
-- drawn, an unknown tracker or kind, superficial Willpower, damage the character does not have, a
-- second aggravated box of one tracker in a night, and Health at Hunger 5.
--
-- The script keeps to DESIGN.md section 6: nothing is kept between runs (the top-level locals are
-- constants), no library table is changed, no table is walked with pairs, and a run makes at most one
-- engine.roll call.

local CHRONICLE = "chronicle.main"
local TRACKERS = "'health' or 'willpower'"
local KINDS = "'superficial' or 'aggravated'"
local CHECKS = { superficial = 1, aggravated = 3 }  -- the Rouse Checks that heal one box of Health
local SUCCESS = 6                                   -- the lowest face on which Hunger does not rise
local MAX_HUNGER = 5                                -- as rules/schema/character.toml declares it

function run(character, tracker, kind)
  if tracker ~= "health" and tracker ~= "willpower" then
    error("unknown tracker '" .. tracker .. "': expected " .. TRACKERS)
  end
  if kind ~= "superficial" and kind ~= "aggravated" then
    error("unknown kind '" .. kind .. "': expected " .. KINDS)
  end
  if tracker == "willpower" and kind == "superficial" then
    error("superficial willpower damage is not healed by a call: it comes back on waking, in action.wake")
  end

  local damaged = tracker .. "_" .. kind
  if engine.get(character, damaged) == 0 then
    error(character .. " has no " .. kind .. " " .. tracker .. " damage to heal")
  end
  local night = engine.get(CHRONICLE, "night")
  local healed_on = tracker .. "_healed_on"
  if kind == "aggravated" and engine.get(character, healed_on) == night then
    error(character .. " has already healed aggravated " .. tracker .. " damage tonight: once a night at most")
  end

  local result = { tracker = tracker }
  if tracker == "health" then
    local hunger = engine.get(character, "hunger")
    if hunger >= MAX_HUNGER then
      error(character .. " is at Hunger " .. MAX_HUNGER .. " and has no blood to heal with until they feed")
    end
    local dice = engine.roll(CHECKS[kind], 10, "rouse")
    local rose_by = 0
    for _, die in ipairs(dice) do
      if die < SUCCESS and hunger + rose_by < MAX_HUNGER then rose_by = rose_by + 1 end
    end
    if rose_by > 0 then engine.adjust(character, "hunger", rose_by) end
    result.dice = dice
    result.hunger = hunger + rose_by
    result.rose_by = rose_by
  end

  engine.adjust(character, damaged, -1)
  if kind == "aggravated" then engine.set(character, healed_on, night) end

  result.superficial = engine.get(character, tracker .. "_superficial")
  result.aggravated = engine.get(character, tracker .. "_aggravated")
  result.max = engine.get(character, tracker .. "_max")
  return result
end
