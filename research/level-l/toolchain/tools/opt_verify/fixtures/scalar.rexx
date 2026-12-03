/* Independent arithmetic, loop, branch and live-register oracle. */
options levelb
main: procedure = .int
  total = .int; total = 0
  do i = 1 to 9; total = total + i; end
  values = .int[]; values[1] = total; values[2] = -7
  if values[1] <> 45 | values[2] <> -7 then return 3
  say total
  say values[2]
  return 0
