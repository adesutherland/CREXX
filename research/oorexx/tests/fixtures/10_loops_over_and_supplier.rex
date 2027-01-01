/* Conformance 10: DO/LOOP OVER, DO WITH INDEX ITEM OVER, labeled LOOP & PARSE LOWER/CASELESS */
sparse = .Array~of(10, , 20, , 30)
acc = .Array~new
do item over sparse
  acc~append(item)
end
say 'do_over=' || acc~toString('L', ',')

words = .Array~of('alpha', 'beta', 'gamma')
pairs = .Array~new
loop with index idx item val over words
  pairs~append(idx || ':' || val)
end
say 'with_index_item=' || pairs~toString('L', '|')

sup = .Supplier~new(.Array~of('v1', 'v2', 'v3'), .Array~of('k1', 'k2', 'k3'))
capped = .Array~new
do with index k item v over sup for 2
  capped~append(k || '=' || v)
end
say 'for_limit=' || capped~toString('L', '|')

steps = .Array~new
loop label outer i = 1 to 3
  loop j = 1 to 3
    if i == 2 & j == 2 then leave outer
    steps~append(i || ':' || j)
    if i == 1 & j == 2 then iterate outer
  end
end outer
say 'labeled_loop=' || steps~toString('L', ',')

parse lower value 'HeLLo WoRLd' with lowered
parse caseless value 'Key:: MixedCase ::Rest' with 'key::' mid '::' tail
say 'parse_modes=' || lowered || '|' || mid || '|' || tail
exit 0
