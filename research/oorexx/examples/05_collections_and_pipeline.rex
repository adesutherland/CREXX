/*
 * Level O Showcase 05: Tier 2 Collections, DO WITH INDEX ITEM, SELECT CASE, Compound += & DateTime
 * Clean-room MIT showcase of idiomatic ooRexx 5.x data pipelines.
 */

-- 1. Sparse 2-D .Array & compound bracket assignment (+=, ||=)
grid = .Array~new(3, 3)
grid[1, 1] = 10
grid[1, 1] += 5
grid[2, 3] = 'cell'
grid[2, 3] ||= '-2-3'
say 'Grid items:    ' grid~items 'g[1,1]=' || grid[1, 1] 'g[2,3]=' || grid[2, 3]

-- 2. .Relation multimap, .Set algebra & DO WITH INDEX ... ITEM ... OVER
tags = .Relation~new
tags['compiler'] = 'level-o'
tags['compiler'] = 'pure-rexx'
tags['unicode']  = 'utf-32'

s1 = .Set~of('pure-rexx', 'rxvm', 'mit')
s2 = .Set~of('rxvm', 'unicode', 'mit')
common = s1~intersection(s2)
say 'Compiler tags: ' tags~allAt('compiler')~sort~toString('L', ',')
say 'Set intersect: ' common~makeArray~sort~toString('L', ',')

-- 3. .IdentityTable distinguishing distinct mutable instances with equal contents
a1 = .Array~of(1, 2)
a2 = .Array~of(1, 2)
idTab = .IdentityTable~new
idTab[a1] = 'first-instance'
idTab[a2] = 'second-instance'
say 'Identity keys: ' idTab~items idTab[a1] idTab[a2]

-- 4. Directory iteration + SELECT CASE classification
counts = .Directory~new
counts~errors = 0
counts~warnings = 2
counts~passes = 14

summary = .MutableBuffer~new
keys = counts~allIndexes~sort
do key over keys
  val = counts[key]
  select case key
    when 'ERRORS'   then label = 'E'
    when 'WARNINGS' then label = 'W'
    when 'PASSES'   then label = 'P'
    otherwise            label = '?'
  end
  if summary~length > 0 then summary~append(' ')
  summary~~append(label)~~append('=')~~append(val)
end
say 'Summary:       ' summary~string

-- 5. Deterministic .DateTime & .TimeSpan proleptic Gregorian arithmetic
launch = .DateTime~new(2026, 12, 26, 9, 30, 0)
window = .TimeSpan~fromHours(36) + .TimeSpan~fromMinutes(15)
finish = launch + window
say 'Launch ISO:    ' launch~isoDate
say 'Finish ISO:    ' finish~isoDate 'deltaMins=' || (finish - launch)~totalMinutes
exit 0
