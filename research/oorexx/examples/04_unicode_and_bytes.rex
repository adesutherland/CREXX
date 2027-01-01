/*
 * Level O Showcase 04: UTF-32 .String, 00..FF Byte-Ordinal Bridge, .Unicode, .Graphemes, .Bytes & .Encoding
 * Demonstrates LC-UNICODE parity backed by rxunicode-core.rxbin (Unicode 17.0.0).
 */

-- 1. 1-based UTF-32 codepoint indexing on .String
smile = '🙂'
cafe  = 'café'
say 'Unicode ver:   ' .Unicode~version
say 'smile length:  ' smile~length 'codepoint=' || .Unicode~codepoint(smile, 1)
say 'cafe[4]:       ' cafe[4] 'length=' || cafe~length

-- 2. Exact non-normalizing comparison vs explicit NFC/NFD
eAcuteDecomp = 'e' || .Unicode~fromCodepoint(769)   -- 'e' + U+0301 COMBINING ACUTE ACCENT
say 'decomp len:    ' eAcuteDecomp~length 'rawEqual=' || ('é' == eAcuteDecomp) -
  'nfcEqual=' || ('é' == .Unicode~toNFC(eAcuteDecomp))

-- 3. LC-UNICODE 1-to-1 Latin-1 ordinary casing vs full Unicode 17.0.0 casing
sharpS = 'ß'
yDia   = 'ÿ'
say 'ordinary upper:' sharpS~upper yDia~upper '(lengths:' sharpS~upper~length yDia~upper~length || ')'
say 'full upper:    ' .Unicode~toUppercase(sharpS) .Unicode~toUppercase(yDia)

-- 4. UAX #29 Extended Grapheme Clusters (.Graphemes)
family = '👨‍👩‍👧‍👦'   -- 4 emoji joined by 3 U+200D ZWJ scalars = 7 codepoints, 1 grapheme!
gView  = .Graphemes~new(family || '🇨🇭' || eAcuteDecomp)
say 'family scalars:' family~length 'combined graphemes:' gView~items -
  'g[1]==' || (gView[1] == family) 'g[2]=' || gView[2]

-- 5. .Encoding & .Bytes (UTF-8 and Windows-1252 Euro sign U+20AC <-> byte 0x80)
utf8Bytes = smile~encode('UTF-8')
cp1252    = .Encoding~forName('Windows-1252')
euroBytes = cp1252~encode('€')
say 'smile UTF-8:   ' utf8Bytes~toHex 'bytes=' || utf8Bytes~length 'roundtrip=' || utf8Bytes~decode('UTF-8')
say 'euro CP1252:   ' euroBytes~toHex 'roundtrip=' || cp1252~decode(euroBytes)

-- 6. 00..FF Byte-Ordinal Bridge & SYNTAX 23.1 above U+00FF
raw = d2c(0) || d2c(255)
xored = bitxor(raw, 'AA55'x)
say 'ordinal hex:   ' raw~c2x 'xor=' || xored~c2x 'len=' || raw~length
say 'smile~c2x trap:' trapHighByteC2x(smile)
exit 0

trapHighByteC2x: procedure
  use strict arg text
  signal on syntax name caught
  return text~c2x
caught:
  co = condition('O')
  return 'SYNTAX' co['CODE']
