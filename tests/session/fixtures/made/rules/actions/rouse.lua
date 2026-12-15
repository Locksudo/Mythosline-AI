-- A rouse of the blood: what a vampire risks each time they wake the blood to use a power.
--
-- One ten-sided die, tagged "rouse". On 6 or more the blood answers and nothing changes.
-- Otherwise Hunger rises by 1, unless it is already 5, the most it can be: then it stays at 5.
-- hunger_at_max is true whenever Hunger is 5 after the rouse, so the Storyteller knows the
-- Beast is close and that a failed rouse can raise it no further.
--
-- The script keeps to DESIGN.md section 6: nothing is kept between runs (the only top-level
-- locals are constants), no library table is changed, no table is walked with pairs, and a run
-- makes one engine.roll call.

local SUCCESS = 6     -- the lowest face on which Hunger does not rise
local MAX_HUNGER = 5  -- as rules/schema/character.toml declares it

function run(character)
  -- Read before the die is drawn, so an entity with no hunger value stops the run with no roll.
  local hunger = engine.get(character, "hunger")
  local die = engine.roll(1, 10, "rouse")[1]

  local rose = die < SUCCESS and hunger < MAX_HUNGER
  if rose then
    engine.adjust(character, "hunger", 1)
    hunger = hunger + 1
  end

  return {
    die = die,
    hunger = hunger,
    rose = rose,
    hunger_at_max = hunger == MAX_HUNGER,
  }
end
