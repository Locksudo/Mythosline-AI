-- Learning a fact: the fact's ID joins the character's `knows`, once.
--
-- The fact is added at the end of `knows` only if it is not there already, so learning a fact the
-- character knows changes nothing and leaves nothing in the log. `learned` says whether it was
-- added. No die is rolled.
--
-- The script keeps to DESIGN.md section 6: nothing is kept between runs (there is no top-level
-- local), no library table is changed, no table is walked with pairs, and it rolls no dice.

function run(character, fact)
  -- An entity with no `knows` value stops the run here, with the store's own message.
  for _, known in ipairs(engine.get(character, "knows")) do
    if known == fact then
      return { learned = false }
    end
  end
  engine.add(character, "knows", fact)
  return { learned = true }
end
