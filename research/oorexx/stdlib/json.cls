/*
 * Clean-room pure-ooRexx RFC 8259 JSON parser & serializer (json.cls).
 * Maps JSON objects -> .Directory, JSON arrays -> .Array, JSON null -> .nil,
 * JSON booleans -> .true / .false, and JSON strings/numbers -> .String.
 */

::class Json public

::method init
  return

::method fromJson class
  use strict arg jsonText
  parser = self~new
  return parser~fromJson(jsonText)

::method toJson class
  use strict arg rexxObject
  serializer = self~new
  return serializer~toJson(rexxObject)

::method fromJson
  expose src pos len
  use strict arg src
  src = src~string
  len = src~length
  pos = 1
  val = self~parseValue
  self~skipWs
  if pos <= len then raise syntax 93.900 array ('Trailing characters in JSON at position' pos)
  return val

::method skipWs private
  expose src pos len
  do while pos <= len
    ch = src~subchar(pos)
    if ch == ' ' | ch == '09'x | ch == '0a'x | ch == '0d'x then pos = pos + 1
    else leave
  end
  return

::method parseValue private
  expose src pos len
  self~skipWs
  if pos > len then raise syntax 93.900 array ('Unexpected end of JSON input')
  ch = src~subchar(pos)
  if ch == '{' then return self~parseObject
  if ch == '[' then return self~parseArray
  if ch == '"' then return self~parseString
  if ch == 't' then return self~parseTrue
  if ch == 'f' then return self~parseFalse
  if ch == 'n' then return self~parseNull
  if ch == '-' | (ch >= '0' & ch <= '9') then return self~parseNumber
  raise syntax 93.900 array ('Unexpected JSON character' ch 'at position' pos)

::method parseObject private
  expose src pos len
  obj = .directory~new
  pos = pos + 1
  self~skipWs
  if pos <= len, src~subchar(pos) == '}' then do
    pos = pos + 1
    return obj
  end
  do forever
    self~skipWs
    if pos > len | src~subchar(pos) \== '"' then
      raise syntax 93.900 array ('Expected JSON object key string at position' pos)
    key = self~parseString
    self~skipWs
    if pos > len | src~subchar(pos) \== ':' then
      raise syntax 93.900 array ('Expected colon after JSON key at position' pos)
    pos = pos + 1
    val = self~parseValue
    obj[key] = val
    self~skipWs
    if pos > len then raise syntax 93.900 array ('Unterminated JSON object')
    sep = src~subchar(pos)
    if sep == '}' then do
      pos = pos + 1
      return obj
    end
    if sep \== ',' then raise syntax 93.900 array ('Expected comma or } in JSON object at position' pos)
    pos = pos + 1
  end

::method parseArray private
  expose src pos len
  arr = .array~new
  pos = pos + 1
  self~skipWs
  if pos <= len, src~subchar(pos) == ']' then do
    pos = pos + 1
    return arr
  end
  do forever
    val = self~parseValue
    arr~append(val)
    self~skipWs
    if pos > len then raise syntax 93.900 array ('Unterminated JSON array')
    sep = src~subchar(pos)
    if sep == ']' then do
      pos = pos + 1
      return arr
    end
    if sep \== ',' then raise syntax 93.900 array ('Expected comma or ] in JSON array at position' pos)
    pos = pos + 1
  end

::method parseString private
  expose src pos len
  pos = pos + 1
  out = ''
  chunkStart = pos
  do while pos <= len
    ch = src~subchar(pos)
    if ch == '"' then do
      if pos > chunkStart then out = out || src~substr(chunkStart, pos - chunkStart)
      pos = pos + 1
      return out
    end
    if ch == '\' then do
      if pos > chunkStart then out = out || src~substr(chunkStart, pos - chunkStart)
      pos = pos + 1
      if pos > len then raise syntax 93.900 array ('Unterminated JSON escape')
      esc = src~subchar(pos)
      pos = pos + 1
      select
        when esc == '"' then out = out || '"'
        when esc == '\' then out = out || '\'
        when esc == '/' then out = out || '/'
        when esc == 'b' then out = out || '08'x
        when esc == 'f' then out = out || '0c'x
        when esc == 'n' then out = out || '0a'x
        when esc == 'r' then out = out || '0d'x
        when esc == 't' then out = out || '09'x
        when esc == 'u' then do
          if pos + 3 > len then raise syntax 93.900 array ('Incomplete JSON unicode escape')
          hex4 = src~substr(pos, 4)
          pos = pos + 4
          cp = x2d(hex4)
          if cp >= 55296, cp <= 56319, pos + 5 <= len, src~substr(pos, 2) == '\u' then do
            low = x2d(src~substr(pos + 2, 4))
            if low >= 56320, low <= 57343 then do
              pos = pos + 6
              cp = 65536 + (cp - 55296) * 1024 + (low - 56320)
            end
          end
          out = out || .unicode~fromCodepoint(cp)
        end
        otherwise raise syntax 93.900 array ('Invalid JSON escape \' || esc)
      end
      chunkStart = pos
      iterate
    end
    pos = pos + 1
  end
  raise syntax 93.900 array ('Unterminated JSON string')

::method parseNumber private
  expose src pos len
  startPos = pos
  if src~subchar(pos) == '-' then pos = pos + 1
  if pos > len then raise syntax 93.900 array ('Invalid JSON number')
  ch = src~subchar(pos)
  if ch == '0' then pos = pos + 1
  else if ch >= '1' & ch <= '9' then do
    do while pos <= len
      ch = src~subchar(pos)
      if ch >= '0' & ch <= '9' then pos = pos + 1
      else leave
    end
  end
  else raise syntax 93.900 array ('Invalid JSON number at position' pos)

  if pos <= len, src~subchar(pos) == '.' then do
    pos = pos + 1
    digits = 0
    do while pos <= len
      ch = src~subchar(pos)
      if ch >= '0' & ch <= '9' then do
        pos = pos + 1
        digits = digits + 1
      end
      else leave
    end
    if digits = 0 then raise syntax 93.900 array ('Invalid JSON fraction')
  end

  if pos <= len then do
    ch = src~subchar(pos)
    if ch == 'e' | ch == 'E' then do
      pos = pos + 1
      if pos <= len then do
        sch = src~subchar(pos)
        if sch == '+' | sch == '-' then pos = pos + 1
      end
      digits = 0
      do while pos <= len
        ch = src~subchar(pos)
        if ch >= '0' & ch <= '9' then do
          pos = pos + 1
          digits = digits + 1
        end
        else leave
      end
      if digits = 0 then raise syntax 93.900 array ('Invalid JSON exponent')
    end
  end
  return src~substr(startPos, pos - startPos) + 0

::method parseTrue private
  expose src pos len
  if pos + 3 <= len, src~substr(pos, 4) == 'true' then do
    pos = pos + 4
    return .true
  end
  raise syntax 93.900 array ('Invalid JSON literal at position' pos)

::method parseFalse private
  expose src pos len
  if pos + 4 <= len, src~substr(pos, 5) == 'false' then do
    pos = pos + 5
    return .false
  end
  raise syntax 93.900 array ('Invalid JSON literal at position' pos)

::method parseNull private
  expose src pos len
  if pos + 3 <= len, src~substr(pos, 4) == 'null' then do
    pos = pos + 4
    return .nil
  end
  raise syntax 93.900 array ('Invalid JSON literal at position' pos)

::method toJson
  use strict arg val
  if val == .nil then return 'null'
  if val~isA(.array) then do
    parts = ''
    do i = 1 to val~size
      if i > 1 then parts = parts || ','
      if val~hasIndex(i) then parts = parts || self~toJson(val[i])
      else parts = parts || 'null'
    end
    return '[' || parts || ']'
  end
  if val~isA(.mapCollection) | val~isA(.directory) | val~isA(.stringTable) then do
    parts = ''
    sup = val~supplier
    first = 1
    do while sup~available
      if \first then parts = parts || ','
      first = 0
      parts = parts || self~quoteString(sup~index~string) || ':' || self~toJson(sup~item)
      sup~next
    end
    return '{' || parts || '}'
  end
  s = val~string
  if datatype(s, 'N') then return s
  return self~quoteString(s)

::method quoteString private
  use strict arg s
  out = '"'
  do i = 1 to s~length
    ch = s~subchar(i)
    select
      when ch == '"' then out = out || '\"'
      when ch == '\' then out = out || '\\'
      when ch == '08'x then out = out || '\b'
      when ch == '0c'x then out = out || '\f'
      when ch == '0a'x then out = out || '\n'
      when ch == '0d'x then out = out || '\r'
      when ch == '09'x then out = out || '\t'
      otherwise out = out || ch
    end
  end
  return out || '"'
