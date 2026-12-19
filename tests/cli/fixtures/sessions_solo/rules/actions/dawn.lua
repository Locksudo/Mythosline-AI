-- Dawn: the chronicle's night moves on by 1. No die is rolled.
--
-- The script keeps to DESIGN.md section 6: nothing is kept between runs (there is no top-level
-- local), no library table is changed, no table is walked with pairs, and it rolls no dice.

function run()
  engine.adjust("chronicle.main", "night", 1)
  return { night = engine.get("chronicle.main", "night") }
end
