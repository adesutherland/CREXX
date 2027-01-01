/* Companion support package for 01_directives_and_topology.rex */
::options noprolog

::routine formatTag public
  use strict arg n
  return 'sup-ok:' || n
