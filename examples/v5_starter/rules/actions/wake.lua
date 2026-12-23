-- Waking at dusk, as each session opens, or after action.dawn when the player plays on.
--
-- The chronicle's time becomes its dusk. Then the player's character makes the Rouse Check every
-- vampire makes on waking: one ten-sided die, tagged "rouse", and on a 5 or less Hunger rises by 1,
-- unless it is already 5, the most it can be. The day's rest also gives back superficial Willpower
-- damage, as many boxes as the higher of their Composure and Resolve; aggravated damage stays, and so
-- does all damage to Health, which only the blood mends (action.heal). A character not yet made
-- (created is false, as it is until session zero makes them) has no Hunger to speak of, so no die is
-- rolled for them and nothing heals: the first session's opening rolls nothing.
--
-- The script keeps to DESIGN.md section 6: nothing is kept between runs (the top-level locals are
-- constants), no library table is changed, no table is walked with pairs, and a run makes at most
-- one engine.roll call.

local CHRONICLE = "chronicle.main"
local CHARACTER = "character.player"  -- the starter's one player character
local RISES_AT = 5                    -- the highest face on which Hunger rises
local MAX_HUNGER = 5                  -- as rules/schema/character.toml declares it

function run()
  local dusk = engine.get(CHRONICLE, "dusk")
  -- Only a value that changes is set, so a session that opens at dusk leaves nothing in the log.
  if engine.get(CHRONICLE, "time") ~= dusk then
    engine.set(CHRONICLE, "time", dusk)
  end
  if not engine.get(CHARACTER, "created") then
    return { time = dusk, rolled = false }
  end

  local hunger = engine.get(CHARACTER, "hunger")
  local die = engine.roll(1, 10, "rouse")[1]
  local rose = die <= RISES_AT and hunger < MAX_HUNGER
  if rose then
    engine.adjust(CHARACTER, "hunger", 1)
    hunger = hunger + 1
  end

  local composure = engine.get(CHARACTER, "attribute.composure")
  local resolve = engine.get(CHARACTER, "attribute.resolve")
  local superficial = engine.get(CHARACTER, "willpower_superficial")
  local willpower_healed = math.min(superficial, math.max(composure, resolve))
  if willpower_healed > 0 then
    engine.adjust(CHARACTER, "willpower_superficial", -willpower_healed)
  end
  return {
    time = dusk,
    rolled = true,
    die = die,
    hunger = hunger,
    rose = rose,
    willpower_healed = willpower_healed,
  }
end
