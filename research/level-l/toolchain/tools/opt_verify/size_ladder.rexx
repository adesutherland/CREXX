/* cREXX License (MIT). One shape definition, B and RXAS projections.
 * INTRA scales live register pressure, arithmetic, diamonds and small loops
 * in one procedure. INTER scales the number of called fixed-size procedures.
 * Operands derive from unknown formal input, keeping useful optimizer work.
 * This is a synthetic scaling family, not an llrxas self-build substitute. */
options levelb
namespace size_ladder expose rxas bsource
import rxfnsb

rxas: procedure = .string
  arg mode = .string, size = .int
  i = .int
  lines = .string[]; nl = d2c(10) as .string
  if size < 1 | (mode \== 'intra' & mode \== 'inter') then assembler signal 'ERROR','SIZE_LADDER invalid dimensions'
  lines[1] = '.globals=0'
  if mode == 'intra' then do
    call emit(lines,'main() .locals=' || (size + 3) || ' .expose=optverify.intra')
    /* Every generated value is consumed after all definitions. */
    do i = 1 to size; call emit(lines,'iadd r' || i || ',a1,' || i); end
    call emit(lines,'load r0,0')
    do i = size to 1 by -1
      call emit(lines,'ilt r' || (size + 2) || ',r' || i || ',a1')
      call emit(lines,'brf keep_' || i || ',r' || (size + 2))
      call emit(lines,'iadd r' || i || ',r' || i || ',1')
      call emit(lines,'keep_' || i || ':')
      call emit(lines,'load r' || (size + 1) || ',0')
      call emit(lines,'loop_' || i || ':')
      call emit(lines,'iadd r' || (size + 1) || ',r' || (size + 1) || ',1')
      call emit(lines,'iadd r0,r0,1')
      call emit(lines,'ilt r' || (size + 2) || ',r' || (size + 1) || ',2')
      call emit(lines,'brt loop_' || i || ',r' || (size + 2))
      call emit(lines,'iadd r0,r0,r' || i)
    end
    call emit(lines,'ret r0')
  end
  else do
    call emit(lines,'main() .locals=3 .expose=optverify.inter')
    call emit(lines,'load r0,0')
    do i = 1 to size
      call emit(lines,'call1 r1,part_' || i || '(),a1')
      call emit(lines,'iadd r0,r0,r1')
    end
    call emit(lines,'ret r0')
    do i = 1 to size
      call emit(lines,'part_' || i || '() .locals=3')
      call emit(lines,'iadd r0,a1,1')
      call emit(lines,'ilt r2,r0,a1')
      call emit(lines,'brf part_keep_' || i || ',r2')
      call emit(lines,'iadd r0,r0,1')
      call emit(lines,'part_keep_' || i || ':')
      call emit(lines,'load r1,0')
      call emit(lines,'part_loop_' || i || ':')
      call emit(lines,'iadd r1,r1,1')
      call emit(lines,'iadd r0,r0,1')
      call emit(lines,'ilt r2,r1,2')
      call emit(lines,'brt part_loop_' || i || ',r2')
      call emit(lines,'ret r0')
    end
  end
  return arrayjoin(lines,nl) || nl

bsource: procedure = .string
  arg mode = .string, size = .int
  i = .int
  lines = .string[]; nl = d2c(10) as .string
  if size < 1 | (mode \== 'intra' & mode \== 'inter') then assembler signal 'ERROR','SIZE_LADDER invalid dimensions'
  lines[1] = 'options levelb'; call emit(lines,'import rxfnsb')
  call emit(lines,'main: procedure = .int')
  call emit(lines,'  arg argv = .string[]')
  call emit(lines,'  seed = .int; seed = 0')
  call emit(lines,'  if argv[0] > 1 then return 2')
  call emit(lines,'  if argv[0] = 1 then do')
  call emit(lines,"    if datatype(argv[1],'W') = 0 then return 2")
  call emit(lines,'    do')
  call emit(lines,'      seed = argv[1] as .int')
  call emit(lines,'    on signal conversion_error,overflow_underflow')
  call emit(lines,'      return 2')
  call emit(lines,'    end')
  call emit(lines,'  end')
  call emit(lines,'  total = 0')
  if mode == 'intra' then do
    call emit(lines,'  counter = .int')
    do i = 1 to size; call emit(lines,'  value' || i || ' = seed + ' || i); end
    do i = size to 1 by -1
      call emit(lines,'  if value' || i || ' < seed then value' || i || ' = value' || i || ' + 1')
      call emit(lines,'  do counter = 1 to 2; total = total + 1; end')
      call emit(lines,'  total = total + value' || i)
    end
    call emit(lines,'  return total')
  end
  else do
    do i = 1 to size; call emit(lines,'  total = total + part_' || i || '(seed)'); end
    call emit(lines,'  return total')
    do i = 1 to size
      call emit(lines,'part_' || i || ': procedure = .int')
      call emit(lines,'  arg seed = .int'); call emit(lines,'  counter = .int')
      call emit(lines,'  result = seed + 1')
      call emit(lines,'  if result < seed then result = result + 1')
      call emit(lines,'  do counter = 1 to 2; result = result + 1; end')
      call emit(lines,'  return result')
    end
  end
  return arrayjoin(lines,nl) || nl

emit: procedure = .void
  arg expose lines = .string[], text = .string
  lines[lines[0] + 1] = text
  return
