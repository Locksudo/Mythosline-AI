-- A character's Touchstones and Convictions, written whole: each list replaces the one before.
--
-- It refuses, with a message that names what is wrong and with nothing changed, more than three of
-- either, a Touchstone that is not a person or is named twice, and a Conviction that is blank or
-- longer than 120 characters: the schema can hold a list to three items, but not each item to a kind
-- or a length. Nothing in the rules reads either list. No die is rolled.
--
-- The script keeps to DESIGN.md section 6: nothing is kept between runs (the top-level locals are
-- constants and a function), no library table is changed, no table is walked with pairs, and it rolls
-- no dice.

local MOST = 3       -- of each, as rules/schema/character.toml declares them
local LONGEST = 120  -- characters in a Conviction

local function count_checked(list, what)
  if #list > MOST then
    error("a character has at most " .. MOST .. " " .. what .. ", not " .. #list)
  end
end

function run(character, touchstones, convictions)
  count_checked(touchstones, "Touchstones")
  count_checked(convictions, "Convictions")
  local seen = {}
  for _, person in ipairs(touchstones) do
    if string.sub(person, 1, 7) ~= "person." then
      error("'" .. person .. "' is not a person: make a Touchstone as a person first")
    end
    if seen[person] then error("'" .. person .. "' is named twice") end
    seen[person] = true
  end
  for _, conviction in ipairs(convictions) do
    if string.match(conviction, "^%s*$") then error("a Conviction is blank") end
    local length = utf8.len(conviction)
    if length > LONGEST then
      error("a Conviction is " .. length .. " characters long, above the maximum " .. LONGEST ..
        ": '" .. conviction .. "'")
    end
  end

  engine.set(character, "touchstones", touchstones)
  engine.set(character, "convictions", convictions)
  return { touchstones = touchstones, convictions = convictions }
end
