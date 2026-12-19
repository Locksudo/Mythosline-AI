-- Waking for the night: a rouse check for the one player character, character.wren. One ten-sided
-- die, tagged "rouse": on a 5 or less her Hunger rises by 1, unless it is already 5.

local RISES_AT = 5    -- the highest face on which Hunger rises
local MAX_HUNGER = 5  -- as rules/schema/character.toml declares it

function run()
  local die = engine.roll(1, 10, "rouse")[1]
  local risen = die <= RISES_AT and engine.get("character.wren", "hunger") < MAX_HUNGER
  if risen then
    engine.adjust("character.wren", "hunger", 1)
  end
  return { risen = risen }
end
