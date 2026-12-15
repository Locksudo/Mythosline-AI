-- Damage to a V5 tracker, Health or Willpower.
--
-- A tracker is three values on the character: `<tracker>_max` boxes, of which
-- `<tracker>_superficial` hold superficial damage and `<tracker>_aggravated` hold aggravated
-- damage; the rest are empty. Damage goes on one point at a time. A point of either kind fills an
-- empty box with its own kind. With no empty box left, the point instead turns one superficial
-- box into aggravated, whichever kind the point was. Once every box is aggravated, further points
-- do nothing. A tracker with no empty box is impaired; one with every box aggravated is
-- overwhelmed. (Vampires halve superficial Health damage in V5; this sample leaves that out.)
--
-- action.contest marks Willpower damage by the same rule. One script cannot call another, so
-- contest.lua repeats `mark` below; a change to the rule changes both.
--
-- The script keeps to DESIGN.md section 6: nothing is kept between runs (the top-level locals are
-- constants and functions), no library table is changed, no table is walked with pairs, and it
-- rolls no dice.

local TRACKERS = "'health' or 'willpower'"
local KINDS = "'superficial' or 'aggravated'"

-- The superficial and aggravated damage on a tracker of `max` boxes after `amount` points of
-- `kind`, one at a time, starting from `superficial` and `aggravated`.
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

function run(character, tracker, kind, amount)
  if tracker ~= "health" and tracker ~= "willpower" then
    error("unknown tracker '" .. tracker .. "': expected " .. TRACKERS)
  end
  if kind ~= "superficial" and kind ~= "aggravated" then
    error("unknown kind '" .. kind .. "': expected " .. KINDS)
  end

  local max = engine.get(character, tracker .. "_max")
  local before_superficial = engine.get(character, tracker .. "_superficial")
  local before_aggravated = engine.get(character, tracker .. "_aggravated")
  local superficial, aggravated = mark(max, before_superficial, before_aggravated, kind, amount)

  -- Only a value that changed is set, so a point that does nothing leaves nothing in the log.
  if superficial ~= before_superficial then
    engine.set(character, tracker .. "_superficial", superficial)
  end
  if aggravated ~= before_aggravated then
    engine.set(character, tracker .. "_aggravated", aggravated)
  end

  return {
    tracker = tracker,
    superficial = superficial,
    aggravated = aggravated,
    max = max,
    impaired = superficial + aggravated >= max,
    overwhelmed = aggravated >= max,
  }
end
