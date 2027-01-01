/* Conformance 02: Cycle-safe ::REQUIRES (A <-> B) with NAMESPACE ns */
aObj = .ca:NodeA~new('fromA')
bObj = .cb:NodeB~new('fromB')
say 'a_cls=' || aObj~info
say 'b_cls=' || bObj~info
say 'cross_ab=' || ca:callIntoB(9)
say 'cross_ba=' || cb:callIntoA(5)
loc = .LocalNode~new('core')
say 'sub_ns=' || loc~fullInfo
exit 0

::requires 'pkg_cycle_a.cls' namespace ca
::requires 'pkg_cycle_b.cls' namespace cb

::class LocalNode subclass ca:NodeA inherit cb:MixB
::method fullInfo
  return 'LocalNode:' || self~mixTag || ':' || self~info
