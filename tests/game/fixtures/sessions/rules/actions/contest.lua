-- Social conflict in V5: two characters pit their pools against each other, and the loser's
-- Willpower takes the strain.
--
-- Each side's pool is built as action.check builds it: the sum of that character's ratings in
-- the named traits, with as many Hunger dice as their Hunger and never more than the pool holds.
-- The dice are rolled in the order actor_normal, actor_hunger, target_normal, target_hunger, with
-- no roll for a kind that has no dice, and successes are counted as action.check counts them,
-- pairs of tens included. The margin is the actor's successes minus the target's. A positive
-- margin is that much superficial Willpower damage to the target, a negative one is the same to
-- the actor, and a tie hurts no one. The damage is marked as action.damage marks it.
--
-- One script cannot call another, so the few lines that build and count a pool repeat
-- check.lua's, and `mark` repeats damage.lua's; a change to either rule changes both copies.
--
-- The script keeps to DESIGN.md section 6: nothing is kept between runs (the top-level locals
-- are constants and functions), no library table is changed, no table is walked with pairs, and
-- a run makes at most four engine.roll calls, with short tags.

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

-- How many normal and Hunger dice `character` rolls for `traits`. A trait the character has no
-- rating for stops the run with the store's own message.
local function pool_of(character, traits)
  local size = 0
  for _, trait in ipairs(traits) do
    size = size + engine.get(character, trait)
  end
  local hunger_count = math.min(engine.get(character, "hunger"), size)
  return size - hunger_count, hunger_count
end

-- The successes on one side's dice: each pair of tens adds two to the two it already counts.
local function successes_of(normal, hunger)
  local pairs_of_tens = (showing(normal, 10) + showing(hunger, 10)) // 2
  return successes_in(normal) + successes_in(hunger) + 2 * pairs_of_tens
end

-- As in damage.lua: the superficial and aggravated damage on a tracker of `max` boxes after
-- `amount` points of `kind`, one at a time, starting from `superficial` and `aggravated`.
local function mark(max, superficial, aggravated, kind, amount)
  for _ = 1, amount do
    if aggravated >= max then
      break                                -- every box aggravated: nothing more happens
    elseif superficial + aggravated < max then
      if kind == "superficial" then        -- an empty box takes the point's own kind
        superficial = superficial + 1
      else
        aggravated = aggravated + 1
      end
    else                                   -- no empty box: a superficial box turns aggravated
      superficial = superficial - 1
      aggravated = aggravated + 1
    end
  end
  return superficial, aggravated
end

function run(actor, actor_pool, target, target_pool)
  -- Both pools are built before any die is drawn, so a trait with no rating on either side stops
  -- the run with no roll.
  local actor_normal_count, actor_hunger_count = pool_of(actor, actor_pool)
  local target_normal_count, target_hunger_count = pool_of(target, target_pool)

  local actor_normal = roll(actor_normal_count, "actor_normal")
  local actor_hunger = roll(actor_hunger_count, "actor_hunger")
  local target_normal = roll(target_normal_count, "target_normal")
  local target_hunger = roll(target_hunger_count, "target_hunger")

  local actor_successes = successes_of(actor_normal, actor_hunger)
  local target_successes = successes_of(target_normal, target_hunger)
  local margin = actor_successes - target_successes

  local loser, amount = "", 0
  if margin > 0 then
    loser, amount = target, margin
  elseif margin < 0 then
    loser, amount = actor, -margin
  end

  -- On a tie there is no loser, and both Willpower figures are reported as 0.
  local superficial, aggravated = 0, 0
  if loser ~= "" then
    local max = engine.get(loser, "willpower_max")
    local before_superficial = engine.get(loser, "willpower_superficial")
    local before_aggravated = engine.get(loser, "willpower_aggravated")
    superficial, aggravated =
      mark(max, before_superficial, before_aggravated, "superficial", amount)
    if superficial ~= before_superficial then
      engine.set(loser, "willpower_superficial", superficial)
    end
    if aggravated ~= before_aggravated then
      engine.set(loser, "willpower_aggravated", aggravated)
    end
  end

  return {
    actor_successes = actor_successes,
    target_successes = target_successes,
    margin = margin,
    loser = loser,
    willpower_superficial = superficial,
    willpower_aggravated = aggravated,
  }
end
