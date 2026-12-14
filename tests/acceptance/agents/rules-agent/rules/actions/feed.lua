-- Feeding: drinking blood lowers Hunger.
--
-- Hunger falls by `amount`, but never below 1: in V5 only a feeding that kills brings Hunger to
-- 0, and this sample does not model killing. A character already at 1 or below is left as they
-- are, so feeding never raises Hunger. No die is rolled.
--
-- The script keeps to DESIGN.md section 6: nothing is kept between runs (the only top-level
-- local is a constant), no library table is changed, no table is walked with pairs, and it rolls
-- no dice.

local LOWEST = 1  -- the lowest Hunger feeding can reach

function run(character, amount)
  local hunger = engine.get(character, "hunger")
  -- A character at the floor or below it already stays where they are.
  local after = hunger
  if hunger > LOWEST then
    after = math.max(hunger - amount, LOWEST)
  end
  local fell_by = hunger - after
  if fell_by > 0 then
    engine.adjust(character, "hunger", -fell_by)
  end

  return {
    hunger = after,
    fell_by = fell_by,
  }
end
