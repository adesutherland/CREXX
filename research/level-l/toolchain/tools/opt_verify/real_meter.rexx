/* cREXX License (MIT). Same rich service request as self-assemble shared all. */
options levelb
import rxfnsb
import lllimits
import llrxasopt
import llfileoutput

main: procedure = .int
  arg argv = .string[]
  if argv[0] <> 2 then return 2
  limits = .lllimits..policy()
  if limits.set('source.bytes',2147483647) = 0 then do; say 'FAIL|policy|' || limits.error(); return 1; end
  if limits.set('scan.work',2147483647) = 0 then do; say 'FAIL|policy|' || limits.error(); return 1; end
  if limits.set('parse.work',2147483647) = 0 then do; say 'FAIL|policy|' || limits.error(); return 1; end
  if limits.set('tree.entries',2147483647) = 0 then do; say 'FAIL|policy|' || limits.error(); return 1; end
  token = lllimits..beginpolicy()
  outcome = process(argv[1],argv[2],limits)
  call lllimits..endpolicy(token)
  return outcome

process: procedure = .int
  arg input = .string, destination = .string, limits = .lllimits..policy
  do
    source = readbinary(input)
    name = basename(input)
    say 'REAL_METER_INPUT|module=' || name || '|input_bytes=' || <blen>(source)
    optimizer = .llrxasopt..service()
    transformed = optimizer.optimise(source,name,'selfassemble:' || name,,'current',1000000000000,1073741824,2147483647,limits,1000000000000,'all')
    state = transformed.status()
    say 'SELFASSEMBLE_SHARED_RESULT|module=' || name || '|status=' || state || '|work=' || transformed.usedwork() || '|bytes=' || transformed.usedbytes() || '|reason=' || transformed.message()
    if state \== 'changed' & state \== 'keep' then do; say transformed.diagnostic(); return 1; end
    rendered = transformed.output()
    message = llfileoutput..publish(rendered,destination)
    if message \== '' then do; say message; return 1; end
  on signal as problem
    say 'FAIL|' || problem.name() || '|' || problem.message()
    return 1
  end
  return 0

basename: procedure = .string
  arg path = .string
  do i = length(path) to 1 by -1
    if substr(path,i,1) == '/' | substr(path,i,1) == '\' then return substr(path,i + 1)
  end
  return path
