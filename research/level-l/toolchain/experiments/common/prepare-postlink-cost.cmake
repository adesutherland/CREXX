cmake_minimum_required(VERSION 3.24)
# Research-only orchestration observation. Reuse current semantic owners.
foreach(_argument CLI_INPUT POST_INPUT OUTPUT)
  if(NOT DEFINED ${_argument})
    message(FATAL_ERROR "postlink cost generation requires ${_argument}")
  endif()
endforeach()
# Optional causal point reporting uses only the existing passive recorder.
# The ordinary facts-focused driver is unchanged when omitted.
if(NOT DEFINED FLOW_POINTS)
  set(FLOW_POINTS OFF)
endif()
string(TOUPPER "${FLOW_POINTS}" _flow_points)
if(NOT _flow_points MATCHES "^(0|1|OFF|ON|FALSE|TRUE)$")
  message(FATAL_ERROR "postlink FLOW_POINTS must be OFF or ON")
endif()
file(READ "${CLI_INPUT}" _cli)
file(READ "${POST_INPUT}" _post)
string(SHA256 _cli_hash "${_cli}")
string(SHA256 _post_hash "${_post}")
if(NOT _cli_hash STREQUAL "6d4e60504b58c715092f890752d88e170df95b04a6bbbce0c8f268b2094b4979" OR
   NOT _post_hash STREQUAL "f1f32a298aac2a7713b77de3513b9c9ffbf3258d4366150e716a213d788bb5fe")
  message(FATAL_ERROR "postlink cost source changed; review orchestration and phase seams")
endif()
function(_once old new)
  string(FIND "${_code}" "${old}" _position)
  if(_position LESS 0)
    message(FATAL_ERROR "postlink cost missing anchor: ${old}")
  endif()
  string(LENGTH "${old}" _length)
  math(EXPR _after "${_position} + ${_length}")
  string(SUBSTRING "${_code}" ${_after} -1 _tail)
  string(FIND "${_tail}" "${old}" _again)
  if(NOT _again EQUAL -1)
    message(FATAL_ERROR "postlink cost duplicated anchor: ${old}")
  endif()
  string(REPLACE "${old}" "${new}" _result "${_code}")
  set(_code "${_result}" PARENT_SCOPE)
endfunction()
string(FIND "${_post}" "optimise: procedure = .llrxasopt..result\n" _begin)
string(FIND "${_post}" "splitrow: procedure = .string[]\n" _end)
if(_begin LESS 0 OR _end LESS _begin)
  message(FATAL_ERROR "postlink cost composition boundaries missing")
endif()
math(EXPR _length "${_end} - ${_begin}")
string(SUBSTRING "${_post}" ${_begin} ${_length} _code)
_once("optimise: procedure = .llrxasopt..result" "postoptimise: procedure = .llrxasopt..result")
_once("  arg helper = .string, image = .string, directory = .string, affected = .string[], work = 1000000, bytes = 67108864, preparationwork = 5000000, capabilities = 'all'\n"
"  arg helper = .string, image = .string, directory = .string, affected = .string[], work = .int, bytes = .int, preparationwork = .int, capabilities = .string, ticks = .int, observe = .int, expose phases = .int[], expose diagnostics = .string[]\n")
_once("  reader = .llrxasinput..reader()" "  started = posttick(ticks)\n  reader = .llrxasinput..reader()")
# Explicit STEP02-D reader allowance for the frozen graph member.
# Omission leaves the generated baseline byte-for-byte unchanged. This private
# control admits only the reviewed 2 MiB override; other limits keep defaults.
if(DEFINED SOURCE_BYTES)
  if(NOT SOURCE_BYTES STREQUAL "2097152")
    message(FATAL_ERROR "postlink cost SOURCE_BYTES must be the reviewed 2097152")
  endif()
  _once("  parsed = reader.parse(source,'linked-root','linked:root',,1000000,bytes,preparationwork)\n"
    "  sourcepolicy = .lllimits..policy()\n  if sourcepolicy.set('source.bytes',${SOURCE_BYTES}) = 0 then return .llrxasopt..result('invalid',sourcepolicy.error(),'linked-root','current',0,0)\n  parsed = reader.parse(source,'linked-root','linked:root',sourcepolicy,1000000,bytes,preparationwork)\n")
endif()
_once("  root = parsed.result()\n" "  root = parsed.result()\n  phases[1] = posttick(ticks) - started; started = posttick(ticks)\n")
_once("  cleaned = lltargetcleanup..cleanup(reference root,affected,work,bytes,,,,,capabilities,facade,0)\n" [=[  phases[2] = posttick(ticks) - started; started = posttick(ticks)
  cleaned = .lltargetcleanup..result; recorder = .llgraphobserve..session
  if observe then do
    focus = .llgraphobserve..focus('target.cleanup','cleanup.','facts')
    recorder = .llgraphobserve..session(focus,128,1048576,1048576,8,256)
    cleaned = lltargetcleanup..cleanup(reference root,affected,work,bytes,,reference recorder,,,capabilities,facade,0)
  end
  else cleaned = lltargetcleanup..cleanup(reference root,affected,work,bytes,,,,,capabilities,facade,0)
  phases[3] = posttick(ticks) - started
  if observe then call postcounts(recorder,diagnostics)
]=])
if(_flow_points MATCHES "^(1|ON|TRUE)$")
  # A target.cleanup algorithm filter prevents flow.observe from attaching.
  # Wildcard algorithm retains cleanup ancestry and admits current flow points;
  # the proof focus suppresses unrelated details but keeps causal run ancestry.
  _once("    focus = .llgraphobserve..focus('target.cleanup','cleanup.','facts')"
    "    focus = .llgraphobserve..focus('','cleanup.','integer-predicate')")
  # Each attached analysis reserves67 existing first-degeneration counter keys.
  # Keep one bounded request while allowing both pending contracts/projected
  # owners and their existing prepare/solve/freeze/query counters to be retained.
  _once("    recorder = .llgraphobserve..session(focus,128,1048576,1048576,8,256)"
    "    recorder = .llgraphobserve..session(focus,1024,1048576,1048576,8,256)")
endif()
_once("  candidate = cleaned.result(); rendered =" "  started = posttick(ticks)\n  candidate = cleaned.result(); rendered =")
_once("  if rendered.usedwork() < 0 |" "  phases[4] = posttick(ticks) - started\n  if rendered.usedwork() < 0 |")
set(_composition "${_code}")
set(_code "${_cli}")
_once("import llfileoutput\n" [=[import llfileoutput
import llrxasinput
import llrxasoutput
import llrxasopt
import lltarget
import lltargettransfer
import lltargetcleanup
import llgraphobserve
]=])
_once("  capabilities = 'all'\n" "  capabilities = 'all'; ticks = 1; observe = 0\n")
_once(" | option = '-o' then do" " | option = '-o' | option = '--ticks' | option = '--observe' then do")
_once("        when '--capabilities' then capabilities = value\n" [=[        when '--capabilities' then capabilities = value
        when '--ticks' then do
          if datatype(value,'W') = 0 then return usage('ticks must be 0 or 1')
          ticks = value as .int
        end
        when '--observe' then do
          if datatype(value,'W') = 0 then return usage('observe must be 0 or 1')
          observe = value as .int
        end
]=])
_once("  policytoken = lllimits..beginpolicy()\n" [=[  if capabilities \== 'all' then return usage('research control requires all capabilities')
  if ticks < 0 | ticks > 1 | observe < 0 | observe > 1 then return usage('ticks/observe must be 0 or 1')
  frequency = time('TS') as .int
  phases = .int[]; do i = 1 to 4; phases[i] = 0; end
  diagnostics = .string[]; batchstarted = time('US') as .int
  policytoken = lllimits..beginpolicy()
]=])
_once("outcome = process(helper,assembler_tool,image,directory,destination,capabilities,work,bytes,preparationwork,affected)"
"outcome = process(helper,assembler_tool,image,directory,destination,capabilities,work,bytes,preparationwork,affected,ticks,observe,phases,diagnostics)")
_once("  return outcome\n" [=[  elapsed = (time('US') as .int) - batchstarted; if elapsed < 0 then elapsed = elapsed + 86400000000
  do i = 1 to diagnostics[0]; say diagnostics[i]; end
  say 'POSTLINK_COST|capabilities=all|ticks=' || ticks || '|observe=' || observe || '|ticks.per.second=' || frequency || '|reader.ticks=' || phases[1] || '|cohort.ticks=' || phases[2] || '|cleanup.ticks=' || phases[3] || '|render.ticks=' || phases[4] || '|process.wall.us=' || elapsed || '|exit=' || outcome
  return outcome
]=])
_once("preparationwork = .int, affected = .string[]\n" "preparationwork = .int, affected = .string[], ticks = .int, observe = .int, expose phases = .int[], expose diagnostics = .string[]\n")
_once("  result = llrxaspost..optimise(helper,image,directory,affected,work,bytes,preparationwork,capabilities)"
"  result = postoptimise(helper,image,directory,affected,work,bytes,preparationwork,capabilities,ticks,observe,phases,diagnostics)")
_once("  say result.diagnostic()\n" [=[  say result.diagnostic()
  diagnostics[diagnostics[0] + 1] = 'POSTLINK_COST_LEDGER|status=' || result.status() || '|message=' || result.message() || '|work=' || result.usedwork() || '|bytes=' || result.usedbytes()
]=])
_once("  say 'Work/byte options are advisory thresholds;" "  say 'Research options: --ticks 0|1 --observe 0|1; capabilities must be all'\n  say 'Work/byte options are advisory thresholds;")
# Compile-time inner observation variant; default preserves the first driver.
if(NOT DEFINED CLEANUP_COST)
  set(CLEANUP_COST OFF)
endif()
string(TOUPPER "${CLEANUP_COST}" _inner)
if(NOT _inner MATCHES "^(0|1|OFF|ON|FALSE|TRUE)$")
  message(FATAL_ERROR "postlink CLEANUP_COST must be OFF or ON")
endif()
if(_inner MATCHES "^(1|ON|TRUE)$")
  set(_driver "${_code}")
  set(_code "${_composition}")
  _once("    cleaned = lltargetcleanup..cleanup(reference root,affected,work,bytes,,reference recorder,,,capabilities,facade,0)"
    "    cleaned = lltargetcleanup..cleanupcost(reference root,affected,work,bytes,ticks,diagnostics,reference recorder,facade)")
  _once("  else cleaned = lltargetcleanup..cleanup(reference root,affected,work,bytes,,,,,capabilities,facade,0)"
    "  else cleaned = lltargetcleanup..cleanupcost(reference root,affected,work,bytes,ticks,diagnostics,,facade)")
  set(_composition "${_code}")
  set(_code "${_driver}")
endif()

set(_helpers [=[
posttick: procedure = .int
  arg enabled = .int
  if enabled = 0 then return 0
  return time('T') as .int

/* Read existing passive evidence only, after the cleanup phase clock. */
postcounts: procedure = .void
  arg expose recorder = .llgraphobserve..session, expose diagnostics = .string[]
  i = .int; facts = 0
  do i = 1 to recorder.events()
    row = recorder.event(recorder.handle(i))
    if row.kind() == 'enter' & row.proof() == 'facts' then do
      facts = facts + 1
      diagnostics[diagnostics[0] + 1] = 'POSTLINK_COST_FACTS|ordinal=' || facts || '|scope=' || row.scope() || '|owner=' || row.owner() || '|revision=' || row.revision()
    end
  end
  diagnostics[diagnostics[0] + 1] = 'POSTLINK_COST_OBSERVER|status=' || recorder.status() || '|facts.events=' || facts || '|dropped=' || recorder.dropped() || '|truncated=' || recorder.truncated()
  do i = 1 to recorder.counters()
    diagnostics[diagnostics[0] + 1] = 'POSTLINK_COST_COUNTER|key=' || recorder.counterkey(i) || '|value=' || recorder.countervalue(i)
  end
  return
]=])
if(_flow_points MATCHES "^(1|ON|TRUE)$")
  set(_code_saved "${_code}")
  set(_code "${_helpers}")
  _once("    if row.kind() == 'enter' & row.proof() == 'facts' then do\n" [=[    if row.algorithm() == 'target.flow' then do
      if row.kind() == 'run' | row.kind() == 'convergence' | row.kind() == 'failure' | (row.kind() == 'enter' & row.proof() == 'integer-predicate') then do
        diagnostics[diagnostics[0] + 1] = 'POSTLINK_COST_FLOW|kind=' || row.kind() || '|handle=' || row.handle() || '|parent=' || row.parent() || '|scope=' || row.scope() || '|proof=' || row.proof() || '|site=' || row.site() || '|owner=' || row.owner() || '|analysis=' || row.analysis() || '|operation=' || row.operation() || '|complete=' || row.complete() || '|finished=' || row.finished() || '|result=' || row.field('result') || '|work=' || row.field('work') || '|bytes=' || row.field('bytes')
      end
    end
    if row.kind() == 'enter' & row.proof() == 'facts' then do
]=])
  set(_helpers "${_code}")
  set(_code "${_code_saved}")
endif()
get_filename_component(_directory "${OUTPUT}" DIRECTORY)
file(MAKE_DIRECTORY "${_directory}")
file(WRITE "${OUTPUT}" "/* Research observation derived from current postlink CLI ${_cli_hash}\n * and composition ${_post_hash}; semantic owners remain unchanged. */\n${_code}\n${_composition}${_helpers}")
