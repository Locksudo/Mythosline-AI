-- Making the player's character at session zero, from the player's choices; or, for a character made on
-- the starter's first, smaller sheet, rating the traits that sheet did not have.
--
-- The attributes are one at 4, three at 3, one at 1 and the other four at 2. The skills fit one of the
-- three spreads in SPREADS, and every skill not named is at 0. Health is Stamina + 3 and Willpower is
-- Composure + Resolve.
--
-- A new character (`created` is false) is given the five texts, every rating, both trackers with no
-- damage, and Hunger 1.
--
-- A character made on the smaller sheet (`created` is true and `full_sheet` false, as once their save
-- has been carried over, README.md) is rated once more. The five texts are left as they stand,
-- whatever is passed, and so is Hunger; the smaller sheet's six traits must keep the ratings they
-- have. Health and Willpower take their new sizes, and keep their damage: if a tracker is now too
-- small for it, superficial damage gives way first, then aggravated.
--
-- It refuses, with a message that names what is wrong and with nothing changed, a character already
-- rated in full; a name, concept, clan or pronoun left blank, for a new character; an ID that is not
-- an attribute, or not a skill, where one belongs; a trait named twice; and ratings that do not fit.
-- No die is rolled.
--
-- The script keeps to DESIGN.md section 6: nothing is kept between runs (the top-level locals are
-- constants and functions), no library table is changed, no table is walked with pairs, and it
-- rolls no dice.

local CHARACTER = "character.player"  -- the starter's one player character
local HEALTH_BASE = 3                 -- Health is this plus Stamina
local START_HUNGER = 1

-- How many skills each spread has at 4, at 3, at 2 and at 1. The same numbers are in the action's
-- description (create_character.toml), which the Storyteller reads, and in README.md.
local SPREADS = {
  { name = "broad",      counts = { 0, 1, 8, 10 } },
  { name = "balanced",   counts = { 0, 3, 5, 7 } },
  { name = "specialist", counts = { 1, 3, 3, 3 } },
}

local ATTRIBUTES = {
  "attribute.strength", "attribute.dexterity", "attribute.stamina",
  "attribute.charisma", "attribute.manipulation", "attribute.composure",
  "attribute.intelligence", "attribute.wits", "attribute.resolve",
}

local SKILLS = {
  "skill.athletics", "skill.brawl", "skill.craft", "skill.drive", "skill.firearms",
  "skill.larceny", "skill.melee", "skill.stealth", "skill.survival",
  "skill.animal_ken", "skill.etiquette", "skill.insight", "skill.intimidation",
  "skill.leadership", "skill.performance", "skill.persuasion", "skill.streetwise",
  "skill.subterfuge",
  "skill.academics", "skill.awareness", "skill.finance", "skill.investigation",
  "skill.medicine", "skill.occult", "skill.politics", "skill.science", "skill.technology",
}

-- The six traits of the starter's first, smaller sheet.
local SMALLER_SHEET = {
  "attribute.charisma", "attribute.wits", "attribute.resolve",
  "skill.awareness", "skill.intimidation", "skill.persuasion",
}

-- Whether `text` is empty or spaces only.
local function blank(text)
  return string.match(text, "^%s*$") ~= nil
end

local function holds(list, item)
  for _, held in ipairs(list) do
    if held == item then return true end
  end
  return false
end

-- Rates each of `traits` at `rating` in `ratings`. Each must be one of `known`, the attributes or the
-- skills, as `called` says, and not yet rated there.
local function rate(ratings, known, called, traits, rating)
  for _, trait in ipairs(traits) do
    if not holds(known, trait) then
      error("'" .. trait .. "', given at " .. rating .. ", is not one of the " .. called)
    end
    if ratings[trait] then error("'" .. trait .. "' is named twice") end
    ratings[trait] = rating
  end
end

-- Four counts written out as "0 at 4, 1 at 3, 8 at 2 and 10 at 1".
local function written(counts)
  return counts[1] .. " at 4, " .. counts[2] .. " at 3, " .. counts[3] .. " at 2 and " ..
    counts[4] .. " at 1"
end

-- Whether `counts` are those of one of the spreads.
local function fits(counts)
  for _, spread in ipairs(SPREADS) do
    local same = true
    for i, count in ipairs(spread.counts) do same = same and counts[i] == count end
    if same then return true end
  end
  return false
end

-- Sets `tracker` to `max` boxes, letting damage that no longer fits give way.
local function resize(tracker, max)
  local superficial = engine.get(CHARACTER, tracker .. "_superficial")
  local aggravated = engine.get(CHARACTER, tracker .. "_aggravated")
  engine.set(CHARACTER, tracker .. "_max", max)
  local kept = math.min(aggravated, max)
  if kept ~= aggravated then engine.set(CHARACTER, tracker .. "_aggravated", kept) end
  local left = math.min(superficial, max - kept)
  if left ~= superficial then engine.set(CHARACTER, tracker .. "_superficial", left) end
end

function run(name, concept, clan, pronoun, voice, attribute_4, attributes_3, attribute_1,
             skills_4, skills_3, skills_2, skills_1)
  local again = engine.get(CHARACTER, "created")
  if again and engine.get(CHARACTER, "full_sheet") then
    error(CHARACTER .. " is already made: action.create_character makes the character once")
  end
  if not again then
    local texts = { { "name", name }, { "concept", concept }, { "clan", clan }, { "pronoun", pronoun } }
    for _, text in ipairs(texts) do
      if blank(text[2]) then error("the character's " .. text[1] .. " is blank") end
    end
  end

  local ratings = {}
  rate(ratings, ATTRIBUTES, "attributes", { attribute_4 }, 4)
  rate(ratings, ATTRIBUTES, "attributes", attributes_3, 3)
  rate(ratings, ATTRIBUTES, "attributes", { attribute_1 }, 1)
  if #attributes_3 ~= 3 then
    error("the attributes must be one at 4, three at 3 and one at 1, and the other four are at 2; " ..
      #attributes_3 .. " were given at 3")
  end
  rate(ratings, SKILLS, "skills", skills_4, 4)
  rate(ratings, SKILLS, "skills", skills_3, 3)
  rate(ratings, SKILLS, "skills", skills_2, 2)
  rate(ratings, SKILLS, "skills", skills_1, 1)
  local counts = { #skills_4, #skills_3, #skills_2, #skills_1 }
  if not fits(counts) then
    local allowed = {}
    for i, spread in ipairs(SPREADS) do allowed[i] = spread.name .. ", " .. written(spread.counts) end
    error("the skills fit none of the three spreads: " .. written(counts) .. " were given. " ..
      "The spreads are " .. table.concat(allowed, "; ") .. "; every other skill is at 0")
  end
  for _, trait in ipairs(ATTRIBUTES) do ratings[trait] = ratings[trait] or 2 end
  for _, trait in ipairs(SKILLS) do ratings[trait] = ratings[trait] or 0 end

  if again then
    for _, trait in ipairs(SMALLER_SHEET) do
      local rating = engine.get(CHARACTER, trait)
      if ratings[trait] ~= rating then
        error("'" .. trait .. "' is already rated " .. rating .. " and keeps that rating, not " ..
          ratings[trait])
      end
    end
  else
    engine.set(CHARACTER, "name", name)
    engine.set(CHARACTER, "concept", concept)
    engine.set(CHARACTER, "clan", clan)
    engine.set(CHARACTER, "pronoun", pronoun)
    engine.set(CHARACTER, "voice", voice)
    engine.set(CHARACTER, "health_superficial", 0)
    engine.set(CHARACTER, "health_aggravated", 0)
    engine.set(CHARACTER, "willpower_superficial", 0)
    engine.set(CHARACTER, "willpower_aggravated", 0)
    engine.set(CHARACTER, "hunger", START_HUNGER)
    engine.set(CHARACTER, "created", true)
  end
  for _, trait in ipairs(ATTRIBUTES) do engine.set(CHARACTER, trait, ratings[trait]) end
  for _, trait in ipairs(SKILLS) do engine.set(CHARACTER, trait, ratings[trait]) end

  local health = HEALTH_BASE + ratings["attribute.stamina"]
  local willpower = ratings["attribute.composure"] + ratings["attribute.resolve"]
  resize("health", health)
  resize("willpower", willpower)
  engine.set(CHARACTER, "full_sheet", true)

  return { name = engine.get(CHARACTER, "name"), health = health, willpower = willpower }
end
