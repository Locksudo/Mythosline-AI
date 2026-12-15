-- Swearing a promise: a new promise entity, promise.<name>, holding the words spoken, whom it is
-- owed to, and the one who swore as its first witness.
--
-- engine.create checks the promise against rules/schema/promise.toml like any other change: a name
-- already taken, or words longer than 120 characters, fails the run, and nothing it did is applied.
-- No die is rolled.
--
-- The script keeps to DESIGN.md section 6: nothing is kept between runs (there is no top-level
-- local), no library table is changed, no table is walked with pairs, and it rolls no dice.

function run(by, to, name, words)
  local promise = engine.create("promise", name, { words = words, owed_to = to, witnesses = { by } })
  return { promise = promise }
end
