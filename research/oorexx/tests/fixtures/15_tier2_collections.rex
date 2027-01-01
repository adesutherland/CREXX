/* Conformance 15: Tier 2 Collections — Array, List, Queue, CircularQueue, Directory, StringTable, IdentityTable, Relation, Set, Bag, Properties */
sp = .Array~of('first', , 'third')
words = .Array~of('beta', 'Alpha', 'gamma')
words~sortWith(.CaselessComparator~new)
mat = .Array~new(2, 3)
mat[2, 3] = 77
say 'array=' || sp~items || '|' || sp~size || '|' || sp~hasIndex(2) || '|' || sp[3] -
  || '|' || words~toString('L', ',') || '|' || mat~dimension || '|' || mat[2, 3]

lst = .List~of('x', 'z')
lst~insert('y', lst~first)
q = .Queue~new
q~queue('a')
q~queue('b')
q~push('top')
pulled = q~pull
cq = .CircularQueue~new(2)
cq~~queue('1')~~queue('2')~~queue('3')
say 'seq=' || lst~makeArray~toString('L', ',') || '|' || pulled || '|' || q~peek -
  || '|' || q~items || '|' || cq~items || '|' || cq~makeArray~toString('L', ',')

dir = .Directory~new
dir~host = 'localhost'
st = .StringTable~new
st['Key'] = 1
st['KEY'] = 2
k1 = .Array~of(1)
k2 = .Array~of(1)
idTab = .IdentityTable~new
idTab[k1] = 'one'
idTab[k2] = 'two'
say 'maps=' || dir~host || '|' || dir['HOST'] || '|' || st~items || '|' || idTab~items

rel = .Relation~new
rel['tag'] = 'a'
rel['tag'] = 'b'
sA = .Set~of('a', 'b', 'c')
sB = .Set~of('b', 'c', 'd')
bag = .Bag~of('x', 'x', 'y')
say 'rel_set_bag=' || rel~allAt('tag')~items || '|' || sA~union(sB)~items -
  || '|' || sA~intersection(sB)~items || '|' || sA~xor(sB)~items -
  || '|' || bag~items || '|' || bag~allAt('x')~items

props = .Properties~new
props~setWhole('port', 8080)
props~setLogical('tls', .true)
say 'props=' || props~getWhole('port') || '|' || props~getLogical('tls')
exit 0
