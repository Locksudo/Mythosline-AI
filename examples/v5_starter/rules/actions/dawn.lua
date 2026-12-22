-- Dawn, as each session closes or when the player plays on past it: the chronicle's count of nights
-- moves on by 1, and its time becomes its dawn. No die is rolled.
--
-- The script keeps to DESIGN.md section 6: nothing is kept between runs (the only top-level local
-- is a constant), no library table is changed, no table is walked with pairs, and it rolls no dice.

local CHRONICLE = "chronicle.main"

function run()
  engine.adjust(CHRONICLE, "night", 1)
  local dawn = engine.get(CHRONICLE, "dawn")
  -- Only a value that changes is set: a night already run to dawn leaves the time as it is.
  if engine.get(CHRONICLE, "time") ~= dawn then
    engine.set(CHRONICLE, "time", dawn)
  end
  return { night = engine.get(CHRONICLE, "night"), time = dawn }
end
