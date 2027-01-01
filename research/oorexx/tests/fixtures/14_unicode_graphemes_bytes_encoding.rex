/* Conformance 14: .Unicode, .Graphemes, .Bytes, .MutableBytes & .Encoding (Unicode 17.0.0) */
say 'ver=' || .Unicode~version

decomp = 'e' || .Unicode~fromCodepoint(769)
say 'norm=' || 'é'~length || '|' || decomp~length || '|' || ('é' == decomp) -
  || '|' || .Unicode~isNFD(decomp) || '|' || .Unicode~isNFC('é') -
  || '|' || ('é' == .Unicode~toNFC(decomp))

say 'fullcase=' || .Unicode~toUppercase('ß') || '|' || .Unicode~toUppercase('ÿ') -
  || '|' || .Unicode~toCasefold('Straße')

family = '👨‍👩‍👧‍👦'
sample = 'A' || decomp || family
g = .Graphemes~new(sample)
revG = .Graphemes~new(g~reverse)
say 'graphemes=' || sample~length || '|' || g~items || '|' || (g[2] == decomp) -
  || '|' || (g[3] == family) || '|' || revG[1] || '|' || revG[3]

smileBytes = '🙂'~encode('UTF-8')
manBytes   = .Bytes~fromHex('4D616E')
xorBytes   = .Bytes~fromHex('F0AA')~bitXor(.Bytes~fromHex('0FAA'))
mbuf       = .MutableBytes~new
mbuf~~append(smileBytes)
say 'bytes_hex=' || mbuf~toBytes~length || '|' || smileBytes~toHex -
  || '|' || smileBytes~decode('UTF-8') || '|' || manBytes~toBase64 -
  || '|' || .Bytes~fromBase64('TWFu')~toHex || '|' || xorBytes~toHex

u16be  = .Encoding~forName('UTF-16BE')
cp1252 = .Encoding~forName('Windows-1252')
b16    = u16be~encode('🙂')
bEuro  = cp1252~encode('€')
badErr = trapBadUtf8()
repStr = .Bytes~fromHex('41FF42')~decode('UTF-8', '?')
say 'codecs=' || b16~toHex || '|' || u16be~decode(b16) || '|' || bEuro~toHex -
  || '|' || cp1252~decode(bEuro) || '|' || badErr || '|' || repStr
exit 0

trapBadUtf8: procedure
  signal on syntax name caught
  return .Bytes~fromHex('FF')~decode('UTF-8')
caught:
  co = condition('O')
  return co['CONDITION'] || '/' || co['CODE']
