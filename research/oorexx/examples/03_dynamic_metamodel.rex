/*
 * Level O Showcase 03: Dynamic Metamodel — INTERPRET, Method~new, COW enhanced/setMethod & Annotations
 * Demonstrates unified llograph execution across compiled and runtime-synthesized code.
 */

-- 1. Class-level dynamic method installation via Method~new & Class~define
dynSrc = .Array~of('expose factor', 'use strict arg x', 'return x * factor + 1')
.Calculator~define('affine', .Method~new('affine', dynSrc))

c1 = .Calculator~new(10)
c2 = .Calculator~new(10)
say 'c1 affine(4):  ' c1~affine(4)

-- 2. Instance-singleton Copy-on-Write enhancement (leaves sibling c1 untouched!)
custom = .Calculator~enhanced(.Directory~of(('affine', 'expose factor; use strict arg x; return (x + factor) * 100')), 10)
say 'custom(4):     ' custom~affine(4)
say 'c2 untouched:  ' c2~affine(4)

-- 3. Dynamic Routine~new & computed message selector obj~(expr)(args)
cubeRtn = .Routine~new('cube', 'use strict arg n; return n * n * n')
selector = 'af' || 'fine'
say 'cube(3):       ' cubeRtn~call(3)
say 'dynamic send:  ' c1~(selector)(7)

-- 4. INTERPRET inside a live method frame accessing EXPOSEd OVP state
c1~applyScript('factor = factor + 5; lastNote = "updated-via-interpret"')
say 'after script:  ' c1~affine(4) '(' || c1~lastNote || ')'

-- 5. ::ANNOTATE reflection
say 'Class author:  ' .Calculator~annotation('author')
say 'Class tier:    ' .Calculator~annotation('tier')
exit 0

::class Calculator
::annotate class Calculator (author 'cREXX Level O' tier 'dynamic-showcase')
::attribute factor
::attribute lastNote

::method init
  expose factor lastNote
  use strict arg factor = 1
  lastNote = 'init'

::method applyScript
  expose factor lastNote
  use strict arg code
  interpret code
