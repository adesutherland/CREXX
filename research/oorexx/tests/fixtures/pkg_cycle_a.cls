/* Companion cyclic package A <-> B for 02_requires_cycle_namespace.rex */
::options noprolog
::requires 'pkg_cycle_b.cls' namespace b

::class NodeA public
::attribute label
::method init
  use strict arg lbl
  self~label = lbl
::method info
  return 'NodeA:' || self~label

::routine leafA public
  use strict arg v
  return 'A-leaf(' || v || ')'

::routine callIntoB public
  use strict arg v
  return 'A->' || b:leafB(v)
