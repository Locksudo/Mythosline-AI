-- Making the player's character at session zero, from the player's choices.
--
-- It refuses, with a message that names what is wrong and with nothing changed, a character
-- already made (created is true), a name, concept, clan or pronoun left blank, and ratings that do
-- not fit: the three attributes must be one at 3, one at 2 and one at 1, and the three skills one
-- at 2, one at 1 and one at 0. (The parameters' declarations already keep each rating within those
-- numbers.) Otherwise it writes the choices; sets Health to 3 + Wits and Willpower to Charisma +
-- Resolve, standing in for V5's Stamina and Composure, which the starter's three attributes leave
-- out (README.md); clears both trackers' damage; sets Hunger to 1; and marks the character made.
-- No die is rolled.
--
-- The script keeps to DESIGN.md section 6: nothing is kept between runs (the top-level locals are
-- constants and functions), no library table is changed, no table is walked with pairs, and it
-- rolls no dice.

local CHARACTER = "character.player"  -- the starter's one player character
local HEALTH_BASE = 3                 -- Health is this plus Wits
local START_HUNGER = 1

-- Whether `text` is empty or spaces only.
local function blank(text)
  return string.match(text, "^%s*$") ~= nil
end

-- The three `ratings` written out as "Label n, Label n and Label n", in the order given.
local function listed(labels, ratings)
  return labels[1] .. " " .. ratings[1] .. ", " .. labels[2] .. " " .. ratings[2] .. " and " ..
    labels[3] .. " " .. ratings[3]
end

-- Whether the three `ratings` are `high`, `high - 1` and `high - 2` in some order.
local function spread(ratings, high)
  local seen = { false, false, false }
  for _, rating in ipairs(ratings) do
    local slot = high - rating + 1
    if slot < 1 or slot > 3 or seen[slot] then return false end
    seen[slot] = true
  end
  return true
end

function run(name, concept, clan, pronoun, voice, charisma, wits, resolve, awareness, intimidation,
             persuasion)
  if engine.get(CHARACTER, "created") then
    error(CHARACTER .. " is already made: action.create_character makes the character once")
  end
  local texts = { { "name", name }, { "concept", concept }, { "clan", clan }, { "pronoun", pronoun } }
  for _, text in ipairs(texts) do
    if blank(text[2]) then error("the character's " .. text[1] .. " is blank") end
  end
  local attributes = { charisma, wits, resolve }
  if not spread(attributes, 3) then
    error("the attributes must be one at 3, one at 2 and one at 1, not " ..
      listed({ "Charisma", "Wits", "Resolve" }, attributes))
  end
  local skills = { awareness, intimidation, persuasion }
  if not spread(skills, 2) then
    error("the skills must be one at 2, one at 1 and one at 0, not " ..
      listed({ "Awareness", "Intimidation", "Persuasion" }, skills))
  end

  local health = HEALTH_BASE + wits
  local willpower = charisma + resolve
  engine.set(CHARACTER, "name", name)
  engine.set(CHARACTER, "concept", concept)
  engine.set(CHARACTER, "clan", clan)
  engine.set(CHARACTER, "pronoun", pronoun)
  engine.set(CHARACTER, "voice", voice)
  engine.set(CHARACTER, "attribute.charisma", charisma)
  engine.set(CHARACTER, "attribute.wits", wits)
  engine.set(CHARACTER, "attribute.resolve", resolve)
  engine.set(CHARACTER, "skill.awareness", awareness)
  engine.set(CHARACTER, "skill.intimidation", intimidation)
  engine.set(CHARACTER, "skill.persuasion", persuasion)
  engine.set(CHARACTER, "health_max", health)
  engine.set(CHARACTER, "health_superficial", 0)
  engine.set(CHARACTER, "health_aggravated", 0)
  engine.set(CHARACTER, "willpower_max", willpower)
  engine.set(CHARACTER, "willpower_superficial", 0)
  engine.set(CHARACTER, "willpower_aggravated", 0)
  engine.set(CHARACTER, "hunger", START_HUNGER)
  engine.set(CHARACTER, "created", true)

  return { name = name, health = health, willpower = willpower }
end
