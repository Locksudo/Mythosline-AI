-- The V5 check, with what the Hunger dice do to it.
--
-- The pool is the sum of the character's ratings in the traits named in `pool`: that many
-- ten-sided dice. As many of them as the character's Hunger, but never more than the pool holds,
-- are Hunger dice; the rest are normal dice. The two kinds are rolled apart (tags "normal" and
-- "hunger") and reported apart.
--
-- Every die showing 6 or more is a success, whichever kind it is. Tens count in pairs: each pair
-- of tens, on dice of either kind, is worth four successes instead of two, and a ten left over
-- counts as one. The check passes when the successes reach the difficulty. Four more fields say
-- what kind of result it was, two of them decided by the Hunger dice:
--   critical       it passed, and at least one pair of tens was counted;
--   messy          a critical with a ten on a Hunger die: the character succeeds, but the Beast
--                  chooses how;
--   bestial        it failed, and a Hunger die shows 1: the Beast makes the failure worse;
--   total_failure  not one success.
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

-- How many dice in `dice` show `face`.
local function showing(dice, face)
  local n = 0
  for _, die in ipairs(dice) do
    if die == face then n = n + 1 end
  end
  return n
end

-- How many dice in `dice` show a success.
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

  -- Each ten is already one success; a pair adds two more, to make four.
  local pairs_of_tens = (showing(normal, 10) + showing(hunger, 10)) // 2
  local successes = successes_in(normal) + successes_in(hunger) + 2 * pairs_of_tens
  local passed = successes >= difficulty
  local critical = passed and pairs_of_tens > 0

  return {
    successes = successes,
    difficulty = difficulty,
    passed = passed,
    critical = critical,
    messy = critical and showing(hunger, 10) > 0,
    bestial = not passed and showing(hunger, 1) > 0,
    total_failure = successes == 0,
    normal = normal,
    hunger = hunger,
  }
end
