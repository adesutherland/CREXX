options levelc

a = "left"
b = "right"
say xxx(,a,,b)
exit

xxx:
procedure
return arg() || '|' || arg(1,'O') || '|' || arg(2) || '|' || arg(3,'O') || '|' || arg(4)
