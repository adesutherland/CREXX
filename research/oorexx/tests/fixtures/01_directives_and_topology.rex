/* Conformance 01: All 9 directives & forward ::CLASS topology */
w = .LeafWidget~new('Alpha')
say 'digits=' || digits()
say 'magic=' || .LeafWidget~MAGIC || '|' || w~MAGIC
say 'title=' || w~title
say 'chain=' || w~describe
say 'sup=' || sup:formatTag(7)
motto = .resources['MOTTO']
say 'res=' || motto~items || '|' || motto[1] || '|' || motto[2]
pkgAnn = .context~package~annotation('phase')
clsAnn = .LeafWidget~annotation('role')
mtdAnn = .LeafWidget~method('DESCRIBE')~annotation('mode')
rtnAnn = .routines['LOCALHELPER']~annotation('kind')
say 'ann=' || pkgAnn || '|' || clsAnn || '|' || mtdAnn || '|' || rtnAnn
say 'helper=' || localHelper(11)
exit 0

::options digits 11
::requires 'pkg_support_01.cls' namespace sup
::annotate package (phase 'stage1')

/* Forward ::CLASS references: LeafWidget references MidWidget & StampMixin declared below */
::class LeafWidget subclass MidWidget inherit StampMixin
::annotate class LeafWidget (role 'widget-core')
::constant MAGIC 42

::method describe
  return 'Leaf>' || self~describe:super
::annotate method describe (mode 'fast')

::class MidWidget subclass RootWidget
::method describe
  return 'Mid>' || self~describe:super

::class StampMixin mixinclass RootWidget
::method describe
  return 'Stamp>' || self~describe:super

::class RootWidget
::attribute title

::method init
  use strict arg initialTitle
  self~title = initialTitle

::method describe
  return 'Root:' || self~title

::routine localHelper
  use strict arg x
  return x * 2
::annotate routine localHelper (kind 'entry')

::resource MOTTO
Pure Rexx
Level O
::END
