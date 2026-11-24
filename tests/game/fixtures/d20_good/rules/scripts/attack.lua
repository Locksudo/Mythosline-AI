-- Stands in for a d20 attack: the game builder only needs this file to exist.
return function(args)
  return { target = args.target, bonus = args.bonus }
end
