-- Waking for the night: a rouse check for each player character, in the order of experience.toml's
-- players (character.wren, then character.ash). One ten-sided die each, tagged "rouse": on a 5 or
-- less that character's Hunger rises by 1, unless it is already 5, the most it can be.
--
-- The script keeps to DESIGN.md section 6: nothing is kept between runs (the only top-level locals
-- are constants), no library table is changed, no table is walked with pairs, and a run makes one
-- engine.roll call for each player character.

local RISES_AT = 5    -- the highest face on which Hunger rises
local MAX_HUNGER = 5  -- as rules/schema/character.toml declares it

function run()
  local risen = {}
  for _, character in ipairs({ "character.wren", "character.ash" }) do
    local die = engine.roll(1, 10, "rouse")[1]
    if die <= RISES_AT and engine.get(character, "hunger") < MAX_HUNGER then
      engine.adjust(character, "hunger", 1)
      risen[#risen + 1] = character
    end
  end
  return { risen = risen }
end
