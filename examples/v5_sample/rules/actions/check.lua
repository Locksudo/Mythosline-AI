-- The V5 check, as stage one plays it.
--
-- The pool is the sum of the character's ratings in the traits named in `pool`: that many
-- ten-sided dice. As many of them as the character's Hunger, but never more than the pool holds,
-- are Hunger dice; the rest are normal dice. Every die showing 6 or more is a success, whichever
-- kind it is, and the check passes when the successes reach the difficulty. The two kinds are
-- rolled and reported apart (tags "normal" and "hunger"), but stage one gives Hunger dice no
-- meaning of their own: what they do to a result, and what a pair of tens does, is stage two.
--
-- The script reads state and changes none of it. It keeps to DESIGN.md section 6: nothing is kept
-- between runs (the only top-level local is a constant), no library table is changed, no table is
-- walked with pairs, and a run makes at most two engine.roll calls, with short tags.

local SUCCESS = 6  -- the lowest face that counts as a success

-- `count` ten-sided dice tagged `tag`; none, and no roll in the log, when there are none to roll.
local function roll(count, tag)
  if count == 0 then return {} end
  return engine.roll(count, 10, tag)
end

local function successes_in(dice)
  local n = 0
  for _, die in ipairs(dice) do
    if die >= SUCCESS then n = n + 1 end
  end
  return n
end

function run(character, pool, difficulty)
  -- A trait the character has no rating for stops the run here, with the store's own message,
  -- before any die is drawn.
  local size = 0
  for _, trait in ipairs(pool) do
    size = size + engine.get(character, trait)
  end

  local hunger_count = math.min(engine.get(character, "hunger"), size)
  local normal = roll(size - hunger_count, "normal")
  local hunger = roll(hunger_count, "hunger")
  local successes = successes_in(normal) + successes_in(hunger)

  return {
    successes = successes,
    difficulty = difficulty,
    passed = successes >= difficulty,
    normal = normal,
    hunger = hunger,
  }
end
