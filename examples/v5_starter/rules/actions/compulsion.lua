-- The table's house rule on a messy critical (table/house_rules/compulsion_die.toml): one
-- six-sided die, tagged "compulsion", and on the house rule's `takes_hold_at` or less the clan's
-- Compulsion takes hold. That number is the table's, in its file, and is read from there. What the
-- Compulsion does is the Storyteller's to narrate; the die only decides whether it comes.
--
-- The script keeps to DESIGN.md section 6: nothing is kept between runs (the only top-level local
-- is a constant), no library table is changed, no table is walked with pairs, and a run makes one
-- engine.roll call.

local HOUSE_RULE = "house_rule.compulsion_die"

function run()
  local takes_hold_at = engine.get(HOUSE_RULE, "takes_hold_at")
  local die = engine.roll(1, 6, "compulsion")[1]
  return { die = die, takes_hold = die <= takes_hold_at }
end
