-- Rolls a die for the first impression, tagged with the initial, and sets the nickname to the
-- initial and a full stop. The initial is the first byte of `name`, a deliberate mistake: for a
-- name that starts with a letter outside ASCII it is half a character, text that is not valid
-- UTF-8, which the session must not keep or log.
function run(character, name)
  local initial = string.sub(name, 1, 1)
  local impression = engine.roll(1, 10, initial)[1]
  engine.set(character, "nickname", initial .. ".")
  return { impression = impression }
end
