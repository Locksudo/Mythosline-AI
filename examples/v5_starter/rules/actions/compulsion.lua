-- The table's house rule on a messy critical (table/house_rules/compulsion_die.toml): one
-- six-sided die, tagged "compulsion", and on a 1, 2 or 3 the clan's Compulsion takes hold. What
-- the Compulsion does is the Storyteller's to narrate; the die only decides whether it comes.
--
-- The script keeps to DESIGN.md section 6: nothing is kept between runs (the only top-level local
-- is a constant), no library table is changed, no table is walked with pairs, and a run makes one
-- engine.roll call.

local TAKES_HOLD_AT = 3  -- the highest face on which the Compulsion takes hold

function run()
  local die = engine.roll(1, 6, "compulsion")[1]
  return { die = die, takes_hold = die <= TAKES_HOLD_AT }
end
